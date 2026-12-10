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

#include "pingus/worldmap/worldmap_component.hpp"

#include <algorithm>

#include "engine/display/display.hpp"
#include "pingus/globals.hpp"
#include "pingus/worldmap/pingus.hpp"
#include "pingus/worldmap/worldmap.hpp"

#ifdef __3DS__
#  include "n3ds/n3ds.hpp"
#endif
#include "pingus/worldmap/worldmap_screen.hpp"

namespace pingus::worldmap {

WorldmapComponent::WorldmapComponent(WorldmapScreen* worldmap_screen_) :
  scene_context(new SceneContext),
  overview_context(new SceneContext),
  worldmap_screen(worldmap_screen_),
  m_fast_forward(false)
{
}

WorldmapComponent::~WorldmapComponent()
{
}

void
WorldmapComponent::draw (DrawingContext& gc)
{
  Worldmap* worldmap = worldmap_screen->get_worldmap();

  Rect cliprect = view_rect();

  scene_context->set_rect(cliprect);

  scene_context->clear();
  scene_context->push_modelview();

  worldmap->draw(scene_context->color());

  gc.draw(new SceneContextDrawingRequest(scene_context.get(), Vector2i(0,0), -1000));

  scene_context->pop_modelview();

#ifdef __3DS__
  if (n3ds::split_screen_available())
  {
    // The whole worldmap on the top screen: drawn once more, off to the
    // right of the screen where nothing else is, and the top screen is
    // told to show that area. The bottom screen keeps the normal view.
    constexpr int kOverviewX = 4096;
    overview_context->set_rect(Rect(0, 0, Display::get_width(), Display::get_height()));
    overview_context->clear();
    overview_context->push_modelview();
    overview_context->translate(kOverviewX, 0);
    worldmap->draw_overview(overview_context->color());
    overview_context->pop_modelview();
    gc.draw(new WorldSceneDrawingRequest(overview_context.get(), Vector2i(0,0), -1000));

    // a big part of it around the pingu, kept inside the worldmap
    float const w = static_cast<float>(worldmap->get_width());
    float const h = static_cast<float>(worldmap->get_height());
    float const view_w = std::min(w, static_cast<float>(k3DSTopViewWidth));
    float const view_h = std::min(h, static_cast<float>(k3DSTopViewHeight));
    Vector2f const pingu = worldmap->get_pingus()->get_pos();
    float const vx = std::clamp(pingu.x() - view_w / 2.0f, 0.0f, w - view_w);
    float const vy = std::clamp(pingu.y() - view_h / 2.0f, 0.0f, h - view_h);
    n3ds::top_set_view(static_cast<float>(kOverviewX) + vx, vy,
                       static_cast<float>(kOverviewX) + vx + view_w, vy + view_h);

    // the bottom screen shows the (bigger) camera view
    Size const area = view_area();
    n3ds::bottom_set_view(0.0f, 0.0f, static_cast<float>(area.width()), static_cast<float>(area.height()));
  }
#endif

  // Draw border
  Size const area = view_area();
  if (cliprect != Rect(geom::ipoint(0,0), area))
  {
    Color border_color(0, 0, 0);
    // top
    gc.draw_fillrect(Rect(0, 0, area.width(), cliprect.top()),
                     border_color);
    // bottom
    gc.draw_fillrect(Rect(0, cliprect.bottom(), area.width(), area.height()),
                     border_color);
    // left
    gc.draw_fillrect(Rect(0, cliprect.top(), cliprect.left(), cliprect.bottom()),
                     border_color);
    // right
    gc.draw_fillrect(Rect(cliprect.right(), cliprect.top(), area.width(), cliprect.bottom()),
                     border_color);
  }
}

Size
WorldmapComponent::view_area()
{
#ifdef __3DS__
  if (n3ds::split_screen_available())
    return Size(k3DSViewWidth, k3DSViewHeight);
#endif
  return Size(Display::get_width(), Display::get_height());
}

Rect
WorldmapComponent::view_rect() const
{
  // like WorldmapScreen::get_trans_rect(), for the view area
  Worldmap* worldmap = worldmap_screen->get_worldmap();
  Size const area = view_area();
  return Rect(geom::ipoint(std::max((area.width()  - worldmap->get_width())/2,  0),
                           std::max((area.height() - worldmap->get_height())/2, 0)),
              Size(std::min(area.width(),  worldmap->get_width()),
                   std::min(area.height(), worldmap->get_height())));
}

void
WorldmapComponent::update(float delta)
{
  if (m_fast_forward)
  {
    for (int i = 0; i < globals::fast_forward_time_scale; ++i)
    {
      worldmap_screen->get_worldmap()->update(delta);
    }
  }
  else
  {
    worldmap_screen->get_worldmap()->update(delta);
  }
}

void
WorldmapComponent::on_primary_button_press (int x, int y)
{
  Rect cliprect = view_rect();
  worldmap_screen->get_worldmap()->on_primary_button_press(x - cliprect.left(),
                                                           y - cliprect.top());
}

void
WorldmapComponent::on_pointer_move (int x, int y)
{
  Rect cliprect = view_rect();
  worldmap_screen->get_worldmap()->on_pointer_move(x - cliprect.left(),
                                                   y - cliprect.top());
}

void
WorldmapComponent::on_secondary_button_press (int x, int y)
{
  Rect cliprect = view_rect();
  worldmap_screen->get_worldmap()->on_secondary_button_press(x - cliprect.left(),
                                                             y - cliprect.top());
}

void
WorldmapComponent::on_fast_forward_press()
{
  m_fast_forward = true;
}

void
WorldmapComponent::on_fast_forward_release()
{
  m_fast_forward = false;
}

} // namespace pingus::worldmap

/* EOF */
