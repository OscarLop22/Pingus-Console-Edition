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

#include "n3ds/n3ds_driver.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>

#include <3ds.h>

#include <logmich/log.hpp>

#include "engine/display/display.hpp"
#include "engine/screen/screen_manager.hpp"
#include "n3ds/n3ds.hpp"
#include "pingus/screens/game_session.hpp"
#include "pingus/screens/level_menu.hpp"
#include "pingus/screens/option_menu.hpp"
#include "pingus/screens/pingus_menu.hpp"
#include "pingus/screens/result_screen.hpp"
#include "pingus/screens/start_screen.hpp"
#include "pingus/screens/story_screen.hpp"

namespace pingus::input {

namespace {

constexpr float kDeadZone = 0.15f;

/** Raw range of the sticks (hidCircleRead() / irrstCstickRead()). */
constexpr float kCirclePadRange = 156.0f;
constexpr float kCStickRange = 146.0f;

struct ButtonName
{
  std::string_view name;
  unsigned long long key;
};

/** Moving the zoomed area with L + D-pad, logical pixels per second. */
constexpr float kPanSpeed = 400.0f;
/** ... and with L + C-stick, at full deflection. */
constexpr float kStickPanSpeed = 600.0f;

constexpr unsigned int kDpad = KEY_DUP | KEY_DDOWN | KEY_DLEFT | KEY_DRIGHT;

constexpr ButtonName kButtonNames[] = {
  { "a",      KEY_A },
  { "b",      KEY_B },
  { "x",      KEY_X },
  { "y",      KEY_Y },
  { "l",      KEY_L },
  { "r",      KEY_R },
  { "zl",     KEY_ZL },
  { "zr",     KEY_ZR },
  { "start",  KEY_START },
  { "select", KEY_SELECT },
  { "touch",  N3DSDriver::kTouch },
  // the D-pad without L or R (the camera); KEY_UP etc. would also include
  // the Circle Pad
  { "up",     N3DSDriver::kCameraUp },
  { "down",   N3DSDriver::kCameraDown },
  { "left",   N3DSDriver::kCameraLeft },
  { "right",  N3DSDriver::kCameraRight },
  // R + D-pad
  { "r+up",    N3DSDriver::kRUp },
  { "r+down",  N3DSDriver::kRDown },
  { "r+left",  N3DSDriver::kRLeft },
  { "r+right", N3DSDriver::kRRight },
  // L or R pressed and released on their own (with nothing else)
  { "l-tap",  N3DSDriver::kLTap },
  { "r-tap",  N3DSDriver::kRTap },
};

float stick_axis(int value, float range)
{
  return std::clamp(static_cast<float>(value) / range, -1.0f, 1.0f);
}

/** Dead zone and a quadratic response curve: precise when the stick is
    pushed a little, fast when pushed all the way. Result -1..1 per axis. */
geom::fpoint stick_response(N3DSDriver::Stick const& stick)
{
  float const mag = std::sqrt(stick.x * stick.x + stick.y * stick.y);
  if (mag < kDeadZone)
    return geom::fpoint(0.0f, 0.0f);

  float const scaled = std::min(1.0f, (mag - kDeadZone) / (1.0f - kDeadZone));
  float const factor = scaled * scaled / mag;
  return geom::fpoint(stick.x * factor, stick.y * factor);
}

} // namespace

/** The cursor. The touch screen sets it absolutely (through what the
    bottom screen shows), the Circle Pad moves it from wherever it is. */
class N3DSPointer : public Pointer
{
public:
  N3DSPointer(Control* parent, float speed) :
    Pointer(parent),
    m_speed(speed),
    m_initialized(false)
  {
  }

  void update(Control*) override {}

  /** Puts the cursor somewhere and tells the screen even if it was already
      there (a screen that just started may not know where it is). */
  void warp(geom::fpoint const& new_pos)
  {
    m_initialized = true;
    pos = new_pos;
    notify_parent();
    n3ds::bottom_set_focus(new_pos.x(), new_pos.y(), false);
  }

  void feed(N3DSDriver::State const& state, float delta)
  {
    geom::isize const screen = Display::get_size();
    float const width = static_cast<float>(screen.width());

    // the main menu has its buttons below the screen, on the touch screen
    float min_x, min_y, max_x, max_y;
    n3ds::pointer_bounds(min_x, min_y, max_x, max_y);

    geom::fpoint new_pos = pos;

    if (!m_initialized)
    {
      m_initialized = true;
      new_pos = geom::fpoint((min_x + max_x) / 2.0f, (min_y + max_y) / 2.0f);
    }

    float tx = 0.0f;
    float ty = 0.0f;
    if (state.touching && n3ds::bottom_to_logical(state.touch_x, state.touch_y, tx, ty))
    {
      new_pos = geom::fpoint(tx, ty);
    }
    else
    {
      // speed is given for a 1920 pixel wide screen, like on the Wii U
      geom::fpoint const stick = stick_response(state.circle_pad);
      float const step = m_speed * (width / 1920.0f) * delta;
      new_pos = geom::fpoint(new_pos.x() + stick.x() * step,
                             new_pos.y() - stick.y() * step); // stick y is up
    }

    new_pos = geom::fpoint(std::clamp(new_pos.x(), min_x, max_x - 1.0f),
                           std::clamp(new_pos.y(), min_y, max_y - 1.0f));
    if (new_pos != pos)
      set_pos(new_pos);

    // the zoomed bottom screen follows the cursor, but not while touched
    n3ds::bottom_set_focus(new_pos.x(), new_pos.y(), state.touching);
  }

private:
  float m_speed;
  bool m_initialized;
};

/** Camera scrolling with the C-stick. */
class N3DSScroller : public Scroller
{
public:
  N3DSScroller(Control* parent, float speed) :
    Scroller(parent),
    m_speed(speed),
    m_rest_x(0.0f),
    m_rest_y(0.0f)
  {
  }

  void update(Control*) override {}

  void feed(N3DSDriver::State const& state, float delta_t)
  {
    geom::fpoint const stick = stick_response(state.c_stick);
    if (stick.x() == 0.0f && stick.y() == 0.0f)
    {
      m_rest_x = 0.0f;
      m_rest_y = 0.0f;
      return;
    }

    // The game scrolls by whole pixels, so carry the fractions over to
    // the next frame or slow movements would never move at all.
    // Same sign convention as core:axis-scroller: the scroller delta is
    // the opposite of the camera movement.
    float const dx = -stick.x() * m_speed * delta_t + m_rest_x;
    float const dy = stick.y() * m_speed * delta_t + m_rest_y; // stick y is up
    float const ix = std::trunc(dx);
    float const iy = std::trunc(dy);
    m_rest_x = dx - ix;
    m_rest_y = dy - iy;

    if (ix != 0.0f || iy != 0.0f)
    {
      delta = geom::fpoint(ix, iy);
      notify_parent();
    }
  }

private:
  float m_speed;
  float m_rest_x;
  float m_rest_y;
};

N3DSDriver::N3DSDriver() :
  m_buttons(),
  m_pointers(),
  m_scrollers(),
  m_state(),
  m_irrst(false),
  m_last_mode(n3ds::BottomMode::FULL),
  m_last_keys(0),
  m_l_clean(false),
  m_r_clean(false),
  m_lr_latched(false),
  m_c_stick_ok(false)
{
  // hidInit() (from SDL) normally already started ir:rst, see
  // hidShouldUseIrrst() in n3ds.cpp; the service is reference counted.
  // Without it, irrstCstickRead() would read unmapped memory.
  m_irrst = R_SUCCEEDED(irrstInit());

  bool is_new = false;
  APT_CheckNew3DS(&is_new);
  log_info("n3ds: input driver, {} 3DS, ir:rst (ZL/ZR/C-stick{}) {}",
           is_new ? "New" : "Old", is_new ? "" : " via Circle Pad Pro",
           m_irrst ? "available" : "not available");
}

N3DSDriver::~N3DSDriver()
{
  if (m_irrst)
    irrstExit();
}

void
N3DSDriver::update_bottom_mode()
{
  // zoom in a level (to pick pingus), the main menu split over both
  // screens, the whole screen everywhere else
  n3ds::BottomMode mode = n3ds::BottomMode::FULL;
  bool spans_top = false;
  if (ScreenManager* manager = ScreenManager::instance())
  {
    Screen* screen = manager->get_current_screen().get();
    if (dynamic_cast<GameSession*>(screen))
    {
      mode = n3ds::BottomMode::ZOOM;
    }
    else if ((dynamic_cast<PingusMenu*>(screen) || dynamic_cast<OptionMenu*>(screen) ||
              dynamic_cast<StartScreen*>(screen) || dynamic_cast<ResultScreen*>(screen) ||
              dynamic_cast<StoryScreen*>(screen)) &&
             n3ds::split_screen_available())
    {
      // laid out for two screens, everything to touch on the bottom one
      mode = n3ds::BottomMode::SPLIT;
    }
    else if (auto* level_menu = dynamic_cast<LevelMenu*>(screen); level_menu && level_menu->split_active())
    {
      // levelsets / levels on both screens: the Circle Pad cursor can
      // reach the top screen's ones too
      mode = n3ds::BottomMode::SPLIT;
      spans_top = true;
    }
  }
  n3ds::set_pointer_spans_top(spans_top);
  n3ds::bottom_set_mode(mode);

  // every level starts with the cursor in the middle of the top screen;
  // the playfield is told so right away, as the cursor's last position was
  // on the previous screen's touch screen area, outside the playfield,
  // which left it at (0, 0) and auto-scrolling to the top left
  if (mode == n3ds::BottomMode::ZOOM && m_last_mode != n3ds::BottomMode::ZOOM)
  {
    n3ds::set_cursor_on_bottom(false);
    geom::isize const screen = Display::get_size();
    for (N3DSPointer* pointer : m_pointers)
      pointer->warp(geom::fpoint(static_cast<float>(screen.width()) / 2.0f,
                                 static_cast<float>(screen.height()) / 2.0f));
    log_info("n3ds: level started, cursor centered on the top screen");
  }
  m_last_mode = mode;
}

void
N3DSDriver::update_combos(float delta)
{
  unsigned int const keys = m_state.keys;
  unsigned int const pressed = keys & ~m_last_keys;
  unsigned int const released = m_last_keys & ~keys;
  bool const l = (keys & KEY_L) != 0;
  bool const r = (keys & KEY_R) != 0;
  bool const in_level = (m_last_mode == n3ds::BottomMode::ZOOM);
  bool const c_stick_moved = std::abs(m_state.c_stick.x) > kDeadZone || std::abs(m_state.c_stick.y) > kDeadZone;

  unsigned long long buttons = keys;

  // D-pad: the camera on its own, abilities with R, the zoomed area with L
  if (!l && !r)
  {
    if (keys & KEY_DUP)    buttons |= kCameraUp;
    if (keys & KEY_DDOWN)  buttons |= kCameraDown;
    if (keys & KEY_DLEFT)  buttons |= kCameraLeft;
    if (keys & KEY_DRIGHT) buttons |= kCameraRight;
  }
  else if (r && !l)
  {
    if (keys & KEY_DUP)    buttons |= kRUp;
    if (keys & KEY_DDOWN)  buttons |= kRDown;
    if (keys & KEY_DLEFT)  buttons |= kRLeft;
    if (keys & KEY_DRIGHT) buttons |= kRRight;
  }
  else if (l && !r && in_level)
  {
    float dx = 0.0f;
    float dy = 0.0f;
    if (keys & KEY_DLEFT)  dx -= 1.0f;
    if (keys & KEY_DRIGHT) dx += 1.0f;
    if (keys & KEY_DUP)    dy -= 1.0f;
    if (keys & KEY_DDOWN)  dy += 1.0f;
    n3ds::bottom_pan(dx * kPanSpeed * delta, dy * kPanSpeed * delta);

    geom::fpoint const stick = stick_response(m_state.c_stick);
    n3ds::bottom_pan(stick.x() * kStickPanSpeed * delta, -stick.y() * kStickPanSpeed * delta);

    // With the cursor down there it stays in the middle of the zoomed area
    // while that moves; otherwise the area would keep following the still
    // cursor and hardly move. With the cursor on the top screen the cursor
    // is left alone.
    bool const panning = dx != 0.0f || dy != 0.0f || stick.x() != 0.0f || stick.y() != 0.0f;
    if (panning && n3ds::cursor_on_bottom())
    {
      float cx, cy;
      n3ds::bottom_zoom_center(cx, cy);
      for (N3DSPointer* pointer : m_pointers)
        pointer->warp(geom::fpoint(cx, cy));
    }
  }

  // L + R: the cursor changes screens (in a level). Going down, the zoomed
  // area centers on what the cursor pointed at on the top screen.
  if (l && r)
  {
    if (!m_lr_latched && in_level)
    {
      bool const to_bottom = !n3ds::cursor_on_bottom();
      if (to_bottom && !m_pointers.empty())
      {
        geom::fpoint const pos = m_pointers.front()->get_pos();
        n3ds::bottom_center_on(pos.x(), pos.y());
      }
      n3ds::set_cursor_on_bottom(to_bottom);
      log_info("n3ds: cursor on the {} screen", to_bottom ? "bottom" : "top");
    }
    m_lr_latched = true;
  }
  else if (!l && !r)
  {
    m_lr_latched = false;
  }

  // L or R on their own, pressed and released: a tap (previous / next
  // ability, page in the menus). Anything else meanwhile makes it a combo.
  if (pressed & KEY_L)
    m_l_clean = !r;
  if (pressed & KEY_R)
    m_r_clean = !l;
  if (l && ((keys & (kDpad | KEY_R)) || c_stick_moved))
    m_l_clean = false;
  if (r && ((keys & (kDpad | KEY_L)) || c_stick_moved))
    m_r_clean = false;
  if ((released & KEY_L) && m_l_clean)
    buttons |= kLTap;
  if ((released & KEY_R) && m_r_clean)
    buttons |= kRTap;

  m_state.buttons = buttons;
  m_last_keys = keys;
}

void
N3DSDriver::update(float delta)
{
  // SDL's event pump already called hidScanInput() this frame; these only
  // read its results.
  m_state.keys = hidKeysHeld();
  if (m_irrst)
  {
    irrstScanInput();
    m_state.keys |= irrstKeysHeld();

    circlePosition cstick;
    irrstCstickRead(&cstick);
    Stick const c_stick{ stick_axis(cstick.dx, kCStickRange), stick_axis(cstick.dy, kCStickRange) };
    if (!m_c_stick_ok && std::abs(c_stick.x) < kDeadZone && std::abs(c_stick.y) < kDeadZone)
    {
      m_c_stick_ok = true;
      log_info("n3ds: C-stick at rest, enabled");
    }
    m_state.c_stick = m_c_stick_ok ? c_stick : Stick{ 0.0f, 0.0f };
  }

  circlePosition cpad;
  hidCircleRead(&cpad);
  m_state.circle_pad = Stick{ stick_axis(cpad.dx, kCirclePadRange), stick_axis(cpad.dy, kCirclePadRange) };

  m_state.touching = (m_state.keys & KEY_TOUCH) != 0;
  if (m_state.touching)
  {
    touchPosition touch;
    hidTouchRead(&touch);
    m_state.touch_x = static_cast<float>(touch.px);
    m_state.touch_y = static_cast<float>(touch.py);
  }

  if (!Display::get_framebuffer())
    return; // no window yet, the screen size is unknown

  update_bottom_mode();
  update_combos(delta);

  // touching the touch screen in a level brings the cursor down there
  if (m_state.touching && m_last_mode == n3ds::BottomMode::ZOOM && !n3ds::cursor_on_bottom())
    n3ds::set_cursor_on_bottom(true);

  // pointer first, so a touch clicks where the finger is
  for (N3DSPointer* pointer : m_pointers)
    pointer->feed(m_state, delta);

  for (auto& binding : m_buttons)
  {
    bool const pressed = (m_state.buttons & binding.key) != 0;
    if (pressed != binding.pressed)
    {
      binding.pressed = pressed;
      binding.binding->set_state(pressed ? BUTTON_PRESSED : BUTTON_RELEASED);
    }
  }

  // the C-stick moves the camera, with L held the zoomed area instead
  State scroll_state = m_state;
  if (m_state.keys & KEY_L)
    scroll_state.c_stick = Stick{ 0.0f, 0.0f };
  for (N3DSScroller* scroller : m_scrollers)
    scroller->feed(scroll_state, delta);
}

std::unique_ptr<Button>
N3DSDriver::create_button(prio::ReaderObject const& reader_object, Control* parent)
{
  if (reader_object.get_name() != "n3ds:button")
    return {};

  prio::ReaderMapping reader = reader_object.get_mapping();
  std::string name;
  if (!reader.read("button", name))
  {
    log_error("n3ds:button: missing (button \"name\")");
    return {};
  }

  auto it = std::find_if(std::begin(kButtonNames), std::end(kButtonNames),
                         [&name](ButtonName const& entry) { return entry.name == name; });
  if (it == std::end(kButtonNames))
  {
    log_error("n3ds:button: unknown button '{}'", name);
    return {};
  }

  auto result = std::make_unique<Button>(parent);
  m_buttons.push_back(ButtonBinding{ result.get(), it->key, false });
  return result;
}

std::unique_ptr<Axis>
N3DSDriver::create_axis(prio::ReaderObject const& /*reader*/, Control* /*parent*/)
{
  return {};
}

std::unique_ptr<Scroller>
N3DSDriver::create_scroller(prio::ReaderObject const& reader_object, Control* parent)
{
  if (reader_object.get_name() != "n3ds:scroller")
    return {};

  float speed = 1000.0f;
  reader_object.get_mapping().read("speed", speed);

  auto scroller = std::make_unique<N3DSScroller>(parent, speed);
  m_scrollers.push_back(scroller.get());
  return scroller;
}

std::unique_ptr<Pointer>
N3DSDriver::create_pointer(prio::ReaderObject const& reader_object, Control* parent)
{
  if (reader_object.get_name() != "n3ds:pointer")
    return {};

  float speed = 1000.0f;
  reader_object.get_mapping().read("speed", speed);

  auto pointer = std::make_unique<N3DSPointer>(parent, speed);
  m_pointers.push_back(pointer.get());
  return pointer;
}

std::unique_ptr<Keyboard>
N3DSDriver::create_keyboard(prio::ReaderObject const& /*reader*/, Control* /*parent*/)
{
  return {};
}

} // namespace pingus::input

/* EOF */
