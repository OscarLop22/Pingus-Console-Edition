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

#ifndef HEADER_PINGUS_N3DS_N3DS_HPP
#define HEADER_PINGUS_N3DS_N3DS_HPP

#include <cstddef>
#include <string>
#include <vector>

namespace pingus::n3ds {

/** Nintendo 3DS platform glue: debug console, default arguments and the
    per-frame housekeeping the null renderer needs. */
class Platform
{
public:
  Platform(int argc, char** argv);
  ~Platform();

  int argc() const { return static_cast<int>(m_argv.size()) - 1; } // without the trailing nullptr
  char** argv() { return m_argv.data(); }

  /** Record the return value of PingusMain::run() in the log. */
  void exited(int ret);

  /** Keep the debug console on screen after the game ended. */
  void wait_for_exit();

private:
  std::vector<std::string> m_args;
  std::vector<char*> m_argv;

private:
  Platform(Platform const&) = delete;
  Platform& operator=(Platform const&) = delete;
};

/** Texture memory of the citro2d renderer (zero with other renderers). */
struct TextureStats
{
  size_t count;
  size_t memory;
  size_t vram;
};
TextureStats texture_stats();

/** Loading profiler: time spent per kind of work. After every stall (a
    frame that took more than half a second, i.e. something was loading)
    the totals are written to the log as a [LOAD ] line and reset. */
enum class Load
{
  PNG,      // decoding images (IMG_Load)
  ENCODE,   // converting decoded images to GPU textures
  N3T,      // loading pre-converted textures
  SOUND,    // reading sound effects and music files
  COUNT
};

void load_add(Load kind, unsigned long long ticks);

class ScopedLoad
{
public:
  explicit ScopedLoad(Load kind);
  ~ScopedLoad();

private:
  Load m_kind;
  unsigned long long m_start;

private:
  ScopedLoad(ScopedLoad const&) = delete;
  ScopedLoad& operator=(ScopedLoad const&) = delete;
};

/** Music decoding statistics (called from the music thread). */
void audio_decode_add(unsigned long long ticks, int frames, int rate);
void audio_set_core(int core);

/** The citro2d renderer takes over the bottom screen: the debug console
    stops drawing there (the log file still gets everything). */
void release_console();

/** What the bottom (touch) screen shows with the citro2d renderer. */
enum class BottomMode
{
  FULL,  // the whole screen, smaller (menus)
  ZOOM,  // 2x zoom around the cursor (in a level, to pick pingus)
  SPLIT  // the 640x480 logical area below the screen at 0.5 scale: screens
         // laid out for two screens draw their bottom screen part there
         // (the main menu, see split_screen_available())
};

/** True when the citro2d renderer drives both screens, so a screen can
    lay itself out for SPLIT. */
bool split_screen_available();

/** Where the cursor may go in the current mode, logical coordinates
    (in SPLIT: the bottom screen area below the screen, plus the top screen
    with set_pointer_spans_top(); in FULL: the whole bottom screen,
    including the black bars above and below the image). */
void pointer_bounds(float& left, float& top, float& right, float& bottom);

/** SPLIT only: let the cursor go up onto the top screen too (Circle Pad;
    touches are always on the bottom screen). Set every frame. */
void set_pointer_spans_top(bool spans);

/** The logical rect that FULL mode shows on the whole bottom screen
    (800x480 -> x 0..800, y -60..540), e.g. to put a button in a corner of
    the physical screen. */
void full_mode_area(float& left, float& top, float& right, float& bottom);

/** In a level (ZOOM): whether the cursor is on the zoomed touch screen
    (only the game world can be clicked, the cursor stays inside the zoomed
    area and drags it along) or on the top screen (everything, HUD
    included). The cursor is only drawn on its screen. */
bool cursor_on_bottom();
void set_cursor_on_bottom(bool on_bottom);

/** True when the GUI may only give the pointer to the game world (cursor
    on the zoomed touch screen), see GroupComponent::component_at(). */
bool pointer_world_only();

/** Moves the zoomed area (logical pixels) within the screen. */
void bottom_pan(float dx, float dy);

/** The center of the zoomed area as it is now (logical coordinates). */
void bottom_zoom_center(float& x, float& y);

/** Centers the zoomed area on a logical point. */
void bottom_center_on(float x, float y);

/** Draw calls between these are the cursor (see cursor_on_bottom()). */
void cursor_begin();
void cursor_end();

/** Draw calls between world_begin() and world_end() (the playfield and
    the cursor) are the game world; everything else is HUD. The zoomed
    bottom screen in a level shows only the world. Called while rendering. */
void world_begin();
void world_end();

/** The z of the drawing request being rendered (set by DrawingContext).
    With the 3D slider up, world draw calls get a depth from it: the
    background (z -150) deepest, pingus (z 50) closest; HUD stays on the
    screen plane. */
void set_depth_z(float z);

/** Show this logical rect on the top screen in the next frame instead of
    the screen, scaled to fit (e.g. a whole worldmap drawn somewhere off
    the screen). Has to be requested again every frame. */
void top_set_view(float left, float top, float right, float bottom);

/** Same for the bottom screen: show this logical rect, scaled to fit,
    instead of what the mode shows (e.g. a bigger worldmap view). Touches
    and the cursor follow it. Has to be requested again every frame. */
void bottom_set_view(float left, float top, float right, float bottom);

void bottom_set_mode(BottomMode mode);
BottomMode bottom_get_mode();

/** Where the zoomed view should be (the cursor, logical coordinates);
    hold freezes the view, e.g. while the touch screen is touched, so it
    doesn't move under the finger. */
void bottom_set_focus(float x, float y, bool hold);

/** Touch screen pixel to logical coordinates, as shown on the bottom
    screen in the last frame. */
bool bottom_to_logical(float touch_x, float touch_y, float& x, float& y);

/** Called once per frame by the framebuffer (null or SDL): presents the debug
    console, shows a status line and turns START into a quit request. */
void frame();

} // namespace pingus::n3ds

#endif

/* EOF */
