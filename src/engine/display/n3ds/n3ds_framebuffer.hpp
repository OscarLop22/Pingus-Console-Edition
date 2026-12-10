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

#ifndef HEADER_PINGUS_ENGINE_DISPLAY_N3DS_N3DS_FRAMEBUFFER_HPP
#define HEADER_PINGUS_ENGINE_DISPLAY_N3DS_N3DS_FRAMEBUFFER_HPP

#include <citro2d.h>
#include <citro3d.h>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include <geom/rect.hpp>

#include "engine/display/framebuffer.hpp"

namespace pingus {

/** Nintendo 3DS renderer: citro2d on both screens.

    The game keeps a logical resolution (800x480 by default) that is scaled
    to fit the top screen (400x240), 0.5 for 800x480 and 640x480. Textures
    are stored at half resolution (see n3ds_texture_encode.hpp), which looks
    the same at that scale and uses a quarter of the memory.

    The game draws once; the draw calls are recorded and replayed for each
    screen. The bottom (touch) screen shows the whole screen in the menus
    and a 2x zoom around the cursor in a level (n3ds::bottom_set_mode()), so
    pingus can be picked with the touch screen; the input driver maps
    touches back with n3ds::bottom_to_logical().

    Based on the citro2d renderer of the SuperTux 3DS port. */
class N3DSFramebuffer : public Framebuffer
{
public:
  N3DSFramebuffer();
  ~N3DSFramebuffer() override;

  FramebufferSurface create_surface(Surface const& surface) override;

  /** Loads a texture pre-converted at build time (tools/3ds/n3t_convert),
      without decoding the PNG. Returns an empty surface if the file
      doesn't exist or is invalid. */
  FramebufferSurface create_surface_from_n3t(std::string const& filename);

  Surface make_screenshot() const override;

  void set_video_mode(geom::isize const& size, bool fullscreen, bool resizable) override;
  bool is_fullscreen() const override { return true; }
  bool is_resizable() const override { return false; }
  void flip() override;

  void push_cliprect(geom::irect const&) override;
  void pop_cliprect() override;

  void draw_surface(FramebufferSurface const& src, geom::ipoint const& pos) override;
  void draw_surface(FramebufferSurface const& src, geom::irect const& srcrect, geom::ipoint const& pos) override;
  void draw_surface_scaled(FramebufferSurface const& src, geom::irect const& srcrect, geom::irect const& dstrect) override;

  void draw_line(geom::ipoint const& pos1, geom::ipoint const& pos2, Color const& color) override;

  void draw_rect(geom::irect const& rect, Color const& color) override;
  void fill_rect(geom::irect const& rect, Color const& color) override;

  geom::isize get_size() const override { return m_size; }

  /** see n3ds::world_begin() */
  void set_world(bool world) { m_world = world; }
  /** see n3ds::cursor_begin() */
  void set_cursor(bool cursor) { m_cursor = cursor; }

private:
  /** A screen and how logical coordinates map onto it. */
  struct View
  {
    C3D_RenderTarget* target = nullptr;
    int width = 400;
    float scale = 0.5f;
    float offset_x = 0.0f;
    float offset_y = 0.0f;
    geom::frect visible;  // logical area shown, for culling

    float sx(float x) const { return offset_x + x * scale; }
    float sy(float y) const { return offset_y + y * scale; }

    /** Screen-space rect with both edges snapped to whole pixels, so that
        neighbouring rects (ground tiles) stay seamless. */
    void screen_rect(geom::irect const& rect, float& x, float& y, float& w, float& h) const
    {
      float const x0 = std::round(sx(static_cast<float>(rect.left())));
      float const y0 = std::round(sy(static_cast<float>(rect.top())));
      float const x1 = std::round(sx(static_cast<float>(rect.right())));
      float const y1 = std::round(sy(static_cast<float>(rect.bottom())));
      x = x0;
      y = y0;
      w = x1 - x0;
      h = y1 - y0;
    }
  };

  /** A recorded draw call, in logical coordinates. */
  struct Command
  {
    enum Type : uint8_t { IMAGE, FILL, RECT, LINE, CLIP };

    Type type = FILL;
    bool has_clip = false;                           // CLIP: false = no clipping
    bool world = false;                              // game world, not HUD
    bool cursor = false;                             // the mouse cursor
    float depth = 0.0f;                              // 3D: 0 screen plane .. 1 deepest
    u32 color = 0;                                   // FILL, RECT, LINE
    geom::irect rect;                                // destination; LINE: the end points; CLIP: the clip rect
    geom::irect src;                                 // IMAGE: source rect in the image
    std::shared_ptr<FramebufferSurfaceImpl> texture; // IMAGE
  };

  void update_top_view();
  void update_bottom_view();
  /** eye_shift: stereoscopic 3D, how far world draw calls of the deepest
      depth move for this eye (negative: left). */
  void replay(View const& view, float eye_shift);
  void set_scissor(View const& view, geom::irect const* clip);

private:
  View m_top;
  View m_top_default;  // the screen, as set up by set_video_mode()
  View m_bottom;
  C3D_RenderTarget* m_top_right_target = nullptr;  // right eye, stereoscopic 3D
  bool m_stereo = false;
  geom::isize m_size;
  std::vector<Command> m_commands;
  std::vector<geom::irect> m_clip_stack;
  bool m_world = false;
  bool m_cursor = false;
  size_t m_dropped = 0;           // draws citro2d had no room for, this frame
  bool m_dropped_reported = false;

private:
  N3DSFramebuffer(N3DSFramebuffer const&) = delete;
  N3DSFramebuffer& operator=(N3DSFramebuffer const&) = delete;
};

} // namespace pingus

#endif

/* EOF */
