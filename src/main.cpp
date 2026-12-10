// Pingus - A free Lemmings clone
// Copyright (C) 1998-2009 Ingo Ruhnke <grumbel@gmail.com>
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

#include <SDL.h>

#include "pingus/pingus_main.hpp"

#ifdef __3DS__
#  include "n3ds/n3ds.hpp"
#endif
#ifdef __WIIU__
#  include "wiiu/wiiu.hpp"
#endif
#ifdef __vita__
#  include "vita/vita.hpp"
#endif

int main(int argc, char** argv)
{
#ifdef __3DS__
  pingus::n3ds::Platform platform(argc, argv);
  int ret;
  {
    pingus::PingusMain app;
    ret = app.run(platform.argc(), platform.argv());
  }
  platform.exited(ret);
  platform.wait_for_exit();
  return ret;
#elif defined(__WIIU__)
  pingus::wiiu::Platform platform(argc, argv);
  int ret;
  {
    pingus::PingusMain app;
    ret = app.run(platform.argc(), platform.argv());
  }
  platform.exited(ret);
  return ret;
#elif defined(__vita__)
  pingus::vita::Platform platform(argc, argv);
  int ret;
  {
    pingus::PingusMain app;
    ret = app.run(platform.argc(), platform.argv());
  }
  platform.exited(ret);
  return ret;
#else
  pingus::PingusMain app;
  return app.run(argc, argv);
#endif
}

/* EOF */
