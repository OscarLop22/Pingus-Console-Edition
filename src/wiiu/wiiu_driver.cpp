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

#include "wiiu/wiiu_driver.hpp"

#include <algorithm>
#include <cmath>

#include <logmich/log.hpp>

#include "engine/display/display.hpp"

namespace pingus::input {

namespace {

constexpr float kDeadZone = 0.2f;

/** Dead zone and a quadratic response curve: precise when the stick is
    pushed a little, fast when pushed all the way. Result -1..1 per axis. */
geom::fpoint stick_response(wiiu::input::Stick const& stick)
{
  float const mag = std::sqrt(stick.x * stick.x + stick.y * stick.y);
  if (mag < kDeadZone)
    return geom::fpoint(0.0f, 0.0f);

  float const scaled = std::min(1.0f, (mag - kDeadZone) / (1.0f - kDeadZone));
  float const factor = scaled * scaled / mag;
  return geom::fpoint(stick.x * factor, stick.y * factor);
}

} // namespace

/** The cursor. The touch screen and the IR pointer set it absolutely, the
    left stick moves it from wherever it is. */
class WiiUPointer : public Pointer
{
public:
  WiiUPointer(Control* parent, float speed) :
    Pointer(parent),
    m_speed(speed),
    m_serial(0),
    m_initialized(false)
  {
  }

  void update(Control*) override {}

  void feed(wiiu::input::State const& state, float delta)
  {
    geom::isize const screen = Display::get_size();
    float const width = static_cast<float>(screen.width());
    float const height = static_cast<float>(screen.height());

    geom::fpoint new_pos = pos;

    if (!m_initialized || state.pointer.serial != m_serial)
    {
      m_initialized = true;
      m_serial = state.pointer.serial;
      new_pos = geom::fpoint(state.pointer.x * width, state.pointer.y * height);
    }

    // speed is given for a 1920 pixel wide screen
    geom::fpoint const stick = stick_response(state.left_stick);
    float const step = m_speed * (width / 1920.0f) * delta;
    new_pos = geom::fpoint(new_pos.x() + stick.x() * step,
                           new_pos.y() - stick.y() * step); // stick y is up

    new_pos = geom::fpoint(std::clamp(new_pos.x(), 0.0f, width - 1.0f),
                           std::clamp(new_pos.y(), 0.0f, height - 1.0f));
    set_pos(new_pos);
  }

private:
  float m_speed;
  unsigned int m_serial;
  bool m_initialized;
};

/** Camera scrolling with the right stick. */
class WiiUScroller : public Scroller
{
public:
  WiiUScroller(Control* parent, float speed) :
    Scroller(parent),
    m_speed(speed),
    m_rest_x(0.0f),
    m_rest_y(0.0f)
  {
  }

  void update(Control*) override {}

  void feed(wiiu::input::State const& state, float delta_t)
  {
    geom::fpoint const stick = stick_response(state.right_stick);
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

WiiUDriver::WiiUDriver() :
  m_buttons(),
  m_pointers(),
  m_scrollers()
{
  wiiu::input::init();
}

WiiUDriver::~WiiUDriver()
{
  wiiu::input::shutdown();
}

void
WiiUDriver::update(float delta)
{
  wiiu::input::State const& state = wiiu::input::poll();

  if (!Display::get_framebuffer())
    return; // no window yet, the screen size is unknown

  // pointer first, so a touch clicks where the finger is
  for (WiiUPointer* pointer : m_pointers)
    pointer->feed(state, delta);

  for (auto& binding : m_buttons)
  {
    bool const pressed = (binding.button == wiiu::input::Button::COUNT)
      ? state.pointer.touching
      : state.pressed(binding.button);
    if (pressed != binding.pressed)
    {
      binding.pressed = pressed;
      binding.binding->set_state(pressed ? BUTTON_PRESSED : BUTTON_RELEASED);
    }
  }

  for (WiiUScroller* scroller : m_scrollers)
    scroller->feed(state, delta);
}

std::unique_ptr<Button>
WiiUDriver::create_button(prio::ReaderObject const& reader_object, Control* parent)
{
  if (reader_object.get_name() != "wiiu:button")
    return {};

  prio::ReaderMapping reader = reader_object.get_mapping();
  std::string name;
  if (!reader.read("button", name))
  {
    log_error("wiiu:button: missing (button \"name\")");
    return {};
  }

  wiiu::input::Button button = wiiu::input::Button::COUNT;
  if (name != "touch")
  {
    button = wiiu::input::button_from_name(name);
    if (button == wiiu::input::Button::COUNT)
    {
      log_error("wiiu:button: unknown button '{}'", name);
      return {};
    }
  }

  auto result = std::make_unique<Button>(parent);
  m_buttons.push_back(ButtonBinding{ result.get(), button, false });
  return result;
}

std::unique_ptr<Axis>
WiiUDriver::create_axis(prio::ReaderObject const& /*reader*/, Control* /*parent*/)
{
  return {};
}

std::unique_ptr<Scroller>
WiiUDriver::create_scroller(prio::ReaderObject const& reader_object, Control* parent)
{
  if (reader_object.get_name() != "wiiu:scroller")
    return {};

  float speed = 1000.0f;
  reader_object.get_mapping().read("speed", speed);

  auto scroller = std::make_unique<WiiUScroller>(parent, speed);
  m_scrollers.push_back(scroller.get());
  return scroller;
}

std::unique_ptr<Pointer>
WiiUDriver::create_pointer(prio::ReaderObject const& reader_object, Control* parent)
{
  if (reader_object.get_name() != "wiiu:pointer")
    return {};

  float speed = 1000.0f;
  reader_object.get_mapping().read("speed", speed);

  auto pointer = std::make_unique<WiiUPointer>(parent, speed);
  m_pointers.push_back(pointer.get());
  return pointer;
}

std::unique_ptr<Keyboard>
WiiUDriver::create_keyboard(prio::ReaderObject const& /*reader*/, Control* /*parent*/)
{
  return {};
}

} // namespace pingus::input

/* EOF */
