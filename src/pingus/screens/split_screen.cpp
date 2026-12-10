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

#include "pingus/screens/split_screen.hpp"

#include "engine/display/drawing_context.hpp"
#include "engine/display/drawing_request.hpp"
#include "engine/display/sprite.hpp"

#include <algorithm>

#ifdef __3DS__
#  include "n3ds/n3ds.hpp"
#endif

namespace pingus {

namespace {

/** Gap between the screen edge and the blackboard frame. */
constexpr int kMargin = 10;

/** Switches the world (depth) flag while the requests are rendered. */
class DepthMarkerRequest : public DrawingRequest
{
public:
  explicit DepthMarkerRequest(bool begin) :
    DrawingRequest(geom::ipoint(0, 0), 0.0f),
    m_begin(begin)
  {}

  void render(Framebuffer& /*fb*/, geom::irect const& /*rect*/) override
  {
#ifdef __3DS__
    if (m_begin)
      n3ds::world_begin();
    else
      n3ds::world_end();
#endif
  }

private:
  bool m_begin;
};

} // namespace

void draw_depth_begin(DrawingContext& gc)
{
  gc.draw(new DepthMarkerRequest(true));
}

void draw_depth_end(DrawingContext& gc)
{
  gc.draw(new DepthMarkerRequest(false));
}

void draw_split_wood(DrawingContext& gc, Sprite const& wood)
{
  draw_depth_begin(gc);
  for (int y = 0; y < 2 * gc.get_height(); y += wood.get_height())
    for (int x = 0; x < gc.get_width(); x += wood.get_width())
      gc.draw(wood, geom::ipoint(x, y));
  draw_depth_end(gc);
}

void draw_split_blackboard(DrawingContext& gc, Sprite const& blackboard)
{
  int const w = blackboard.get_width();
  int const h = blackboard.get_height();
  int const screen_h = gc.get_height();
  int const left = (gc.get_width() - w) / 2;

  // as much of the board as fits below the top frame on each screen; the
  // board's middle is plain green, so the parts join without a seam
  int const part = std::min(h, screen_h - kMargin);

  draw_depth_begin(gc);

  // top screen: the upper part, with the top frame
  gc.draw_region(blackboard,
                 geom::irect(0, 0, w, part),
                 geom::irect(left, kMargin, left + w, kMargin + part));

  // bottom screen: the lower part, with the bottom frame
  gc.draw_region(blackboard,
                 geom::irect(0, h - part, w, h),
                 geom::irect(left, screen_h, left + w, screen_h + part));

  draw_depth_end(gc);
}

} // namespace pingus

/* EOF */
