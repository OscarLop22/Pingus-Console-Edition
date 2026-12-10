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

#ifndef HEADER_PINGUS_ENGINE_SOUND_SOUND_SDLMIXER_HPP
#define HEADER_PINGUS_ENGINE_SOUND_SOUND_SDLMIXER_HPP

#include <map>
#include <string>

#include <SDL_mixer.h>

#include "engine/sound/sound_impl.hpp"

namespace pingus::sound {

/** Sound through SDL2_mixer, for platforms without OpenAL (Wii U, PS Vita):
    effects are WAV chunks loaded once and cached, music is streamed
    (tracker modules through libmodplug). */
class PingusSoundSDLMixer : public PingusSoundImpl
{
public:
  PingusSoundSDLMixer();
  ~PingusSoundSDLMixer() override;

  void update(float delta) override;

  void real_play_music(std::string const& filename, float volume, bool loop) override;
  void real_stop_music() override;
  void real_play_sound(std::string const& name, float volume, float panning) override;

  void set_sound_volume(float volume) override;
  void set_music_volume(float volume) override;
  void set_master_volume(float volume) override;

  float get_sound_volume() const override { return m_sound_volume; }
  float get_music_volume() const override { return m_music_volume; }
  float get_master_volume() const override { return m_master_volume; }

private:
  Mix_Chunk* load_chunk(std::string const& name);
  void apply_music_volume();

private:
  std::map<std::string, Mix_Chunk*> m_chunks;
  Mix_Music* m_music;
  float m_music_track_volume;
  float m_music_volume;
  float m_sound_volume;
  float m_master_volume;

private:
  PingusSoundSDLMixer(PingusSoundSDLMixer const&) = delete;
  PingusSoundSDLMixer& operator=(PingusSoundSDLMixer const&) = delete;
};

} // namespace pingus::sound

#endif

/* EOF */
