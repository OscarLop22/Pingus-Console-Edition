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

#include "wiiu/wiiu_input.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include <logmich/log.hpp>
#include <padscore/kpad.h>
#include <padscore/wpad.h>
#include <vpad/input.h>

#include "wiiu/wiiu.hpp"
#include "wiiu/wiiu_gcadapter.hpp"

namespace pingus::wiiu::input {

namespace {

constexpr int kKpadChannels = 4;

// The touch screen is calibrated to 1280x720 (VPADGetTPCalibratedPoint).
constexpr float kTouchWidth = 1280.0f;
constexpr float kTouchHeight = 720.0f;

// Wii port technique: the IR pointer loses the sensor bar near the screen
// edges, so map a slightly smaller IR range onto the whole screen to make
// the edges reachable.
constexpr float kIrRange = 0.9f;

// When the IR pointer is lost (fast movements off the sensor bar) keep
// moving it with decaying speed for a few frames, as the Wii port does.
constexpr int kMaxExtrapolationFrames = 6;
constexpr float kExtrapolationDecay = 0.7f;

struct ButtonName
{
  std::string_view name;
  Button button;
};

constexpr ButtonName kButtonNames[] = {
  { "a", Button::A }, { "b", Button::B }, { "x", Button::X }, { "y", Button::Y },
  { "l", Button::L }, { "r", Button::R }, { "zl", Button::ZL }, { "zr", Button::ZR },
  { "plus", Button::PLUS }, { "minus", Button::MINUS },
  { "stick-l", Button::STICK_L }, { "stick-r", Button::STICK_R },
  { "up", Button::UP }, { "down", Button::DOWN }, { "left", Button::LEFT }, { "right", Button::RIGHT },
};

// hardware bit for each Button, per controller type (0 = not available)
struct ButtonBits
{
  uint32_t vpad;
  uint32_t pro;
  uint32_t classic;
  uint32_t wiimote;
};

constexpr ButtonBits kButtonBits[static_cast<int>(Button::COUNT)] = {
  /* A       */ { VPAD_BUTTON_A,       WPAD_PRO_BUTTON_A,       WPAD_CLASSIC_BUTTON_A,     WPAD_BUTTON_A },
  /* B       */ { VPAD_BUTTON_B,       WPAD_PRO_BUTTON_B,       WPAD_CLASSIC_BUTTON_B,     WPAD_BUTTON_B },
  /* X       */ { VPAD_BUTTON_X,       WPAD_PRO_BUTTON_X,       WPAD_CLASSIC_BUTTON_X,     WPAD_BUTTON_1 },
  /* Y       */ { VPAD_BUTTON_Y,       WPAD_PRO_BUTTON_Y,       WPAD_CLASSIC_BUTTON_Y,     WPAD_BUTTON_2 },
  /* L       */ { VPAD_BUTTON_L,       WPAD_PRO_BUTTON_L,       WPAD_CLASSIC_BUTTON_L,     0 },
  /* R       */ { VPAD_BUTTON_R,       WPAD_PRO_BUTTON_R,       WPAD_CLASSIC_BUTTON_R,     0 },
  /* ZL      */ { VPAD_BUTTON_ZL,      WPAD_PRO_BUTTON_ZL,      WPAD_CLASSIC_BUTTON_ZL,    0 },
  /* ZR      */ { VPAD_BUTTON_ZR,      WPAD_PRO_BUTTON_ZR,      WPAD_CLASSIC_BUTTON_ZR,    0 },
  /* PLUS    */ { VPAD_BUTTON_PLUS,    WPAD_PRO_BUTTON_PLUS,    WPAD_CLASSIC_BUTTON_PLUS,  WPAD_BUTTON_PLUS },
  /* MINUS   */ { VPAD_BUTTON_MINUS,   WPAD_PRO_BUTTON_MINUS,   WPAD_CLASSIC_BUTTON_MINUS, WPAD_BUTTON_MINUS },
  /* STICK_L */ { VPAD_BUTTON_STICK_L, WPAD_PRO_BUTTON_STICK_L, 0,                         0 },
  /* STICK_R */ { VPAD_BUTTON_STICK_R, WPAD_PRO_BUTTON_STICK_R, 0,                         0 },
  /* UP      */ { VPAD_BUTTON_UP,      WPAD_PRO_BUTTON_UP,      WPAD_CLASSIC_BUTTON_UP,    WPAD_BUTTON_UP },
  /* DOWN    */ { VPAD_BUTTON_DOWN,    WPAD_PRO_BUTTON_DOWN,    WPAD_CLASSIC_BUTTON_DOWN,  WPAD_BUTTON_DOWN },
  /* LEFT    */ { VPAD_BUTTON_LEFT,    WPAD_PRO_BUTTON_LEFT,    WPAD_CLASSIC_BUTTON_LEFT,  WPAD_BUTTON_LEFT },
  /* RIGHT   */ { VPAD_BUTTON_RIGHT,   WPAD_PRO_BUTTON_RIGHT,   WPAD_CLASSIC_BUTTON_RIGHT, WPAD_BUTTON_RIGHT },
};

bool g_initialized = false;
State g_state;

// last GamePad sample, kept when VPADRead() has no new one
uint32_t g_vpad_hold = 0;
Stick g_vpad_left;
Stick g_vpad_right;

bool g_kpad_connected[kKpadChannels] = {};

// IR pointer
bool g_ir_seen = false;
float g_ir_x = 0.5f;
float g_ir_y = 0.5f;
float g_ir_vel_x = 0.0f;
float g_ir_vel_y = 0.0f;
int g_ir_invalid_frames = 0;

/** Keep the stick with the larger deflection. */
void merge_stick(Stick& into, float x, float y)
{
  if (x * x + y * y > into.x * into.x + into.y * into.y)
  {
    into.x = std::clamp(x, -1.0f, 1.0f);
    into.y = std::clamp(y, -1.0f, 1.0f);
  }
}

void set_pointer(State& state, float x, float y)
{
  x = std::clamp(x, 0.0f, 1.0f);
  y = std::clamp(y, 0.0f, 1.0f);
  if (x != state.pointer.x || y != state.pointer.y)
  {
    state.pointer.x = x;
    state.pointer.y = y;
    state.pointer.serial += 1;
  }
}

void poll_gamepad(State& state)
{
  VPADStatus status;
  VPADReadError error = VPAD_READ_SUCCESS;
  if (VPADRead(VPAD_CHAN_0, &status, 1, &error) >= 1 && error == VPAD_READ_SUCCESS)
  {
    g_vpad_hold = status.hold;
    g_vpad_left = { status.leftStick.x, status.leftStick.y };
    g_vpad_right = { status.rightStick.x, status.rightStick.y };

    VPADTouchData touch;
    VPADGetTPCalibratedPoint(VPAD_CHAN_0, &touch, &status.tpNormal);
    if (touch.touched)
    {
      // keep the old position on an inaccurate axis
      float x = state.pointer.x;
      float y = state.pointer.y;
      if (!(touch.validity & VPAD_INVALID_X))
        x = static_cast<float>(touch.x) / kTouchWidth;
      if (!(touch.validity & VPAD_INVALID_Y))
        y = static_cast<float>(touch.y) / kTouchHeight;
      set_pointer(state, x, y);
      state.pointer.touching = true;
    }
    else
    {
      state.pointer.touching = false;
    }
  }
  else if (error == VPAD_READ_INVALID_CONTROLLER)
  {
    g_vpad_hold = 0;
    g_vpad_left = {};
    g_vpad_right = {};
    state.pointer.touching = false;
  }
  // else: no new sample, keep the previous state

  for (int i = 0; i < static_cast<int>(Button::COUNT); ++i)
  {
    if (g_vpad_hold & kButtonBits[i].vpad)
      state.buttons[i] = true;
  }
  merge_stick(state.left_stick, g_vpad_left.x, g_vpad_left.y);
  merge_stick(state.right_stick, g_vpad_right.x, g_vpad_right.y);
}

void poll_wiimotes(State& state)
{
  bool ir_valid = false;
  float ir_x = g_ir_x;
  float ir_y = g_ir_y;

  for (int chan = 0; chan < kKpadChannels; ++chan)
  {
    KPADStatus status;
    KPADError error = KPAD_ERROR_OK;
    uint32_t const count = KPADReadEx(static_cast<KPADChan>(chan), &status, 1, &error);

    if (error != KPAD_ERROR_OK && error != KPAD_ERROR_NO_SAMPLES)
    {
      if (g_kpad_connected[chan])
      {
        log_info("Wii U: controller {} disconnected", chan);
        g_kpad_connected[chan] = false;
      }
      continue;
    }
    if (count < 1)
      continue;

    if (!g_kpad_connected[chan])
    {
      g_kpad_connected[chan] = true;
      log_info("Wii U: controller {} connected (extension {})", chan,
               static_cast<int>(status.extensionType));
      KPADEnableDPD(static_cast<KPADChan>(chan));
    }

    switch (status.extensionType)
    {
      case WPAD_EXT_PRO_CONTROLLER:
        for (int i = 0; i < static_cast<int>(Button::COUNT); ++i)
        {
          if (status.pro.hold & kButtonBits[i].pro)
            state.buttons[i] = true;
        }
        merge_stick(state.left_stick, status.pro.leftStick.x, status.pro.leftStick.y);
        merge_stick(state.right_stick, status.pro.rightStick.x, status.pro.rightStick.y);
        continue; // no IR pointer, no Wii Remote buttons

      case WPAD_EXT_CLASSIC:
      case WPAD_EXT_MPLUS_CLASSIC:
        for (int i = 0; i < static_cast<int>(Button::COUNT); ++i)
        {
          if (status.classic.hold & kButtonBits[i].classic)
            state.buttons[i] = true;
        }
        merge_stick(state.left_stick, status.classic.leftStick.x, status.classic.leftStick.y);
        merge_stick(state.right_stick, status.classic.rightStick.x, status.classic.rightStick.y);
        break; // the Wii Remote it is plugged into still points and has buttons

      case WPAD_EXT_NUNCHUK:
      case WPAD_EXT_MPLUS_NUNCHUK:
        // Nunchuk stick scrolls (as in the Wii port), C/Z are ZL/ZR
        merge_stick(state.right_stick, status.nunchuk.stick.x, status.nunchuk.stick.y);
        if (status.nunchuk.hold & WPAD_NUNCHUK_BUTTON_Z)
          state.buttons[static_cast<int>(Button::ZR)] = true;
        if (status.nunchuk.hold & WPAD_NUNCHUK_BUTTON_C)
          state.buttons[static_cast<int>(Button::ZL)] = true;
        break;

      default:
        break;
    }

    // Wii Remote buttons
    for (int i = 0; i < static_cast<int>(Button::COUNT); ++i)
    {
      if (status.hold & kButtonBits[i].wiimote)
        state.buttons[i] = true;
    }

    if (!ir_valid && status.posValid > 0)
    {
      ir_valid = true;
      // pos: -1..1 over the screen, positive right and down
      ir_x = std::clamp((status.pos.x / kIrRange + 1.0f) * 0.5f, 0.0f, 1.0f);
      ir_y = std::clamp((status.pos.y / kIrRange + 1.0f) * 0.5f, 0.0f, 1.0f);
    }
  }

  bool moved = false;
  if (ir_valid)
  {
    g_ir_vel_x = ir_x - g_ir_x;
    g_ir_vel_y = ir_y - g_ir_y;
    moved = !g_ir_seen || g_ir_vel_x != 0.0f || g_ir_vel_y != 0.0f;
    g_ir_x = ir_x;
    g_ir_y = ir_y;
    g_ir_invalid_frames = 0;
    g_ir_seen = true;
  }
  else if (g_ir_seen && g_ir_invalid_frames < kMaxExtrapolationFrames &&
           (g_ir_vel_x != 0.0f || g_ir_vel_y != 0.0f))
  {
    // the pointer left the sensor bar range: extrapolate so a fast fling
    // towards the edge actually reaches it
    g_ir_invalid_frames += 1;
    g_ir_x = std::clamp(g_ir_x + g_ir_vel_x, 0.0f, 1.0f);
    g_ir_y = std::clamp(g_ir_y + g_ir_vel_y, 0.0f, 1.0f);
    g_ir_vel_x *= kExtrapolationDecay;
    g_ir_vel_y *= kExtrapolationDecay;
    moved = true;
  }
  else
  {
    // the cursor stays where it is when the pointer is lost
    g_ir_invalid_frames += 1;
  }

  // the touch screen wins while it is touched
  if (moved && !state.pointer.touching)
    set_pointer(state, g_ir_x, g_ir_y);
}

} // namespace

Button button_from_name(std::string_view name)
{
  for (auto const& entry : kButtonNames)
  {
    if (entry.name == name)
      return entry.button;
  }
  return Button::COUNT;
}

void init()
{
  if (g_initialized)
    return;
  g_initialized = true;

  sdl_ready();

  // SDL's joystick driver initializes KPAD too; both calls are harmless.
  KPADInit();
  WPADEnableURCC(TRUE);
  g_state.pointer.x = 0.5f;
  g_state.pointer.y = 0.5f;
  gcadapter::init();
  log_info("Wii U input: GamePad, Pro/Classic Controller, Wii Remote (+ Nunchuk), GameCube adapter");
}

void shutdown()
{
  if (!g_initialized)
    return;
  g_initialized = false;
  gcadapter::shutdown();
}

State const& poll()
{
  if (!g_initialized)
    init();

  // buttons and sticks are rebuilt every frame, the pointer persists
  std::fill(std::begin(g_state.buttons), std::end(g_state.buttons), false);
  g_state.left_stick = {};
  g_state.right_stick = {};

  poll_gamepad(g_state);
  poll_wiimotes(g_state);
  gcadapter::merge(g_state);
  return g_state;
}

State const& state()
{
  return g_state;
}

} // namespace pingus::wiiu::input

/* EOF */
