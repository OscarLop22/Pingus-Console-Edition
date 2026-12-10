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

#ifndef HEADER_PINGUS_PINGUS_SCREENS_SPLIT_SCREEN_HPP
#define HEADER_PINGUS_PINGUS_SCREENS_SPLIT_SCREEN_HPP

namespace pingus {

class DrawingContext;
class Sprite;

/** Helpers for menus laid out over two screens (Nintendo 3DS): the top
    screen is the normal screen area, the bottom screen shows the 640x480
    area below it (y = height .. 2 * height, see n3ds::BottomMode::SPLIT). */

/** Draw requests (z 0) between these are background: with stereoscopic
    3D on the 3DS they go behind the screen plane, the text and buttons
    stay on it. Only affects requests with z 0 drawn in between. */
void draw_depth_begin(DrawingContext& gc);
void draw_depth_end(DrawingContext& gc);

/** Tiles the wood background over both screens. */
void draw_split_wood(DrawingContext& gc, Sprite const& wood);

/** One tall blackboard over both screens: its top frame at the top of the
    top screen, its bottom frame at the bottom of the bottom screen, and
    the green going on from one screen to the other. */
void draw_split_blackboard(DrawingContext& gc, Sprite const& blackboard);

} // namespace pingus

#endif

/* EOF */
