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

#include "engine/input/driver_factory.hpp"

#include "engine/input/core_driver.hpp"
#include "engine/input/sdl_driver.hpp"
#ifdef __WIIU__
#  include "wiiu/wiiu_driver.hpp"
#endif
#ifdef __vita__
#  include "vita/vita_driver.hpp"
#endif
#ifdef __3DS__
#  include "n3ds/n3ds_driver.hpp"
#endif

namespace pingus::input {

SDLDriverFactory::SDLDriverFactory() :
  m_core_driver(),
  m_sdl_driver()
#ifdef __WIIU__
  , m_wiiu_driver()
#endif
#ifdef __vita__
  , m_vita_driver()
#endif
#ifdef __3DS__
  , m_n3ds_driver()
#endif
{
}

SDLDriverFactory::~SDLDriverFactory()
{
}

Driver*
SDLDriverFactory::get(std::string const& name, Manager* manager)
{
  if (name == "sdl")
  {
    if (!m_sdl_driver) {
      m_sdl_driver = std::make_unique<SDLDriver>();
    }

    return m_sdl_driver.get();
  }
#ifdef __WIIU__
  else if (name == "wiiu")
  {
    if (!m_wiiu_driver) {
      m_wiiu_driver = std::make_unique<WiiUDriver>();
    }

    return m_wiiu_driver.get();
  }
#endif
#ifdef __vita__
  else if (name == "vita")
  {
    if (!m_vita_driver) {
      m_vita_driver = std::make_unique<VitaDriver>();
    }

    return m_vita_driver.get();
  }
#endif
#ifdef __3DS__
  else if (name == "n3ds")
  {
    if (!m_n3ds_driver) {
      m_n3ds_driver = std::make_unique<N3DSDriver>();
    }

    return m_n3ds_driver.get();
  }
#endif
  else if (name == "core")
  {
    if (!m_core_driver) {
      m_core_driver = std::make_unique<CoreDriver>(manager);
    }

    return m_core_driver.get();
  }
  else
  {
    return nullptr;
  }
}

void
SDLDriverFactory::update(float delta)
{
  if (m_sdl_driver) {
    m_sdl_driver->update(delta);
  }

#ifdef __WIIU__
  if (m_wiiu_driver) {
    m_wiiu_driver->update(delta);
  }
#endif

#ifdef __vita__
  if (m_vita_driver) {
    m_vita_driver->update(delta);
  }
#endif

#ifdef __3DS__
  if (m_n3ds_driver) {
    m_n3ds_driver->update(delta);
  }
#endif

  if (m_core_driver) {
    m_core_driver->update(delta);
  }
}

void
SDLDriverFactory::dispatch_event(SDL_Event const& event)
{
  if (m_sdl_driver) {
    m_sdl_driver->dispatch_event(event);
  }
}

} // namespace pingus::input

/* EOF */
