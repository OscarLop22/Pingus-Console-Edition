// Pingus - A free Lemmings clone
// Copyright (C) 2008 Ingo Ruhnke <grumbel@gmail.com>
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

#include "engine/display/sdl_framebuffer.hpp"

#include <SDL_image.h>
#include <sstream>

#include <logmich/log.hpp>

#include "engine/display/sdl_framebuffer_surface_impl.hpp"

#ifdef __3DS__
#  include "n3ds/n3ds.hpp"
#endif
#ifdef __WIIU__
#  include "wiiu/wiiu.hpp"
#endif
#ifdef __vita__
#  include "vita/vita.hpp"
#endif

namespace pingus {

namespace {

SDL_Rect Intersection(SDL_Rect* r1, SDL_Rect* r2)
{
  SDL_Rect rect;
  rect.x = std::max(r1->x, r2->x);
  rect.y = std::max(r1->y, r2->y);
  int endx = std::min(r1->x + r1->w, r2->x + r2->w);
  rect.w = static_cast<Uint16>(std::max(endx - rect.x, 0));
  int endy = std::min(r1->y + r1->h, r2->y + r2->h);
  rect.h = static_cast<Uint16>(std::max(endy - rect.y, 0));
  return rect;
}

} // namespace

SDLFramebuffer::SDLFramebuffer() :
  m_window(nullptr),
  m_renderer(nullptr),
  cliprect_stack()
#if defined(__3DS__) || defined(__WIIU__) || defined(__vita__)
  , m_logical_size()
#endif
{
}

SDLFramebuffer::~SDLFramebuffer()
{
  SDL_DestroyRenderer(m_renderer);
  SDL_DestroyWindow(m_window);
}

FramebufferSurface
SDLFramebuffer::create_surface(Surface const& surface)
{
#ifdef __vita__
  vita::ScopedLoad const timer(vita::Load::TEXTURE);
#endif
  return FramebufferSurface(new SDLFramebufferSurfaceImpl(m_renderer, surface.get_surface()));
}

Surface
SDLFramebuffer::make_screenshot() const
{
  int w;
  int h;
  if (SDL_GetRendererOutputSize(m_renderer, &w, &h) != 0)
  {
    log_error("SDL_GetRenderOutputgeom::isize failed: {}", SDL_GetError());
    return Surface();
  }
  else
  {
    Surface screenshot(w, h);
    int ret = SDL_RenderReadPixels(m_renderer, nullptr,
                                   SDL_PIXELFORMAT_ABGR8888,
                                   screenshot.get_data(),
                                   screenshot.get_pitch());
    if (ret != 0)
    {
      log_error("{}", SDL_GetError());
    }

    return screenshot;
  }
}

void
SDLFramebuffer::draw_surface(FramebufferSurface const& surface, geom::ipoint const& pos)
{
  SDLFramebufferSurfaceImpl* impl = dynamic_cast<SDLFramebufferSurfaceImpl*>(surface.get_impl());
  SDL_Texture* texture = impl->get_texture();

  SDL_Rect dstrect;
  dstrect.x = static_cast<Sint16>(pos.x());
  dstrect.y = static_cast<Sint16>(pos.y());
  dstrect.w = surface.get_width();
  dstrect.h = surface.get_height();

  // FIXME: push render state
  SDL_SetRenderDrawBlendMode(m_renderer, SDL_BLENDMODE_BLEND);
  SDL_RenderCopy(m_renderer, texture, nullptr, &dstrect);
  // FIXME: pop render state
}

void
SDLFramebuffer::draw_surface(FramebufferSurface const& surface, geom::irect const& srcrect, geom::ipoint const& pos)
{
  SDLFramebufferSurfaceImpl* impl = dynamic_cast<SDLFramebufferSurfaceImpl*>(surface.get_impl());
  SDL_Texture* texture = impl->get_texture();

  SDL_Rect dstrect;
  dstrect.x = static_cast<Sint16>(pos.x());
  dstrect.y = static_cast<Sint16>(pos.y());
  dstrect.w = srcrect.width();
  dstrect.h = srcrect.height();

  SDL_Rect sdlsrcrect;
  sdlsrcrect.x = static_cast<Sint16>(srcrect.left());
  sdlsrcrect.y = static_cast<Sint16>(srcrect.top());
  sdlsrcrect.w = static_cast<Uint16>(srcrect.width());
  sdlsrcrect.h = static_cast<Uint16>(srcrect.height());

  // FIXME: push render state
  SDL_SetRenderDrawBlendMode(m_renderer, SDL_BLENDMODE_BLEND);
  SDL_RenderCopy(m_renderer, texture, &sdlsrcrect, &dstrect);
  // FIXME: pop render state
}

void
SDLFramebuffer::draw_line(geom::ipoint const& pos1, geom::ipoint const& pos2, Color const& color)
{
  // FIXME: push render state
  SDL_SetRenderDrawBlendMode(m_renderer, SDL_BLENDMODE_BLEND);
  SDL_SetRenderDrawColor(m_renderer, color.r, color.g, color.b, color.a);
  SDL_RenderDrawLine(m_renderer, pos1.x(), pos1.y(), pos2.x(), pos2.y());
  // FIXME: pop render state
}

void
SDLFramebuffer::draw_rect(geom::irect const& rect_, Color const& color)
{
  geom::irect rect = geom::normalize(rect_);

  SDL_Rect sdl_rect;
  sdl_rect.x = rect.left();
  sdl_rect.y = rect.top();
  sdl_rect.w = rect.width();
  sdl_rect.h = rect.height();

  // FIXME: push render state
  SDL_SetRenderDrawBlendMode(m_renderer, SDL_BLENDMODE_BLEND);
  SDL_SetRenderDrawColor(m_renderer, color.r, color.g, color.b, color.a);
  SDL_RenderDrawRect(m_renderer, &sdl_rect);
  // FIXME: pop render state
}

void
SDLFramebuffer::fill_rect(geom::irect const& rect_, Color const& color)
{
  geom::irect rect = geom::normalize(rect_);

  SDL_Rect sdl_rect;
  sdl_rect.x = rect.left();
  sdl_rect.y = rect.top();
  sdl_rect.w = rect.width();
  sdl_rect.h = rect.height();

  SDL_SetRenderDrawBlendMode(m_renderer, SDL_BLENDMODE_BLEND);
  SDL_SetRenderDrawColor(m_renderer, color.r, color.g, color.b, color.a);
  SDL_RenderFillRect(m_renderer, &sdl_rect);
}

void
SDLFramebuffer::flip()
{
  SDL_RenderPresent(m_renderer);
#ifdef __3DS__
  n3ds::frame();
#endif
#ifdef __WIIU__
  wiiu::frame();
#endif
#ifdef __vita__
  vita::frame();
#endif
}

void
SDLFramebuffer::update_rects(std::vector<geom::irect> const& rects)
{
  flip();
}

geom::isize
SDLFramebuffer::get_size() const
{
#if defined(__3DS__) || defined(__WIIU__) || defined(__vita__)
  return m_logical_size;
#endif
  int w;
  int h;
  SDL_GetWindowSize(m_window, &w, &h);
  return geom::isize(w, h);
}

void
SDLFramebuffer::set_video_mode(geom::isize const& size, bool fullscreen, bool resizable)
{
#ifdef __3DS__
  // The window always covers the whole top screen (400x240), there is no
  // windowed mode and no GPU renderer in SDL2 for the 3DS: render with the
  // software renderer at the requested logical size and let SDL scale it.
  m_logical_size = size;

  if (!m_window)
  {
    m_window = SDL_CreateWindow("Pingus " PROJECT_VERSION,
                                SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                                400, 240, SDL_WINDOW_FULLSCREEN);
    if (m_window == nullptr)
    {
      throw std::runtime_error(std::string("SDL_CreateWindow failed: ") + SDL_GetError());
    }

    m_renderer = SDL_CreateRenderer(m_window, -1, 0);
    if (m_renderer == nullptr)
    {
      throw std::runtime_error(std::string("SDL_CreateRenderer failed: ") + SDL_GetError());
    }

    SDL_RendererInfo info;
    if (SDL_GetRendererInfo(m_renderer, &info) == 0)
    {
      int w = 0;
      int h = 0;
      SDL_GetRendererOutputSize(m_renderer, &w, &h);
      log_info("3DS renderer: {}, output {}x{}", info.name, w, h);
    }
  }

  if (SDL_RenderSetLogicalSize(m_renderer, size.width(), size.height()) != 0)
  {
    log_error("SDL_RenderSetLogicalSize({}x{}) failed: {}", size.width(), size.height(), SDL_GetError());
  }
  log_info("3DS logical size: {}x{}", size.width(), size.height());
  return;
#endif

#ifdef __WIIU__
  constexpr int kWiiULogicalWidth = 1280;
  constexpr int kWiiULogicalHeight = 720;

  // SDL's Wii U driver sets the TV up in the resolution of the system
  // settings (480p, 720p or 1080p) and draws the window on the TV and,
  // scaled, on the GamePad. The window has the TV's resolution, the game
  // always lays itself out at 1280x720 (at 1080p everything was too small,
  // especially on the GamePad) and the GX2 renderer scales it.
  (void)size;
  if (!m_window)
  {
    SDL_DisplayMode mode;
    int width = 1280;
    int height = 720;
    if (SDL_GetDesktopDisplayMode(0, &mode) == 0 && mode.w > 0 && mode.h > 0)
    {
      width = mode.w;
      height = mode.h;
    }
    else
    {
      log_warn("SDL_GetDesktopDisplayMode failed ({}), using 1280x720", SDL_GetError());
    }
    m_logical_size = geom::isize(kWiiULogicalWidth, kWiiULogicalHeight);

    m_window = SDL_CreateWindow("Pingus " PROJECT_VERSION,
                                SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                                width, height, SDL_WINDOW_FULLSCREEN);
    if (m_window == nullptr)
    {
      throw std::runtime_error(std::string("SDL_CreateWindow failed: ") + SDL_GetError());
    }

    m_renderer = SDL_CreateRenderer(m_window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (m_renderer == nullptr)
    {
      log_warn("accelerated renderer failed ({}), trying any renderer", SDL_GetError());
      m_renderer = SDL_CreateRenderer(m_window, -1, 0);
    }
    if (m_renderer == nullptr)
    {
      throw std::runtime_error(std::string("SDL_CreateRenderer failed: ") + SDL_GetError());
    }

    if (SDL_RenderSetLogicalSize(m_renderer, kWiiULogicalWidth, kWiiULogicalHeight) != 0)
    {
      log_error("SDL_RenderSetLogicalSize({}x{}) failed: {}",
                kWiiULogicalWidth, kWiiULogicalHeight, SDL_GetError());
    }

    SDL_RendererInfo info;
    if (SDL_GetRendererInfo(m_renderer, &info) == 0)
    {
      int w = 0;
      int h = 0;
      SDL_GetRendererOutputSize(m_renderer, &w, &h);
      log_info("Wii U renderer: {}, TV {}x{}, logical {}x{}, output {}x{}, max texture {}x{}",
               info.name, width, height, kWiiULogicalWidth, kWiiULogicalHeight,
               w, h, info.max_texture_width, info.max_texture_height);
    }
  }
  return;
#endif

#ifdef __vita__
  // The PS Vita has a single fixed mode, 960x544. The game lays itself out
  // at exactly that size, so nothing is scaled; SDL's GXM renderer draws.
  constexpr int kVitaWidth = 960;
  constexpr int kVitaHeight = 544;

  (void)size;
  if (!m_window)
  {
    m_logical_size = geom::isize(kVitaWidth, kVitaHeight);

    m_window = SDL_CreateWindow("Pingus " PROJECT_VERSION,
                                SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                                kVitaWidth, kVitaHeight, SDL_WINDOW_FULLSCREEN);
    if (m_window == nullptr)
    {
      throw std::runtime_error(std::string("SDL_CreateWindow failed: ") + SDL_GetError());
    }

    m_renderer = SDL_CreateRenderer(m_window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (m_renderer == nullptr)
    {
      log_warn("accelerated renderer failed ({}), trying any renderer", SDL_GetError());
      m_renderer = SDL_CreateRenderer(m_window, -1, 0);
    }
    if (m_renderer == nullptr)
    {
      throw std::runtime_error(std::string("SDL_CreateRenderer failed: ") + SDL_GetError());
    }

    if (SDL_RenderSetLogicalSize(m_renderer, kVitaWidth, kVitaHeight) != 0)
    {
      log_error("SDL_RenderSetLogicalSize({}x{}) failed: {}", kVitaWidth, kVitaHeight, SDL_GetError());
    }

    SDL_RendererInfo info;
    if (SDL_GetRendererInfo(m_renderer, &info) == 0)
    {
      int w = 0;
      int h = 0;
      SDL_GetRendererOutputSize(m_renderer, &w, &h);
      log_info("Vita renderer: {}, output {}x{}, max texture {}x{}",
               info.name, w, h, info.max_texture_width, info.max_texture_height);
    }
  }
  return;
#endif

  if (m_window)
  {
    if (!fullscreen)
    {
      SDL_SetWindowSize(m_window, size.width(), size.height());
      SDL_SetWindowFullscreen(m_window, 0);
    }
    else
    {
      SDL_DisplayMode mode;
      mode.w = size.width();
      mode.h = size.height();
      mode.refresh_rate = 0;
      mode.driverdata = nullptr;

      if (SDL_SetWindowDisplayMode(m_window, &mode) != 0)
      {
        log_error("failed to set display mode: {}", SDL_GetError());
      }
      SDL_SetWindowFullscreen(m_window, SDL_WINDOW_FULLSCREEN);
    }
  }
  else
  {
    Uint32 flags = 0;

    if (fullscreen)
    {
      flags |= SDL_WINDOW_FULLSCREEN;
    }
    else if (resizable)
    {
      flags |= SDL_WINDOW_RESIZABLE;
    }

    m_window = SDL_CreateWindow("Pingus " PROJECT_VERSION,
                                SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                                size.width(), size.height(),
                                flags);
    if(m_window == nullptr)
    {
      std::ostringstream msg;
      msg << "Couldn't set video mode (" << size.width() << "x" << size.height() << "): " << SDL_GetError();
      throw std::runtime_error(msg.str());
    }
    SDL_SetWindowIcon(m_window, IMG_Load(Pathname("images/icons/pingus.png", Pathname::DATA_PATH).get_sys_path().c_str()));

    m_renderer = SDL_CreateRenderer(m_window, -1, SDL_RENDERER_ACCELERATED);
  }
}

bool
SDLFramebuffer::is_fullscreen() const
{
  return SDL_GetWindowFlags(m_window) & SDL_WINDOW_FULLSCREEN;
}

bool
SDLFramebuffer::is_resizable() const
{
  return SDL_GetWindowFlags(m_window) & SDL_WINDOW_RESIZABLE;
}

bool
SDLFramebuffer::has_grab() const
{
  return SDL_GetWindowGrab(m_window);
}

void
SDLFramebuffer::push_cliprect(geom::irect const& rect)
{
  SDL_Rect sdl_rect;
  sdl_rect.x = static_cast<Sint16>(rect.left());
  sdl_rect.y = static_cast<Sint16>(rect.top());
  sdl_rect.w = static_cast<Uint16>(rect.width());
  sdl_rect.h = static_cast<Uint16>(rect.height());

  if (!cliprect_stack.empty())
  {
    sdl_rect = Intersection(&cliprect_stack.back(), &sdl_rect);
  }

  cliprect_stack.push_back(sdl_rect);
  SDL_RenderSetClipRect(m_renderer, &cliprect_stack.back());
}

void
SDLFramebuffer::pop_cliprect()
{
  cliprect_stack.pop_back();
  if (cliprect_stack.empty())
    SDL_RenderSetClipRect(m_renderer, nullptr);
  else
    SDL_RenderSetClipRect(m_renderer, &cliprect_stack.back());
}

} // namespace pingus

/* EOF */
