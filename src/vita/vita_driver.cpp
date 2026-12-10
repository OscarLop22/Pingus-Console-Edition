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

#include "vita/vita_driver.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>

#include <psp2/ctrl.h>
#include <psp2/touch.h>

#include <logmich/log.hpp>

#include "engine/display/display.hpp"

namespace pingus::input {

namespace {

constexpr float kDeadZone = 0.2f;

struct ButtonName
{
  std::string_view name;
  int button;
};

constexpr ButtonName kButtonNames[] = {
  { "cross",    SCE_CTRL_CROSS },
  { "circle",   SCE_CTRL_CIRCLE },
  { "square",   SCE_CTRL_SQUARE },
  { "triangle", SCE_CTRL_TRIANGLE },
  { "l",        SCE_CTRL_LTRIGGER },
  { "r",        SCE_CTRL_RTRIGGER },
  { "start",    SCE_CTRL_START },
  { "select",   SCE_CTRL_SELECT },
  { "up",       SCE_CTRL_UP },
  { "down",     SCE_CTRL_DOWN },
  { "left",     SCE_CTRL_LEFT },
  { "right",    SCE_CTRL_RIGHT },
  { "touch",    VitaDriver::kTouch },
};

/** 0..255 (128 = center) to -1..1 */
float stick_axis(unsigned char value)
{
  return std::clamp((static_cast<float>(value) - 128.0f) / 127.0f, -1.0f, 1.0f);
}

/** Dead zone and a quadratic response curve: precise when the stick is
    pushed a little, fast when pushed all the way. Result -1..1 per axis. */
geom::fpoint stick_response(VitaDriver::Stick const& stick)
{
  float const mag = std::sqrt(stick.x * stick.x + stick.y * stick.y);
  if (mag < kDeadZone)
    return geom::fpoint(0.0f, 0.0f);

  float const scaled = std::min(1.0f, (mag - kDeadZone) / (1.0f - kDeadZone));
  float const factor = scaled * scaled / mag;
  return geom::fpoint(stick.x * factor, stick.y * factor);
}

// front touch panel resolution, from sceTouchGetPanelInfo()
float g_touch_min_x = 0.0f;
float g_touch_min_y = 0.0f;
float g_touch_width = 1920.0f;
float g_touch_height = 1088.0f;

} // namespace

/** The cursor. The touch screen sets it absolutely, the left stick moves
    it from wherever it is. */
class VitaPointer : public Pointer
{
public:
  VitaPointer(Control* parent, float speed) :
    Pointer(parent),
    m_speed(speed),
    m_initialized(false)
  {
  }

  void update(Control*) override {}

  void feed(VitaDriver::State const& state, float delta)
  {
    geom::isize const screen = Display::get_size();
    float const width = static_cast<float>(screen.width());
    float const height = static_cast<float>(screen.height());

    geom::fpoint new_pos = pos;

    if (!m_initialized)
    {
      m_initialized = true;
      new_pos = geom::fpoint(width / 2.0f, height / 2.0f);
    }

    if (state.touching)
    {
      new_pos = geom::fpoint(state.touch_x * width, state.touch_y * height);
    }

    // speed is given for a 1920 pixel wide screen, like on the Wii U
    geom::fpoint const stick = stick_response(state.left_stick);
    float const step = m_speed * (width / 1920.0f) * delta;
    new_pos = geom::fpoint(new_pos.x() + stick.x() * step,
                           new_pos.y() - stick.y() * step); // stick y is up

    new_pos = geom::fpoint(std::clamp(new_pos.x(), 0.0f, width - 1.0f),
                           std::clamp(new_pos.y(), 0.0f, height - 1.0f));
    if (new_pos != pos)
      set_pos(new_pos);
  }

private:
  float m_speed;
  bool m_initialized;
};

/** Camera scrolling with the right stick. */
class VitaScroller : public Scroller
{
public:
  VitaScroller(Control* parent, float speed) :
    Scroller(parent),
    m_speed(speed),
    m_rest_x(0.0f),
    m_rest_y(0.0f)
  {
  }

  void update(Control*) override {}

  void feed(VitaDriver::State const& state, float delta_t)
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

VitaDriver::VitaDriver() :
  m_buttons(),
  m_pointers(),
  m_scrollers(),
  m_state()
{
  sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);
  sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);

  SceTouchPanelInfo info;
  if (sceTouchGetPanelInfo(SCE_TOUCH_PORT_FRONT, &info) >= 0 &&
      info.maxAaX > info.minAaX && info.maxAaY > info.minAaY)
  {
    g_touch_min_x = static_cast<float>(info.minAaX);
    g_touch_min_y = static_cast<float>(info.minAaY);
    g_touch_width = static_cast<float>(info.maxAaX - info.minAaX + 1);
    g_touch_height = static_cast<float>(info.maxAaY - info.minAaY + 1);
  }
  log_info("vita: front touch panel {}x{}", g_touch_width, g_touch_height);
}

VitaDriver::~VitaDriver()
{
}

void
VitaDriver::update(float delta)
{
  // Peek does not consume anything, SDL still sees the same data.
  SceCtrlData pad;
  if (sceCtrlPeekBufferPositive(0, &pad, 1) > 0)
  {
    m_state.buttons = pad.buttons;
    m_state.left_stick = Stick{ stick_axis(pad.lx), -stick_axis(pad.ly) };
    m_state.right_stick = Stick{ stick_axis(pad.rx), -stick_axis(pad.ry) };
  }

  SceTouchData touch;
  if (sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1) > 0)
  {
    m_state.touching = touch.reportNum > 0;
    if (m_state.touching)
    {
      m_state.touch_x = std::clamp((static_cast<float>(touch.report[0].x) - g_touch_min_x) / g_touch_width, 0.0f, 1.0f);
      m_state.touch_y = std::clamp((static_cast<float>(touch.report[0].y) - g_touch_min_y) / g_touch_height, 0.0f, 1.0f);
    }
  }

  if (!Display::get_framebuffer())
    return; // no window yet, the screen size is unknown

  // pointer first, so a touch clicks where the finger is
  for (VitaPointer* pointer : m_pointers)
    pointer->feed(m_state, delta);

  for (auto& binding : m_buttons)
  {
    bool const pressed = (binding.button == kTouch)
      ? m_state.touching
      : (m_state.buttons & static_cast<unsigned int>(binding.button)) != 0;
    if (pressed != binding.pressed)
    {
      binding.pressed = pressed;
      binding.binding->set_state(pressed ? BUTTON_PRESSED : BUTTON_RELEASED);
    }
  }

  for (VitaScroller* scroller : m_scrollers)
    scroller->feed(m_state, delta);
}

std::unique_ptr<Button>
VitaDriver::create_button(prio::ReaderObject const& reader_object, Control* parent)
{
  if (reader_object.get_name() != "vita:button")
    return {};

  prio::ReaderMapping reader = reader_object.get_mapping();
  std::string name;
  if (!reader.read("button", name))
  {
    log_error("vita:button: missing (button \"name\")");
    return {};
  }

  auto it = std::find_if(std::begin(kButtonNames), std::end(kButtonNames),
                         [&name](ButtonName const& entry) { return entry.name == name; });
  if (it == std::end(kButtonNames))
  {
    log_error("vita:button: unknown button '{}'", name);
    return {};
  }

  auto result = std::make_unique<Button>(parent);
  m_buttons.push_back(ButtonBinding{ result.get(), it->button, false });
  return result;
}

std::unique_ptr<Axis>
VitaDriver::create_axis(prio::ReaderObject const& /*reader*/, Control* /*parent*/)
{
  return {};
}

std::unique_ptr<Scroller>
VitaDriver::create_scroller(prio::ReaderObject const& reader_object, Control* parent)
{
  if (reader_object.get_name() != "vita:scroller")
    return {};

  float speed = 1000.0f;
  reader_object.get_mapping().read("speed", speed);

  auto scroller = std::make_unique<VitaScroller>(parent, speed);
  m_scrollers.push_back(scroller.get());
  return scroller;
}

std::unique_ptr<Pointer>
VitaDriver::create_pointer(prio::ReaderObject const& reader_object, Control* parent)
{
  if (reader_object.get_name() != "vita:pointer")
    return {};

  float speed = 1000.0f;
  reader_object.get_mapping().read("speed", speed);

  auto pointer = std::make_unique<VitaPointer>(parent, speed);
  m_pointers.push_back(pointer.get());
  return pointer;
}

std::unique_ptr<Keyboard>
VitaDriver::create_keyboard(prio::ReaderObject const& /*reader*/, Control* /*parent*/)
{
  return {};
}

} // namespace pingus::input

/* EOF */
