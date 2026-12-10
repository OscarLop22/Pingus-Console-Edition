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

#include "wiiu/wiiu_gcadapter.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <malloc.h>
#include <mutex>

#include <logmich/log.hpp>
#include <nsyshid/hid.h>

namespace pingus::wiiu::gcadapter {

namespace {

constexpr uint16_t kVendorId = 0x057e;
constexpr uint16_t kProductId = 0x0337;

constexpr int kMaxAdapters = 2;
constexpr int kPorts = 4;

// Report: 0x21, then per port 9 bytes:
// status, buttons1, buttons2, stick x, stick y, c x, c y, L analog, R analog
constexpr uint32_t kReportSize = 37;
constexpr uint8_t kReportId = 0x21;
constexpr uint8_t kInitCommand = 0x13;

// buttons1
constexpr uint8_t kA = 0x01;
constexpr uint8_t kB = 0x02;
constexpr uint8_t kX = 0x04;
constexpr uint8_t kY = 0x08;
constexpr uint8_t kDLeft = 0x10;
constexpr uint8_t kDRight = 0x20;
constexpr uint8_t kDDown = 0x40;
constexpr uint8_t kDUp = 0x80;
// buttons2
constexpr uint8_t kStart = 0x01;
constexpr uint8_t kZ = 0x02;
constexpr uint8_t kR = 0x04;
constexpr uint8_t kL = 0x08;

/** Analog trigger value counting as pressed (the digital click needs the
    trigger pushed all the way). */
constexpr uint8_t kTriggerThreshold = 150;

/** Stick deflection of a GameCube controller: about +-100 around the
    center. */
constexpr float kStickRange = 100.0f;

struct Port
{
  bool connected = false;
  bool has_origin = false;
  uint8_t buttons1 = 0;
  uint8_t buttons2 = 0;
  uint8_t stick[4] = {};  // main x, main y, c x, c y
  uint8_t origin[4] = {}; // the sticks at rest, taken when connected
  uint8_t trigger_l = 0;
  uint8_t trigger_r = 0;
};

struct Adapter
{
  bool used = false;
  bool attached = false;
  uint32_t handle = 0;
  uint8_t* buffer = nullptr; // 64-byte aligned, as nsyshid wants
  Port ports[kPorts];
};

// recursive: nsyshid might complete a request from inside the call
std::recursive_mutex g_mutex;
Adapter g_adapters[kMaxAdapters];
HIDClient g_client;
bool g_initialized = false;

void read_callback(uint32_t handle, int32_t error, uint8_t* buffer,
                   uint32_t transferred, void* context);

void start_read(Adapter* adapter)
{
  int32_t const ret = HIDRead(adapter->handle, adapter->buffer, kReportSize,
                              read_callback, adapter);
  if (ret < 0)
  {
    log_error("GameCube adapter: HIDRead failed: {}", ret);
  }
}

void parse_report(Adapter& adapter, uint8_t const* report, uint32_t size)
{
  if (size < kReportSize || report[0] != kReportId)
    return;

  for (int i = 0; i < kPorts; ++i)
  {
    uint8_t const* data = report + 1 + 9 * i;
    Port& port = adapter.ports[i];

    // status bits 4-5: 1 = wired controller, 2 = wireless (WaveBird)
    bool const connected = ((data[0] >> 4) & 0x3) != 0;
    if (connected != port.connected)
    {
      log_info("GameCube adapter: controller {} {}", i + 1,
               connected ? "connected" : "disconnected");
      port.connected = connected;
      port.has_origin = false;
    }
    if (!connected)
      continue;

    port.buttons1 = data[1];
    port.buttons2 = data[2];
    std::memcpy(port.stick, data + 3, 4);
    port.trigger_l = data[7];
    port.trigger_r = data[8];

    if (!port.has_origin)
    {
      std::memcpy(port.origin, port.stick, 4);
      port.has_origin = true;
    }
  }
}

void read_callback(uint32_t /*handle*/, int32_t error, uint8_t* buffer,
                   uint32_t transferred, void* context)
{
  Adapter* adapter = static_cast<Adapter*>(context);
  std::lock_guard<std::recursive_mutex> lock(g_mutex);

  if (!adapter->attached || !g_initialized)
    return; // unplugged or shutting down: no more reads

  if (error < 0)
  {
    log_warn("GameCube adapter: read error {}", error);
    return;
  }

  parse_report(*adapter, buffer, transferred);
  start_read(adapter);
}

void write_callback(uint32_t /*handle*/, int32_t error, uint8_t* /*buffer*/,
                    uint32_t /*transferred*/, void* context)
{
  Adapter* adapter = static_cast<Adapter*>(context);
  std::lock_guard<std::recursive_mutex> lock(g_mutex);

  if (!adapter->attached || !g_initialized)
    return;

  if (error < 0)
  {
    log_error("GameCube adapter: init command failed: {}", error);
    return;
  }

  start_read(adapter);
}

int32_t attach_callback(HIDClient* /*client*/, HIDDevice* device, HIDAttachEvent event)
{
  if (device->vid != kVendorId || device->pid != kProductId)
    return HID_DEVICE_DETACH; // not ours

  std::lock_guard<std::recursive_mutex> lock(g_mutex);

  if (event == HID_DEVICE_ATTACH)
  {
    Adapter* adapter = nullptr;
    for (auto& candidate : g_adapters)
    {
      if (!candidate.attached)
      {
        adapter = &candidate;
        break;
      }
    }
    if (!adapter)
    {
      log_warn("GameCube adapter: too many adapters, ignoring one");
      return HID_DEVICE_DETACH;
    }

    // the buffer stays allocated: a cancelled read may still complete
    // into it after the adapter is unplugged
    if (!adapter->buffer)
      adapter->buffer = static_cast<uint8_t*>(memalign(64, 64));
    if (!adapter->buffer)
      return HID_DEVICE_DETACH;

    adapter->used = true;
    adapter->attached = true;
    adapter->handle = device->handle;
    for (auto& port : adapter->ports)
      port = Port();

    log_info("GameCube adapter attached (handle {}, rx {} bytes)",
             device->handle, device->maxPacketSizeRx);

    // switch the adapter on: it only sends reports after this command
    adapter->buffer[0] = kInitCommand;
    int32_t const ret = HIDWrite(adapter->handle, adapter->buffer, 1,
                                 write_callback, adapter);
    if (ret < 0)
    {
      log_error("GameCube adapter: HIDWrite failed: {}", ret);
    }
    return HID_DEVICE_ATTACH;
  }
  else
  {
    for (auto& adapter : g_adapters)
    {
      if (adapter.attached && adapter.handle == device->handle)
      {
        adapter.attached = false;
        for (auto& port : adapter.ports)
          port = Port();
        log_info("GameCube adapter detached");
      }
    }
    return HID_DEVICE_DETACH;
  }
}

float axis(uint8_t value, uint8_t origin)
{
  return std::clamp((static_cast<float>(value) - static_cast<float>(origin)) / kStickRange,
                    -1.0f, 1.0f);
}

void merge_stick(input::Stick& into, float x, float y)
{
  if (x * x + y * y > into.x * into.x + into.y * into.y)
  {
    into.x = x;
    into.y = y;
  }
}

void press(input::State& state, input::Button button)
{
  state.buttons[static_cast<int>(button)] = true;
}

} // namespace

void init()
{
  if (g_initialized)
    return;

  int32_t const ret = HIDSetup();
  if (ret < 0)
  {
    log_warn("GameCube adapter: HIDSetup failed: {}", ret);
    return;
  }

  {
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    g_initialized = true;
  }
  // may call attach_callback right away for an adapter already plugged in
  HIDAddClient(&g_client, attach_callback);
}

void shutdown()
{
  {
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    if (!g_initialized)
      return;
    g_initialized = false;
    for (auto& adapter : g_adapters)
      adapter.attached = false;
  }
  HIDDelClient(&g_client);
  HIDTeardown();
}

void merge(input::State& state)
{
  using input::Button;

  std::lock_guard<std::recursive_mutex> lock(g_mutex);
  for (auto const& adapter : g_adapters)
  {
    if (!adapter.attached)
      continue;

    for (auto const& port : adapter.ports)
    {
      if (!port.connected || !port.has_origin)
        continue;

      if (port.buttons1 & kA) press(state, Button::A);
      if (port.buttons1 & kB) press(state, Button::B);
      if (port.buttons1 & kX) press(state, Button::X);
      if (port.buttons1 & kY) press(state, Button::Y);
      if (port.buttons1 & kDUp) press(state, Button::UP);
      if (port.buttons1 & kDDown) press(state, Button::DOWN);
      if (port.buttons1 & kDLeft) press(state, Button::LEFT);
      if (port.buttons1 & kDRight) press(state, Button::RIGHT);
      if (port.buttons2 & kStart) press(state, Button::PLUS);
      if (port.buttons2 & kZ) press(state, Button::MINUS);
      if ((port.buttons2 & kR) || port.trigger_r >= kTriggerThreshold) press(state, Button::ZR);
      if ((port.buttons2 & kL) || port.trigger_l >= kTriggerThreshold) press(state, Button::R);

      // stick y grows upwards, as on the other controllers
      merge_stick(state.left_stick,
                  axis(port.stick[0], port.origin[0]),
                  axis(port.stick[1], port.origin[1]));
      merge_stick(state.right_stick,
                  axis(port.stick[2], port.origin[2]),
                  axis(port.stick[3], port.origin[3]));
    }
  }
}

} // namespace pingus::wiiu::gcadapter

/* EOF */
