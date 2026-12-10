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

#ifndef HEADER_PINGUS_VITA_VITA_HPP
#define HEADER_PINGUS_VITA_VITA_HPP

#include <string>
#include <vector>

namespace pingus::vita {

/** Directory for config, savegames and the log on the memory card. */
constexpr char const* kUserDir = "ux0:data/pingus/";

/** Game data inside the installed VPK (app0:/data). */
constexpr char const* kDataDir = "app0:data";

/** PS Vita platform glue: logging (file on ux0: and sceClibPrintf for
    Vita3K / a kernel log plugin), default arguments and per-frame
    statistics. Input is in vita_driver.cpp. */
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

/** Loading time statistics: what a loading stall was spent on is logged
    with its [LOAD] line. */
enum class Load
{
  PNG,      // decoding images (IMG_Load)
  TEXTURE,  // creating GPU textures from decoded images
  COUNT
};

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

/** Called once per frame by the framebuffer (null or SDL): frame rate and
    memory log. */
void frame();

} // namespace pingus::vita

#endif

/* EOF */
