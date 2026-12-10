// Pingus - A free Lemmings clone
// Copyright (C) 2026 Pingus PS Vita port contributors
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

#ifndef HEADER_PINGUS_VITA_VITA_DRIVER_HPP
#define HEADER_PINGUS_VITA_VITA_DRIVER_HPP

#include <vector>

#include "engine/input/driver.hpp"

namespace pingus::input {

class VitaPointer;
class VitaScroller;

/** Input driver for the PS Vita buttons, sticks and front touch screen,
    used by data/controller/vita.scm:

    - (vita:button (button "cross"))  cross, circle, square, triangle, l, r,
                                      start, select, up, down, left, right,
                                      and "touch" (the front touch screen)
    - (vita:pointer (speed 1000))     the cursor: touch screen and left stick
    - (vita:scroller (speed 1000))    the right stick */
class VitaDriver : public Driver
{
public:
  /** Button index for the front touch screen. */
  static constexpr int kTouch = -1;

  struct Stick
  {
    float x; // -1 (left) .. 1 (right)
    float y; // -1 (down) .. 1 (up)
  };

  struct State
  {
    unsigned int buttons = 0; // SCE_CTRL_* bits
    Stick left_stick = { 0.0f, 0.0f };
    Stick right_stick = { 0.0f, 0.0f };
    bool touching = false;
    float touch_x = 0.0f; // 0..1
    float touch_y = 0.0f; // 0..1
  };

public:
  VitaDriver();
  ~VitaDriver() override;

  std::string get_name() const override { return "vita"; }
  void update(float delta) override;

  std::unique_ptr<Button> create_button(prio::ReaderObject const& reader, Control* parent) override;
  std::unique_ptr<Axis> create_axis(prio::ReaderObject const& reader, Control* parent) override;
  std::unique_ptr<Scroller> create_scroller(prio::ReaderObject const& reader, Control* parent) override;
  std::unique_ptr<Pointer> create_pointer(prio::ReaderObject const& reader, Control* parent) override;
  std::unique_ptr<Keyboard> create_keyboard(prio::ReaderObject const& reader, Control* parent) override;

private:
  struct ButtonBinding
  {
    Button* binding;
    int button; // SCE_CTRL_* bit, or kTouch
    bool pressed;
  };

  std::vector<ButtonBinding> m_buttons;
  std::vector<VitaPointer*> m_pointers;
  std::vector<VitaScroller*> m_scrollers;
  State m_state;

private:
  VitaDriver(VitaDriver const&) = delete;
  VitaDriver& operator=(VitaDriver const&) = delete;
};

} // namespace pingus::input

#endif

/* EOF */
