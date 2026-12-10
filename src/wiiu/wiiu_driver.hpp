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

#ifndef HEADER_PINGUS_WIIU_WIIU_DRIVER_HPP
#define HEADER_PINGUS_WIIU_WIIU_DRIVER_HPP

#include <vector>

#include "engine/input/driver.hpp"
#include "wiiu/wiiu_input.hpp"

namespace pingus::input {

class WiiUPointer;
class WiiUScroller;

/** Input driver for the Wii U controllers, used by
    data/controller/wiiu.scm:

    - (wiiu:button (button "a"))  a, b, x, y, l, r, zl, zr, plus, minus,
                                  stick-l, stick-r, up, down, left, right,
                                  and "touch" (the GamePad touch screen)
    - (wiiu:pointer (speed 1000)) the cursor: GamePad touch screen, Wii
                                  Remote IR pointer and the left stick
    - (wiiu:scroller (speed 1000)) the right stick (or Nunchuk stick) */
class WiiUDriver : public Driver
{
public:
  WiiUDriver();
  ~WiiUDriver() override;

  std::string get_name() const override { return "wiiu"; }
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
    wiiu::input::Button button; // COUNT: the touch screen
    bool pressed;
  };

  std::vector<ButtonBinding> m_buttons;
  std::vector<WiiUPointer*> m_pointers;
  std::vector<WiiUScroller*> m_scrollers;

private:
  WiiUDriver(WiiUDriver const&) = delete;
  WiiUDriver& operator=(WiiUDriver const&) = delete;
};

} // namespace pingus::input

#endif

/* EOF */
