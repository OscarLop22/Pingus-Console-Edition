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

#ifndef HEADER_PINGUS_WIIU_WIIU_HPP
#define HEADER_PINGUS_WIIU_WIIU_HPP

#include <string>
#include <vector>

namespace pingus::wiiu {

/** Directory for config, savegames and the log on the SD card. */
constexpr char const* kUserDir = "fs:/vol/external01/wiiu/apps/pingus/";

/** Wii U platform glue: logging (SD card file, UDP for udplogserver, and
    OSReport for Cemu), default arguments and per-frame statistics.

    The process lifecycle (ProcUI, HOME menu, returning to the Wii U menu)
    is handled by SDL's Wii U video driver: leaving through the HOME menu
    arrives as SDL_QUIT. */
class Platform
{
public:
  Platform(int argc, char** argv);
  ~Platform();

  int argc() const { return static_cast<int>(m_argv.size()) - 1; } // without the trailing nullptr
  char** argv() { return m_argv.data(); }

  /** Record the return value of PingusMain::run() in the log. */
  void exited(int ret);

private:
  std::vector<std::string> m_args;
  std::vector<char*> m_argv;

private:
  Platform(Platform const&) = delete;
  Platform& operator=(Platform const&) = delete;
};

/** Called once SDL is initialized (by the input code). */
void sdl_ready();

/** Called once per frame by the framebuffer: frame rate and memory log. */
void frame();

} // namespace pingus::wiiu

#endif

/* EOF */
