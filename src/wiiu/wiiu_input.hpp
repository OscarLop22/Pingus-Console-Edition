// Pingus - A free Lemmings clone
// Copyright (C) 2026 Pingus Wii U port contributors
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

#ifndef HEADER_PINGUS_WIIU_WIIU_INPUT_HPP
#define HEADER_PINGUS_WIIU_WIIU_INPUT_HPP

#include <string_view>

namespace pingus::wiiu::input {

/** Logical buttons, the same on every controller: GamePad, Pro Controller,
    Classic Controller and Wii Remote (A, B, +, -, D-pad, Nunchuk C/Z as
    ZL/ZR... see wiiu_input.cpp). A button counts as pressed while it is
    held on any controller. */
enum class Button
{
  A, B, X, Y,
  L, R, ZL, ZR,
  PLUS, MINUS,
  STICK_L, STICK_R,
  UP, DOWN, LEFT, RIGHT,
  COUNT
};

/** "a", "zr", "stick-l", ... -> Button; COUNT if unknown. */
Button button_from_name(std::string_view name);

/** Stick position, -1..1 per axis, x right, y UP (as on the hardware). */
struct Stick
{
  float x = 0.0f;
  float y = 0.0f;
};

/** Absolute pointer: the GamePad touch screen or a Wii Remote IR pointer. */
struct AbsolutePointer
{
  /** Position, 0..1 over the screen. */
  float x = 0.0f;
  float y = 0.0f;

  /** Increments every time the pointer was moved by touch or IR; compare
      to see whether it moved since the last frame. */
  unsigned int serial = 0;

  /** The touch screen is being touched (counts as a click). */
  bool touching = false;
};

struct State
{
  bool buttons[static_cast<int>(Button::COUNT)] = {};
  Stick left_stick;   // GamePad / Pro / Classic left stick
  Stick right_stick;  // GamePad / Pro / Classic right stick, Nunchuk stick
  AbsolutePointer pointer;

  bool pressed(Button button) const { return buttons[static_cast<int>(button)]; }
};

/** Read all controllers (VPAD, KPAD channels 0-3). Call once per frame. */
State const& poll();

/** The state of the last poll(). */
State const& state();

/** Reading the controllers directly: SDL's Wii U port only reads them for
    opened joysticks. Call after SDL_Init(). */
void init();

/** Stop USB (GameCube adapter) callbacks; before the program exits. */
void shutdown();

} // namespace pingus::wiiu::input

#endif

/* EOF */
