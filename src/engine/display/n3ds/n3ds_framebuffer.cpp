// Pingus - A free Lemmings clone
// Copyright (C) 2026 Pingus 3DS port contributors
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.

#include "engine/display/n3ds/n3ds_framebuffer.hpp"

#include <3ds.h>
#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <stdexcept>

#include <logmich/log.hpp>

#include "engine/display/n3ds/n3ds_texture_encode.hpp"
#include "engine/display/surface.hpp"
#include "n3ds/n3ds.hpp"

namespace pingus {

namespace {

constexpr int TOP_W = 400;    // top screen, landscape
constexpr int BOTTOM_W = 320; // bottom (touch) screen
constexpr int SCREEN_H = 240;

/** Bottom screen zoom in a level: logical pixels per screen pixel 1:1,
    twice the top screen's 0.5. */
constexpr float ZOOM_SCALE = 1.0f;

/** The zoomed view only follows the cursor once it gets this close (as a
    fraction of the view size) to an edge, so it doesn't shake around. */
constexpr float ZOOM_MARGIN = 0.25f;

/** Max. number of citro2d objects (quads, lines) per frame. Ground tiles,
    pingus, the panel and every character of text each take one. */
constexpr size_t MAX_OBJECTS = 8192 * 2; // both screens

/** VRAM kept free for the render target and safety. */
constexpr u32 VRAM_RESERVE = 256 * 1024;

bool g_gpu_alive = false;

/** the renderer, for world_begin() / world_end() */
pingus::N3DSFramebuffer* g_framebuffer = nullptr;

/** see n3ds::set_depth_z() */
float g_depth_z = 0.0f;

/** Stereoscopic 3D: the largest shift of an image per eye, in top screen
    pixels, at the deepest depth with the slider all the way up. */
constexpr float MAX_EYE_SHIFT = 6.0f;

/** How deep a world draw call is, 0 (screen plane) .. 1 (deepest), from
    the z of its drawing request: z -150 (backgrounds) 1.0, -50 (entrances
    and other objects) 0.6, 0 (ground) 0.4, 50 (pingus) 0.2. */
float depth_from_z(float z)
{
  return std::clamp(0.4f - z * 0.004f, 0.1f, 1.0f);
}
bool g_bottom_available = false;
geom::isize g_logical_size(800, 480);

size_t g_texture_count = 0;
size_t g_texture_memory = 0;
size_t g_texture_vram = 0;

/** Textures released while a frame may still use them; the GPU reads them
    until the frame is done, so they are only freed after the next
    C3D_FrameBegin() (which waits for the previous frame). */
std::vector<C3D_Tex> g_pending_delete;

void free_pending_textures()
{
  for (C3D_Tex& tex : g_pending_delete)
  {
    C3D_TexDelete(&tex);
  }
  g_pending_delete.clear();
}

inline u32 to_c2d(Color const& c)
{
  return C2D_Color32(c.r, c.g, c.b, c.a);
}

inline uint32_t load_u32(uint8_t const* p)
{
  uint32_t v;
  std::memcpy(&v, p, sizeof(v));
  return v;
}

/** Reads a pixel of a surface row as RGBA8888 (0xRRGGBBAA). */
using FetchFn = uint32_t (*)(uint8_t const* row, int x);

/** Fetchers for the formats SDL_image produces, so most images don't need
    a full-size converted copy. */
FetchFn get_fetch_fn(Uint32 format)
{
  switch (format)
  {
    case SDL_PIXELFORMAT_RGBA8888:
      return [](uint8_t const* row, int x) { return load_u32(row + 4 * x); };
    case SDL_PIXELFORMAT_ABGR8888: // bytes R, G, B, A
      return [](uint8_t const* row, int x) {
        uint8_t const* p = row + 4 * x;
        return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
      };
    case SDL_PIXELFORMAT_ARGB8888:
      return [](uint8_t const* row, int x) {
        uint32_t const v = load_u32(row + 4 * x);
        return (v << 8) | (v >> 24);
      };
    case SDL_PIXELFORMAT_RGB888: // XRGB8888
      return [](uint8_t const* row, int x) { return (load_u32(row + 4 * x) << 8) | 0xFF; };
    case SDL_PIXELFORMAT_RGB24: // bytes R, G, B
      return [](uint8_t const* row, int x) {
        uint8_t const* p = row + 3 * x;
        return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | 0xFF;
      };
    case SDL_PIXELFORMAT_BGR24: // bytes B, G, R
      return [](uint8_t const* row, int x) {
        uint8_t const* p = row + 3 * x;
        return (uint32_t(p[2]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[0]) << 8) | 0xFF;
      };
    default:
      return nullptr;
  }
}

/** SDL sets both screens up as RGBA8 (and the debug console the bottom
    one as RGB565). Switch a screen to BGR8 (less memory and bandwidth) and
    output the render target in the matching format; both must agree or the
    image comes out garbled. */
C3D_RenderTarget* create_screen_target(gfxScreen_t screen, int width)
{
  gfxSetScreenFormat(screen, GSP_BGR8_OES);
  gfxSetDoubleBuffering(screen, true);
  if (screen == GFX_TOP)
    gfxSet3D(false);

  // The framebuffers are portrait: 240xwidth.
  C3D_RenderTarget* target = C3D_RenderTargetCreate(240, width, GPU_RB_RGBA8, C3D_DEPTHTYPE(GPU_RB_DEPTH16));
  if (!target)
    return nullptr;

  C3D_RenderTargetSetOutput(target, screen, GFX_LEFT,
                            GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) |
                            GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) |
                            GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) |
                            GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO));
  return target;
}

/** A citro3d texture.

    The 3DS GPU only takes power-of-two textures of at most 1024x1024 in a
    tiled layout. The image is put in the top-left corner of such a texture
    at half resolution; get_width()/get_height() still report the original
    size, as the game works in image coordinates. */
class N3DSFramebufferSurfaceImpl : public FramebufferSurfaceImpl
{
public:
  explicit N3DSFramebufferSurfaceImpl(SDL_Surface* image) :
    m_tex(),
    m_valid(false),
    m_in_vram(false),
    m_width(image ? image->w : 0),
    m_height(image ? image->h : 0),
    m_uv_width(1.0f),
    m_uv_height(1.0f),
    m_memory(0)
  {
    if (image && image->w > 0 && image->h > 0)
    {
      load(image);
    }
  }

  ~N3DSFramebufferSurfaceImpl() override
  {
    if (!m_valid)
      return;

    g_texture_count -= 1;
    g_texture_memory -= m_memory;
    if (m_in_vram)
      g_texture_vram -= m_memory;

    if (g_gpu_alive)
      g_pending_delete.push_back(m_tex);
    else
      C3D_TexDelete(&m_tex);
  }

  int get_width()  const override { return m_width; }
  int get_height() const override { return m_height; }

  bool is_valid() const { return m_valid; }
  C3D_Tex* get_tex() const { return &m_tex; }

  /** UVs for a rect in image coordinates; v goes from 1 (top) to 0. */
  void get_uv(geom::irect const& src, float& left, float& top, float& right, float& bottom) const
  {
    float const w = static_cast<float>(m_width);
    float const h = static_cast<float>(m_height);
    left   = static_cast<float>(src.left())   / w * m_uv_width;
    right  = static_cast<float>(src.right())  / w * m_uv_width;
    top    = 1.0f - static_cast<float>(src.top())    / h * m_uv_height;
    bottom = 1.0f - static_cast<float>(src.bottom()) / h * m_uv_height;
  }

private:
  void load(SDL_Surface* image)
  {
    n3ds::ScopedLoad const timer(n3ds::Load::ENCODE);

    // Read the pixels in the surface's own format when possible; otherwise
    // convert once (also turns a colorkey into alpha).
    SDL_Surface* converted = nullptr;
    SDL_Surface* src = image;
    FetchFn fetch = SDL_HasColorKey(image) ? nullptr : get_fetch_fn(image->format->format);
    if (!fetch)
    {
      converted = SDL_ConvertSurfaceFormat(image, SDL_PIXELFORMAT_RGBA8888, 0);
      if (!converted)
      {
        log_warn("couldn't convert surface: {}", SDL_GetError());
        return;
      }
      src = converted;
      fetch = get_fetch_fn(SDL_PIXELFORMAT_RGBA8888);
    }

    SDL_LockSurface(src);
    auto const* base = static_cast<uint8_t const*>(src->pixels);
    int const pitch = src->pitch;
    n3ds_texture::Encoded const enc = n3ds_texture::encode(
      [base, pitch, fetch](int x, int y) { return fetch(base + y * pitch, x); },
      src->w, src->h,
      // no shrinking to a smaller power of two: sprite sheets would get
      // their frames at fractional texel positions and bleed into each other
      false);
    SDL_UnlockSurface(src);
    if (converted)
      SDL_FreeSurface(converted);

    upload([&enc](void* dst) { std::memcpy(dst, enc.data.data(), enc.data.size()); return true; },
           enc.data.size(), enc.tex_w, enc.tex_h, enc.rgb565, enc.uv_w, enc.uv_h);
  }

public:
  /** Texture from data already in the tiled GPU layout. */
  N3DSFramebufferSurfaceImpl(int image_w, int image_h, void const* data, size_t size,
                             int tex_w, int tex_h, bool rgb565, float uv_w, float uv_h) :
    m_tex(),
    m_valid(false),
    m_in_vram(false),
    m_width(image_w),
    m_height(image_h),
    m_uv_width(1.0f),
    m_uv_height(1.0f),
    m_memory(0)
  {
    upload([data, size](void* dst) { std::memcpy(dst, data, size); return true; },
           size, tex_w, tex_h, rgb565, uv_w, uv_h);
  }

  /** Texture read straight from a .n3t file (positioned after the header)
      into texture memory, without a copy on the heap. */
  N3DSFramebufferSurfaceImpl(int image_w, int image_h, FILE* fp, size_t size,
                             int tex_w, int tex_h, bool rgb565, float uv_w, float uv_h) :
    m_tex(),
    m_valid(false),
    m_in_vram(false),
    m_width(image_w),
    m_height(image_h),
    m_uv_width(1.0f),
    m_uv_height(1.0f),
    m_memory(0)
  {
    upload([fp, size](void* dst) { return std::fread(dst, 1, size, fp) == size; },
           size, tex_w, tex_h, rgb565, uv_w, uv_h);
  }

private:
  /** Allocates the texture and lets fill() write the tiled data into it
      (or into a linear staging buffer for VRAM textures). */
  void upload(std::function<bool(void*)> const& fill, size_t size, int tex_w_, int tex_h_, bool rgb565,
              float uv_w, float uv_h)
  {
    GPU_TEXCOLOR const format = rgb565 ? GPU_RGB565 : GPU_RGBA8;
    u16 const tex_w = static_cast<u16>(tex_w_);
    u16 const tex_h = static_cast<u16>(tex_h_);

    // VRAM first while there is room: it frees linear memory and the GPU
    // reads it faster. Data goes there with a GPU copy, which needs a
    // source in linear memory.
    void* staging = nullptr;
    if (vramSpaceFree() >= size + VRAM_RESERVE)
    {
      staging = linearAlloc(size);
      if (staging && C3D_TexInitVRAM(&m_tex, tex_w, tex_h, format))
      {
        m_in_vram = true;
      }
      else
      {
        linearFree(staging);
        staging = nullptr;
      }
    }

    if (!m_in_vram && !C3D_TexInit(&m_tex, tex_w, tex_h, format))
    {
      // Free memory may still be enough in total, but split into pieces
      // smaller than this texture.
      log_warn("couldn't allocate {}x{} texture ({} KiB) for {}x{} image "
               "({} KiB linear free, {} KiB VRAM free, {} KiB in {} textures)",
               tex_w, tex_h, size / 1024, m_width, m_height,
               linearSpaceFree() / 1024, vramSpaceFree() / 1024,
               g_texture_memory / 1024, g_texture_count);
      return;
    }

    bool filled = false;
    if (m_in_vram)
    {
      filled = fill(staging);
      if (filled)
      {
        GSPGPU_FlushDataCache(staging, size);
        C3D_TexUpload(&m_tex, staging);
      }
      linearFree(staging);
    }
    else
    {
      filled = fill(m_tex.data);
      if (filled)
        C3D_TexFlush(&m_tex);
    }

    if (!filled)
    {
      log_warn("couldn't read the data of a {}x{} texture", tex_w, tex_h);
      C3D_TexDelete(&m_tex);
      m_in_vram = false;
      return;
    }

    C3D_TexSetFilter(&m_tex, GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetWrap(&m_tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);

    m_valid = true;
    m_memory = m_tex.size;
    m_uv_width = uv_w;
    m_uv_height = uv_h;

    g_texture_count += 1;
    g_texture_memory += m_memory;
    if (m_in_vram)
      g_texture_vram += m_memory;
  }

private:
  mutable C3D_Tex m_tex;
  bool m_valid;
  bool m_in_vram;
  int m_width;
  int m_height;
  float m_uv_width;
  float m_uv_height;
  size_t m_memory;

private:
  N3DSFramebufferSurfaceImpl(N3DSFramebufferSurfaceImpl const&) = delete;
  N3DSFramebufferSurfaceImpl& operator=(N3DSFramebufferSurfaceImpl const&) = delete;
};

} // namespace

namespace {

/** State of the bottom screen view, shared with the input driver through
    the n3ds:: functions below. */
struct BottomView
{
  n3ds::BottomMode mode = n3ds::BottomMode::FULL;
  float focus_x = 400.0f;
  float focus_y = 240.0f;
  bool hold = false;

  // computed each frame by N3DSFramebuffer::update_bottom_view()
  float scale = 0.4f;
  float offset_x = 0.0f;
  float offset_y = 24.0f;
  float origin_x = 0.0f;  // top-left of the zoomed view, logical coordinates
  float origin_y = 0.0f;  // (not rounded, so slow panning adds up)
  bool origin_valid = false;

  bool cursor_on_bottom = false;
};

BottomView g_bottom;

bool g_pointer_spans_top = false;

/** top_set_view() request for the next frame */
bool g_top_view_requested = false;
geom::frect g_top_view;

/** bottom_set_view() request for the next frame, and whether the frame on
    screen uses one (for touches and the cursor bounds) */
bool g_bottom_view_requested = false;
geom::frect g_bottom_view;
bool g_bottom_view_active = false;

/** scale and offset that fit rect r into a screen of the given size */
void fit_rect(geom::frect const& r, int screen_w, float& scale, float& offset_x, float& offset_y)
{
  scale = std::min(static_cast<float>(screen_w) / r.width(), static_cast<float>(SCREEN_H) / r.height());
  offset_x = std::round((static_cast<float>(screen_w) - r.width() * scale) / 2.0f - r.left() * scale);
  offset_y = std::round((static_cast<float>(SCREEN_H) - r.height() * scale) / 2.0f - r.top() * scale);
}

/** FULL mode mapping of a logical size onto the bottom screen */
void full_mode_transform(geom::isize const& size, float& scale, float& offset_x, float& offset_y)
{
  float const w = static_cast<float>(size.width());
  float const h = static_cast<float>(size.height());
  scale = std::min(static_cast<float>(BOTTOM_W) / w, static_cast<float>(SCREEN_H) / h);
  offset_x = std::round((static_cast<float>(BOTTOM_W) - w * scale) / 2.0f);
  offset_y = std::round((static_cast<float>(SCREEN_H) - h * scale) / 2.0f);
}

} // namespace

namespace n3ds {

TextureStats texture_stats()
{
  return TextureStats{ g_texture_count, g_texture_memory, g_texture_vram };
}

void bottom_set_mode(BottomMode mode)
{
  if (g_bottom.mode != mode)
  {
    g_bottom.mode = mode;
    g_bottom.origin_valid = false; // center the zoom on the cursor again
  }
}

BottomMode bottom_get_mode()
{
  return g_bottom.mode;
}

void bottom_set_focus(float x, float y, bool hold)
{
  g_bottom.focus_x = x;
  g_bottom.focus_y = y;
  g_bottom.hold = hold;
}

bool cursor_on_bottom()
{
  return g_bottom.cursor_on_bottom;
}

void set_cursor_on_bottom(bool on_bottom)
{
  g_bottom.cursor_on_bottom = on_bottom;
}

bool pointer_world_only()
{
  return g_bottom_available && g_bottom.mode == BottomMode::ZOOM && g_bottom.cursor_on_bottom;
}

void bottom_pan(float dx, float dy)
{
  if (g_bottom.origin_valid)
  {
    g_bottom.origin_x += dx;
    g_bottom.origin_y += dy;
  }
}

void bottom_zoom_center(float& x, float& y)
{
  float const w = static_cast<float>(g_logical_size.width());
  float const h = static_cast<float>(g_logical_size.height());
  float const view_w = static_cast<float>(BOTTOM_W) / ZOOM_SCALE;
  float const view_h = static_cast<float>(SCREEN_H) / ZOOM_SCALE;
  x = std::round(std::clamp(g_bottom.origin_x, 0.0f, std::max(0.0f, w - view_w))) + view_w / 2.0f;
  y = std::round(std::clamp(g_bottom.origin_y, 0.0f, std::max(0.0f, h - view_h))) + view_h / 2.0f;
}

void bottom_center_on(float x, float y)
{
  g_bottom.origin_x = x - static_cast<float>(BOTTOM_W) / ZOOM_SCALE / 2.0f;
  g_bottom.origin_y = y - static_cast<float>(SCREEN_H) / ZOOM_SCALE / 2.0f;
  g_bottom.origin_valid = true;
}

void cursor_begin()
{
  if (g_framebuffer)
    g_framebuffer->set_cursor(true);
}

void cursor_end()
{
  if (g_framebuffer)
    g_framebuffer->set_cursor(false);
}

void world_begin()
{
  if (g_framebuffer)
    g_framebuffer->set_world(true);
}

void world_end()
{
  if (g_framebuffer)
    g_framebuffer->set_world(false);
}

void set_depth_z(float z)
{
  g_depth_z = z;
}

bool split_screen_available()
{
  return g_bottom_available;
}

void full_mode_area(float& left, float& top, float& right, float& bottom)
{
  float scale, ox, oy;
  full_mode_transform(g_logical_size, scale, ox, oy);
  left = -ox / scale;
  top = -oy / scale;
  right = (static_cast<float>(BOTTOM_W) - ox) / scale;
  bottom = (static_cast<float>(SCREEN_H) - oy) / scale;
}

void set_pointer_spans_top(bool spans)
{
  g_pointer_spans_top = spans;
}

void bottom_set_view(float left, float top, float right, float bottom)
{
  if (right > left && bottom > top)
  {
    g_bottom_view = geom::frect(left, top, right, bottom);
    g_bottom_view_requested = true;
  }
}

void top_set_view(float left, float top, float right, float bottom)
{
  if (right > left && bottom > top)
  {
    g_top_view = geom::frect(left, top, right, bottom);
    g_top_view_requested = true;
  }
}

void pointer_bounds(float& left, float& top, float& right, float& bottom)
{
  float const w = static_cast<float>(g_logical_size.width());
  float const h = static_cast<float>(g_logical_size.height());
  if (!g_bottom_available)
  {
    left = 0.0f;
    top = 0.0f;
    right = w;
    bottom = h;
  }
  else if (g_bottom_view_active)
  {
    left = g_bottom_view.left();
    top = g_bottom_view.top();
    right = g_bottom_view.right();
    bottom = g_bottom_view.bottom();
  }
  else if (g_bottom.mode == BottomMode::SPLIT)
  {
    left = w / 2.0f - 320.0f;
    top = g_pointer_spans_top ? 0.0f : h;
    right = w / 2.0f + 320.0f;
    bottom = h + 480.0f;
  }
  else if (g_bottom.mode == BottomMode::FULL)
  {
    full_mode_area(left, top, right, bottom);
  }
  else if (g_bottom.mode == BottomMode::ZOOM && g_bottom.cursor_on_bottom && g_bottom.origin_valid)
  {
    // the zoomed area as it is now (it may just have been moved or
    // centered, before the frame that shows it); near its edges it follows
    // the cursor
    float const view_w = static_cast<float>(BOTTOM_W) / ZOOM_SCALE;
    float const view_h = static_cast<float>(SCREEN_H) / ZOOM_SCALE;
    left = std::round(std::clamp(g_bottom.origin_x, 0.0f, std::max(0.0f, w - view_w)));
    top = std::round(std::clamp(g_bottom.origin_y, 0.0f, std::max(0.0f, h - view_h)));
    right = left + view_w;
    bottom = top + view_h;
  }
  else
  {
    left = 0.0f;
    top = 0.0f;
    right = w;
    bottom = h;
  }
}

bool bottom_to_logical(float touch_x, float touch_y, float& x, float& y)
{
  if (g_bottom.scale <= 0.0f)
    return false;
  x = (touch_x - g_bottom.offset_x) / g_bottom.scale;
  y = (touch_y - g_bottom.offset_y) / g_bottom.scale;
  return true;
}

} // namespace n3ds

N3DSFramebuffer::N3DSFramebuffer() :
  m_top(),
  m_top_default(),
  m_bottom(),
  m_size(800, 480),
  m_commands(),
  m_clip_stack()
{
  if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE))
  {
    throw std::runtime_error("C3D_Init() failed");
  }

  if (!C2D_Init(MAX_OBJECTS))
  {
    C3D_Fini();
    throw std::runtime_error("C2D_Init() failed");
  }
  C2D_Prepare();

  m_top.target = create_screen_target(GFX_TOP, TOP_W);
  m_top.width = TOP_W;
  if (!m_top.target)
  {
    C2D_Fini();
    C3D_Fini();
    throw std::runtime_error("couldn't create the top screen render target");
  }

  // The bottom screen showed the debug console until now; from here on the
  // log is only in the file.
  n3ds::release_console();
  m_bottom.target = create_screen_target(GFX_BOTTOM, BOTTOM_W);
  m_bottom.width = BOTTOM_W;
  if (!m_bottom.target)
  {
    log_warn("N3DSFramebuffer: couldn't create the bottom screen render target, top screen only");
  }
  g_bottom_available = m_bottom.target != nullptr;

  // the right eye of the top screen, for stereoscopic 3D; allocated now so
  // it never has to compete with textures for VRAM later
  m_top_right_target = C3D_RenderTargetCreate(240, TOP_W, GPU_RB_RGBA8, C3D_DEPTHTYPE(GPU_RB_DEPTH16));
  if (m_top_right_target)
  {
    C3D_RenderTargetSetOutput(m_top_right_target, GFX_TOP, GFX_RIGHT,
                              GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) |
                              GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) |
                              GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) |
                              GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO));
  }
  else
  {
    log_warn("N3DSFramebuffer: couldn't create the right eye render target, no 3D");
  }

  m_commands.reserve(2048);

  g_gpu_alive = true;
  g_framebuffer = this;
  log_info("N3DSFramebuffer: citro2d initialized, {} KiB VRAM free, {} KiB linear free",
           vramSpaceFree() / 1024, linearSpaceFree() / 1024);
}

N3DSFramebuffer::~N3DSFramebuffer()
{
  m_commands.clear();
  g_framebuffer = nullptr;
  g_gpu_alive = false;
  g_bottom_available = false;
  free_pending_textures();

  if (m_bottom.target)
    C3D_RenderTargetDelete(m_bottom.target);
  if (m_top_right_target)
    C3D_RenderTargetDelete(m_top_right_target);
  C3D_RenderTargetDelete(m_top.target);
  C2D_Fini();
  C3D_Fini();
}

FramebufferSurface
N3DSFramebuffer::create_surface(Surface const& surface)
{
  return FramebufferSurface(new N3DSFramebufferSurfaceImpl(surface.get_surface()));
}

FramebufferSurface
N3DSFramebuffer::create_surface_from_n3t(std::string const& filename)
{
  FILE* fp = std::fopen(filename.c_str(), "rb");
  if (!fp)
    return FramebufferSurface();

  n3ds::ScopedLoad const timer(n3ds::Load::N3T);

  n3ds_texture::N3THeader header;
  if (std::fread(&header, sizeof(header), 1, fp) != 1 ||
      !n3ds_texture::header_valid(header))
  {
    std::fclose(fp);
    log_warn("{}: invalid .n3t file, decoding the image instead", filename);
    return FramebufferSurface();
  }

  // read straight into texture memory: no copy of up to 4 MiB on the heap
  auto* impl = new N3DSFramebufferSurfaceImpl(
    header.image_w, header.image_h, fp, header.data_size,
    header.tex_w, header.tex_h, header.rgb565 != 0, header.uv_w, header.uv_h);
  std::fclose(fp);

  // An empty texture (out of memory) is returned as is: decoding the PNG
  // instead would need the same memory and more.
  return FramebufferSurface(impl);
}

Surface
N3DSFramebuffer::make_screenshot() const
{
  log_warn("screenshots are not supported on the 3DS yet");
  return Surface();
}

void
N3DSFramebuffer::set_video_mode(geom::isize const& size, bool /*fullscreen*/, bool /*resizable*/)
{
  m_size = size;
  g_logical_size = size;

  float const w = static_cast<float>(size.width());
  float const h = static_cast<float>(size.height());
  m_top.scale = std::min(static_cast<float>(TOP_W) / w, static_cast<float>(SCREEN_H) / h);
  m_top.offset_x = std::round((static_cast<float>(TOP_W) - w * m_top.scale) / 2.0f);
  m_top.offset_y = std::round((static_cast<float>(SCREEN_H) - h * m_top.scale) / 2.0f);
  m_top.visible = geom::frect(0.0f, 0.0f, w, h);
  m_top_default = m_top;

  log_info("N3DSFramebuffer: logical size {}x{}, top screen scale {}, offset {},{}",
           size.width(), size.height(), m_top.scale, m_top.offset_x, m_top.offset_y);
  if (m_top.scale != 0.5f)
  {
    log_warn("N3DSFramebuffer: textures are stored at half resolution, "
             "a scale of {} instead of 0.5 will look blurry", m_top.scale);
  }
}

void
N3DSFramebuffer::update_bottom_view()
{
  float const w = static_cast<float>(m_size.width());
  float const h = static_cast<float>(m_size.height());

  g_bottom_view_active = g_bottom_view_requested;
  g_bottom_view_requested = false;

  if (g_bottom_view_active)
  {
    fit_rect(g_bottom_view, BOTTOM_W, m_bottom.scale, m_bottom.offset_x, m_bottom.offset_y);
    m_bottom.visible = g_bottom_view;
    g_bottom.origin_valid = false;
  }
  else if (g_bottom.mode == n3ds::BottomMode::SPLIT)
  {
    // the 640x480 area below the screen, at 0.5 scale: fills 320x240
    float const ox = w / 2.0f - 320.0f;
    float const oy = h;
    m_bottom.scale = 0.5f;
    m_bottom.offset_x = -ox * 0.5f;
    m_bottom.offset_y = -oy * 0.5f;
    m_bottom.visible = geom::frect(ox, oy, ox + 640.0f, oy + 480.0f);
    g_bottom.origin_valid = false;
  }
  else if (g_bottom.mode == n3ds::BottomMode::FULL)
  {
    // the whole screen, like the top one but smaller: 800x480 -> 320x192;
    // what's drawn in the black bars above and below shows too
    full_mode_transform(m_size, m_bottom.scale, m_bottom.offset_x, m_bottom.offset_y);
    float l, t, r, b;
    n3ds::full_mode_area(l, t, r, b);
    m_bottom.visible = geom::frect(l, t, r, b);
    g_bottom.origin_valid = false;
  }
  else
  {
    float const view_w = static_cast<float>(BOTTOM_W) / ZOOM_SCALE;
    float const view_h = static_cast<float>(SCREEN_H) / ZOOM_SCALE;

    float ox = g_bottom.origin_x;
    float oy = g_bottom.origin_y;
    if (!g_bottom.origin_valid)
    {
      ox = g_bottom.focus_x - view_w / 2.0f;
      oy = g_bottom.focus_y - view_h / 2.0f;
      g_bottom.origin_valid = true;
    }
    else if (g_bottom.cursor_on_bottom && !g_bottom.hold)
    {
      // the cursor drags the view along once it gets close to an edge
      // (not while touched, the view must not move under the finger; not
      // with the cursor on the top screen, only L + D-pad moves it then)
      float const mx = view_w * ZOOM_MARGIN;
      float const my = view_h * ZOOM_MARGIN;
      ox = std::clamp(ox, g_bottom.focus_x + mx - view_w, g_bottom.focus_x - mx);
      oy = std::clamp(oy, g_bottom.focus_y + my - view_h, g_bottom.focus_y - my);
    }
    ox = std::clamp(ox, 0.0f, std::max(0.0f, w - view_w));
    oy = std::clamp(oy, 0.0f, std::max(0.0f, h - view_h));
    g_bottom.origin_x = ox;
    g_bottom.origin_y = oy;
    ox = std::round(ox);
    oy = std::round(oy);

    m_bottom.scale = ZOOM_SCALE;
    m_bottom.offset_x = -ox * ZOOM_SCALE;
    m_bottom.offset_y = -oy * ZOOM_SCALE;
    m_bottom.visible = geom::frect(ox, oy, ox + view_w, oy + view_h);
  }

  g_bottom.scale = m_bottom.scale;
  g_bottom.offset_x = m_bottom.offset_x;
  g_bottom.offset_y = m_bottom.offset_y;
}

void
N3DSFramebuffer::update_top_view()
{
  if (!g_top_view_requested)
  {
    m_top = m_top_default;
    return;
  }
  g_top_view_requested = false;

  // the requested rect, scaled to fit and centered
  fit_rect(g_top_view, TOP_W, m_top.scale, m_top.offset_x, m_top.offset_y);
  m_top.visible = g_top_view;
}

void
N3DSFramebuffer::flip()
{
  update_top_view();
  update_bottom_view();

  // Waits for the previous frame, which caps the game at 60 FPS.
  C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
  free_pending_textures();

  // stereoscopic 3D with the slider up: the top screen once per eye, world
  // draw calls shifted apart by their depth (behind the screen plane)
  float const slider = osGet3DSliderState();
  bool const stereo = m_top_right_target && slider > 0.0f;
  if (stereo != m_stereo)
  {
    gfxSet3D(stereo);
    m_stereo = stereo;
  }
  float const eye_shift = stereo ? MAX_EYE_SHIFT * slider : 0.0f;

  replay(m_top, -eye_shift);

  if (stereo)
  {
    View right = m_top;
    right.target = m_top_right_target;
    replay(right, eye_shift);
  }

  if (m_bottom.target)
  {
    replay(m_bottom, 0.0f);
  }

  C3D_FrameEnd(0);

  // citro2d drops what doesn't fit into its vertex buffer (MAX_OBJECTS)
  if (m_dropped > 0)
  {
    if (!m_dropped_reported)
    {
      log_warn("N3DSFramebuffer: {} images/rects not drawn this frame, MAX_OBJECTS ({}) is too small "
               "({} draw calls)", m_dropped, MAX_OBJECTS, m_commands.size());
      m_dropped_reported = true;
    }
    m_dropped = 0;
  }

  // textures drawn this frame may be released now (see g_pending_delete)
  m_commands.clear();
  m_clip_stack.clear();

  n3ds::frame();
}

void
N3DSFramebuffer::set_scissor(View const& view, geom::irect const* clip)
{
  C2D_Flush();

  if (!clip)
  {
    C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
    return;
  }

  // Screen-space rect, clamped to the screen.
  int const left   = std::clamp(static_cast<int>(std::floor(view.sx(static_cast<float>(clip->left())))), 0, view.width);
  int const top    = std::clamp(static_cast<int>(std::floor(view.sy(static_cast<float>(clip->top())))), 0, SCREEN_H);
  int const right  = std::clamp(static_cast<int>(std::ceil(view.sx(static_cast<float>(clip->right())))), left, view.width);
  int const bottom = std::clamp(static_cast<int>(std::ceil(view.sy(static_cast<float>(clip->bottom())))), top, SCREEN_H);

  // The framebuffer is a 240xwidth portrait buffer rotated by 90 degrees,
  // and the scissor works in framebuffer coordinates.
  C3D_SetScissor(GPU_SCISSOR_NORMAL,
                 static_cast<u32>(SCREEN_H - bottom), static_cast<u32>(view.width - right),
                 static_cast<u32>(SCREEN_H - top), static_cast<u32>(view.width - left));
}

void
N3DSFramebuffer::replay(View const& view, float eye_shift)
{
  C2D_TargetClear(view.target, C2D_Color32(0, 0, 0, 255));
  C2D_SceneBegin(view.target);
  set_scissor(view, nullptr);

  // the zoomed bottom screen in a level shows the game world, no HUD
  bool const world_only = (&view == &m_bottom) &&
                          g_bottom.mode == n3ds::BottomMode::ZOOM &&
                          !g_bottom_view_active;

  auto const visible = [&view](geom::irect const& r) {
    return static_cast<float>(r.right()) > view.visible.left() &&
           static_cast<float>(r.left()) < view.visible.right() &&
           static_cast<float>(r.bottom()) > view.visible.top() &&
           static_cast<float>(r.top()) < view.visible.bottom();
  };

  // in a level the cursor only shows on the screen it is on
  bool const is_bottom = (&view == &m_bottom);
  bool const hide_cursor = g_bottom.mode == n3ds::BottomMode::ZOOM &&
                           (is_bottom ? !g_bottom.cursor_on_bottom : g_bottom.cursor_on_bottom);

  for (Command const& cmd : m_commands)
  {
    if (world_only && !cmd.world && cmd.type != Command::CLIP)
      continue;
    if (cmd.cursor && hide_cursor)
      continue;

    switch (cmd.type)
    {
      case Command::IMAGE:
      {
        if (!visible(cmd.rect))
          break;

        auto const* texture = static_cast<N3DSFramebufferSurfaceImpl const*>(cmd.texture.get());
        float x, y, w, h;
        view.screen_rect(cmd.rect, x, y, w, h);
        x += std::round(eye_shift * cmd.depth);
        if (w <= 0.0f || h <= 0.0f)
          break;

        float left, top, right, bottom;
        texture->get_uv(cmd.src, left, top, right, bottom);

        Tex3DS_SubTexture const subtex = {
          static_cast<u16>(cmd.src.width()), static_cast<u16>(cmd.src.height()),
          left, top, right, bottom
        };
        C2D_Image const image = { texture->get_tex(), &subtex };

        C2D_DrawParams params;
        params.pos.x = x;
        params.pos.y = y;
        params.pos.w = w;
        params.pos.h = h;
        params.center.x = 0.0f;
        params.center.y = 0.0f;
        params.depth = 0.0f;
        params.angle = 0.0f;
        if (!C2D_DrawImage(image, &params, nullptr))
          m_dropped += 1;
        break;
      }

      case Command::FILL:
      {
        if (!visible(cmd.rect))
          break;
        float x, y, w, h;
        view.screen_rect(cmd.rect, x, y, w, h);
        x += std::round(eye_shift * cmd.depth);
        if (w > 0.0f && h > 0.0f && !C2D_DrawRectSolid(x, y, 0.0f, w, h, cmd.color))
          m_dropped += 1;
        break;
      }

      case Command::RECT:
      {
        if (!visible(cmd.rect))
          break;
        float x, y, w, h;
        view.screen_rect(cmd.rect, x, y, w, h);
        x += std::round(eye_shift * cmd.depth);
        if (w <= 0.0f || h <= 0.0f)
          break;

        // One screen pixel wide outline, without overlapping corners so
        // translucent colors stay even.
        C2D_DrawRectSolid(x, y, 0.0f, w, 1.0f, cmd.color);
        if (h > 1.0f)
          C2D_DrawRectSolid(x, y + h - 1.0f, 0.0f, w, 1.0f, cmd.color);
        if (h > 2.0f)
        {
          C2D_DrawRectSolid(x, y + 1.0f, 0.0f, 1.0f, h - 2.0f, cmd.color);
          if (w > 1.0f)
            C2D_DrawRectSolid(x + w - 1.0f, y + 1.0f, 0.0f, 1.0f, h - 2.0f, cmd.color);
        }
        break;
      }

      case Command::LINE:
        // rect holds the two end points
        C2D_DrawLine(view.sx(static_cast<float>(cmd.rect.left())) + eye_shift * cmd.depth,
                     view.sy(static_cast<float>(cmd.rect.top())), cmd.color,
                     view.sx(static_cast<float>(cmd.rect.right())) + eye_shift * cmd.depth,
                     view.sy(static_cast<float>(cmd.rect.bottom())), cmd.color,
                     1.0f, 0.0f);
        break;

      case Command::CLIP:
        set_scissor(view, cmd.has_clip ? &cmd.rect : nullptr);
        break;
    }
  }

  set_scissor(view, nullptr);
}

void
N3DSFramebuffer::push_cliprect(geom::irect const& rect)
{
  if (m_clip_stack.empty())
  {
    m_clip_stack.push_back(rect);
  }
  else
  {
    geom::irect const& top = m_clip_stack.back();
    m_clip_stack.push_back(geom::irect(std::max(top.left(),   rect.left()),
                                       std::max(top.top(),    rect.top()),
                                       std::min(top.right(),  rect.right()),
                                       std::min(top.bottom(), rect.bottom())));
  }

  Command cmd;
  cmd.type = Command::CLIP;
  cmd.rect = m_clip_stack.back();
  cmd.has_clip = true;
  m_commands.push_back(std::move(cmd));
}

void
N3DSFramebuffer::pop_cliprect()
{
  if (!m_clip_stack.empty())
    m_clip_stack.pop_back();

  Command cmd;
  cmd.type = Command::CLIP;
  cmd.has_clip = !m_clip_stack.empty();
  if (cmd.has_clip)
    cmd.rect = m_clip_stack.back();
  m_commands.push_back(std::move(cmd));
}

void
N3DSFramebuffer::draw_surface(FramebufferSurface const& src, geom::ipoint const& pos)
{
  draw_surface(src, geom::irect(geom::ipoint(0, 0), src.get_size()), pos);
}

void
N3DSFramebuffer::draw_surface(FramebufferSurface const& src, geom::irect const& srcrect, geom::ipoint const& pos)
{
  auto const* texture = static_cast<N3DSFramebufferSurfaceImpl const*>(src.get_impl());
  if (!texture || !texture->is_valid())
    return;

  Command cmd;
  cmd.world = m_world;
  cmd.cursor = m_cursor;
  cmd.depth = m_world ? depth_from_z(g_depth_z) : 0.0f;
  cmd.type = Command::IMAGE;
  cmd.texture = src.get_shared_impl(); // keeps it alive until the frame is drawn
  cmd.rect = geom::irect(pos, srcrect.size());
  cmd.src = srcrect;
  m_commands.push_back(std::move(cmd));
}

void
N3DSFramebuffer::draw_surface_scaled(FramebufferSurface const& src, geom::irect const& srcrect, geom::irect const& dstrect)
{
  auto const* texture = static_cast<N3DSFramebufferSurfaceImpl const*>(src.get_impl());
  if (!texture || !texture->is_valid())
    return;

  // the quad's size comes from the destination, so this just works
  Command cmd;
  cmd.world = m_world;
  cmd.cursor = m_cursor;
  cmd.depth = m_world ? depth_from_z(g_depth_z) : 0.0f;
  cmd.type = Command::IMAGE;
  cmd.texture = src.get_shared_impl();
  cmd.rect = dstrect;
  cmd.src = srcrect;
  m_commands.push_back(std::move(cmd));
}

void
N3DSFramebuffer::draw_line(geom::ipoint const& pos1, geom::ipoint const& pos2, Color const& color)
{
  Command cmd;
  cmd.world = m_world;
  cmd.cursor = m_cursor;
  cmd.depth = m_world ? depth_from_z(g_depth_z) : 0.0f;
  cmd.type = Command::LINE;
  cmd.rect = geom::irect(pos1.x(), pos1.y(), pos2.x(), pos2.y());
  cmd.color = to_c2d(color);
  m_commands.push_back(std::move(cmd));
}

void
N3DSFramebuffer::draw_rect(geom::irect const& rect, Color const& color)
{
  Command cmd;
  cmd.world = m_world;
  cmd.cursor = m_cursor;
  cmd.depth = m_world ? depth_from_z(g_depth_z) : 0.0f;
  cmd.type = Command::RECT;
  cmd.rect = rect;
  cmd.color = to_c2d(color);
  m_commands.push_back(std::move(cmd));
}

void
N3DSFramebuffer::fill_rect(geom::irect const& rect, Color const& color)
{
  Command cmd;
  cmd.world = m_world;
  cmd.cursor = m_cursor;
  cmd.depth = m_world ? depth_from_z(g_depth_z) : 0.0f;
  cmd.type = Command::FILL;
  cmd.rect = rect;
  cmd.color = to_c2d(color);
  m_commands.push_back(std::move(cmd));
}

} // namespace pingus

/* EOF */
