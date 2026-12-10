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

#ifndef HEADER_PINGUS_N3DS_N3DS_DRIVER_HPP
#define HEADER_PINGUS_N3DS_N3DS_DRIVER_HPP

#include <vector>

#include "engine/input/driver.hpp"
#include "n3ds/n3ds.hpp"

namespace pingus::input {

class N3DSPointer;
class N3DSScroller;

/** Input driver for the 3DS buttons, Circle Pad, C-stick and touch screen,
    used by data/controller/n3ds.scm:

    - (n3ds:button (button "a"))   a, b, x, y, l, r, start, select, up, down,
                                   left, right (the D-pad), "touch" (the
                                   touch screen) and, on the New 3DS or with
                                   a Circle Pad Pro, zl and zr
    - (n3ds:pointer (speed 1000))  the cursor: Circle Pad, and the touch
                                   screen, through the bottom screen view
                                   (whole screen in menus, zoomed in a level)
    - (n3ds:scroller (speed 1000)) the C-stick (New 3DS, Circle Pad Pro)

    It also switches the bottom screen between the whole screen (menus) and
    the zoom (in a level). */
class N3DSDriver : public Driver
{
public:
  /** Button value for the touch screen. */
  static constexpr unsigned int kTouch = 1u << 20; // KEY_TOUCH

  /** Virtual buttons, above the 32 KEY_* bits: combinations worked out by
      the driver (see update()). */
  static constexpr unsigned long long kCameraUp    = 1ull << 32; // D-pad, no L/R
  static constexpr unsigned long long kCameraDown  = 1ull << 33;
  static constexpr unsigned long long kCameraLeft  = 1ull << 34;
  static constexpr unsigned long long kCameraRight = 1ull << 35;
  static constexpr unsigned long long kRUp         = 1ull << 36; // R + D-pad
  static constexpr unsigned long long kRDown       = 1ull << 37;
  static constexpr unsigned long long kRLeft       = 1ull << 38;
  static constexpr unsigned long long kRRight      = 1ull << 39;
  static constexpr unsigned long long kLTap        = 1ull << 40; // L alone, pressed and released
  static constexpr unsigned long long kRTap        = 1ull << 41;

  struct Stick
  {
    float x; // -1 (left) .. 1 (right)
    float y; // -1 (down) .. 1 (up)
  };

  struct State
  {
    unsigned int keys = 0;  // KEY_* bits, with ZL/ZR/C-stick from ir:rst
    unsigned long long buttons = 0; // keys plus the virtual buttons
    Stick circle_pad = { 0.0f, 0.0f };
    Stick c_stick = { 0.0f, 0.0f };
    bool touching = false;
    float touch_x = 0.0f;   // bottom screen pixels, 0..319
    float touch_y = 0.0f;   // 0..239
  };

public:
  N3DSDriver();
  ~N3DSDriver() override;

  std::string get_name() const override { return "n3ds"; }
  void update(float delta) override;

  std::unique_ptr<Button> create_button(prio::ReaderObject const& reader, Control* parent) override;
  std::unique_ptr<Axis> create_axis(prio::ReaderObject const& reader, Control* parent) override;
  std::unique_ptr<Scroller> create_scroller(prio::ReaderObject const& reader, Control* parent) override;
  std::unique_ptr<Pointer> create_pointer(prio::ReaderObject const& reader, Control* parent) override;
  std::unique_ptr<Keyboard> create_keyboard(prio::ReaderObject const& reader, Control* parent) override;

private:
  void update_bottom_mode();

  /** Works out the virtual buttons and handles the combinations that are
      not game controls: L + R (cursor screen), L + D-pad / C-stick
      (move the zoomed area). */
  void update_combos(float delta);

private:
  struct ButtonBinding
  {
    Button* binding;
    unsigned long long key; // KEY_* bit or virtual button
    bool pressed;
  };

  std::vector<ButtonBinding> m_buttons;
  std::vector<N3DSPointer*> m_pointers;
  std::vector<N3DSScroller*> m_scrollers;
  State m_state;
  bool m_irrst;

  n3ds::BottomMode m_last_mode;
  unsigned int m_last_keys;
  bool m_l_clean;   // L held without anything else since it was pressed
  bool m_r_clean;
  bool m_lr_latched; // L + R handled, until one of them is released
  /** The C-stick only counts once it was seen at rest: without a Circle
      Pad Pro, ir:rst on an Old 3DS might report a stuck value, which would
      scroll the camera on its own. */
  bool m_c_stick_ok;

private:
  N3DSDriver(N3DSDriver const&) = delete;
  N3DSDriver& operator=(N3DSDriver const&) = delete;
};

} // namespace pingus::input

#endif

/* EOF */
