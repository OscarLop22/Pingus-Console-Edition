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

#ifndef HEADER_PINGUS_ENGINE_SOUND_SOUND_N3DS_HPP
#define HEADER_PINGUS_ENGINE_SOUND_SOUND_N3DS_HPP

#include <memory>
#include <string>

#include "engine/sound/sound_impl.hpp"

namespace pingus::sound {

/** Nintendo 3DS sound through NDSP (the DSP), without SDL_mixer/OpenAL.

    - Sound effects (16 bit WAV) are loaded once into linear memory, which
      the DSP reads directly, and played on channels 0-21.
    - Music (Pingus only has IT/S3M modules) is rendered by libxmp-lite in
      a separate thread, on the second CPU core when the system allows it,
      and streamed on channel 23. Loading screens block the main thread for
      seconds, the music keeps playing through them.

    Needs the DSP firmware at sdmc:/3ds/dspfirm.cdc (dumped with DSP1);
    without it the constructor throws and Pingus runs without sound. */
class PingusSoundN3DS : public PingusSoundImpl
{
public:
  PingusSoundN3DS();
  ~PingusSoundN3DS() override;

  void update(float delta) override;

  void real_play_music(std::string const& filename, float volume, bool loop) override;
  void real_stop_music() override;

  void real_play_sound(std::string const& name, float volume, float panning) override;

  void set_sound_volume(float volume) override;
  void set_music_volume(float volume) override;
  void set_master_volume(float volume) override;

  float get_sound_volume() const override;
  float get_music_volume() const override;
  float get_master_volume() const override;

private:
  struct Impl;
  std::unique_ptr<Impl> m_impl;

private:
  PingusSoundN3DS(PingusSoundN3DS const&) = delete;
  PingusSoundN3DS& operator=(PingusSoundN3DS const&) = delete;
};

} // namespace pingus::sound

#endif

/* EOF */
