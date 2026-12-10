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

#ifndef HEADER_PINGUS_PINGUS_WORLDMAP_WORLDMAP_COMPONENT_HPP
#define HEADER_PINGUS_PINGUS_WORLDMAP_WORLDMAP_COMPONENT_HPP

#include <memory>

#include "engine/gui/gui_manager.hpp"

class SceneContext;

namespace pingus::worldmap {

class WorldmapScreen;
class Worldmap;

class WorldmapComponent : public pingus::gui::Component
{
public:
  WorldmapComponent(WorldmapScreen* worldmap_screen);
  ~WorldmapComponent() override;

  void on_primary_button_press (int x, int y) override;
  void on_secondary_button_press (int x, int y) override;
  void on_pointer_move(int x, int y) override;

  void on_fast_forward_press();
  void on_fast_forward_release();

  void draw (DrawingContext& gc) override;
  void update (float delta) override;

  bool is_at (int, int) override { return true; }

  /** 3DS: the camera view is this big instead of the screen: 4:3 like
      the touch screen, which shows it at 0.5 scale. */
  static constexpr int k3DSViewWidth = 640;
  static constexpr int k3DSViewHeight = 480;

  /** 3DS: the top screen shows this much of the worldmap around the pingu
      (0.25 scale), or the whole worldmap if it is smaller. */
  static constexpr int k3DSTopViewWidth = 1600;
  static constexpr int k3DSTopViewHeight = 960;

  /** The area the camera view covers (screen or 3DS view size). */
  static Size view_area();

private:
  /** Where the worldmap is drawn in view_area(), centered if it's smaller. */
  Rect view_rect() const;

private:
  std::unique_ptr<SceneContext> scene_context;
  /** 3DS: the whole worldmap for the top screen, a world scene of its own
      so it gets stereoscopic depth from its layers. */
  std::unique_ptr<SceneContext> overview_context;
  WorldmapScreen* worldmap_screen;
  bool m_fast_forward;

private:
  WorldmapComponent (WorldmapComponent const&);
  WorldmapComponent& operator= (WorldmapComponent const&);
};

} // namespace pingus::worldmap

#endif

/* EOF */
