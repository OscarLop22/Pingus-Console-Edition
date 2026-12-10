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

#include "engine/sound/sound_sdlmixer.hpp"

#include <algorithm>
#include <stdexcept>

#include <SDL.h>
#include <SDL_mixer.h>
#include <logmich/log.hpp>

#include "pingus/globals.hpp"
#include "pingus/path_manager.hpp"

namespace pingus::sound {

namespace {

constexpr int kFrequency = 48000; // the Wii U and the PS Vita mix at 48 kHz
constexpr int kChunkSize = 1024;
constexpr int kChannels = 16;

int to_mix_volume(float volume)
{
  return std::clamp(static_cast<int>(volume * MIX_MAX_VOLUME), 0, MIX_MAX_VOLUME);
}

} // namespace

PingusSoundSDLMixer::PingusSoundSDLMixer() :
  m_chunks(),
  m_music(nullptr),
  m_music_track_volume(1.0f),
  m_music_volume(1.0f),
  m_sound_volume(1.0f),
  m_master_volume(1.0f)
{
  if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0)
  {
    throw std::runtime_error(std::string("SDL_InitSubSystem(AUDIO) failed: ") + SDL_GetError());
  }

  int const flags = Mix_Init(MIX_INIT_MOD | MIX_INIT_OGG);
  if (!(flags & MIX_INIT_MOD))
  {
    log_warn("SDL_mixer: no tracker module support, there will be no music: {}", Mix_GetError());
  }

  if (Mix_OpenAudio(kFrequency, AUDIO_S16SYS, 2, kChunkSize) != 0)
  {
    std::string const err = Mix_GetError();
    Mix_Quit();
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    throw std::runtime_error("Mix_OpenAudio failed: " + err);
  }
  Mix_AllocateChannels(kChannels);

  int freq = 0;
  Uint16 format = 0;
  int channels = 0;
  Mix_QuerySpec(&freq, &format, &channels);
  log_info("SDL_mixer: {} Hz, {} channels, audio driver {}",
           freq, channels, SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "?");
}

PingusSoundSDLMixer::~PingusSoundSDLMixer()
{
  real_stop_music();
  Mix_HaltChannel(-1);
  for (auto& it : m_chunks)
  {
    if (it.second)
      Mix_FreeChunk(it.second);
  }
  m_chunks.clear();
  Mix_CloseAudio();
  Mix_Quit();
  SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

void
PingusSoundSDLMixer::update(float /*delta*/)
{
}

Mix_Chunk*
PingusSoundSDLMixer::load_chunk(std::string const& name)
{
  auto it = m_chunks.find(name);
  if (it != m_chunks.end())
    return it->second;

  std::string const filename = g_path_manager.complete("sounds/" + name + ".wav");
  Mix_Chunk* chunk = Mix_LoadWAV(filename.c_str());
  if (!chunk)
  {
    log_error("can't load sound '{}': {}", filename, Mix_GetError());
  }
  // failures are cached too, so a missing file is only reported once
  m_chunks[name] = chunk;
  return chunk;
}

void
PingusSoundSDLMixer::real_play_sound(std::string const& name, float volume, float panning)
{
  if (!globals::sound_enabled || m_master_volume <= 0.0f || m_sound_volume <= 0.0f)
    return;

  Mix_Chunk* chunk = load_chunk(name);
  if (!chunk)
    return;

  int const channel = Mix_PlayChannel(-1, chunk, 0);
  if (channel < 0)
    return; // all channels busy

  Mix_Volume(channel, to_mix_volume(volume * m_sound_volume * m_master_volume));

  // panning: -1.0 = left, 0.0 = center, 1.0 = right
  float const pan = std::clamp(panning, -1.0f, 1.0f);
  Uint8 const left  = static_cast<Uint8>(255.0f * std::min(1.0f, 1.0f - pan));
  Uint8 const right = static_cast<Uint8>(255.0f * std::min(1.0f, 1.0f + pan));
  Mix_SetPanning(channel, left, right);
}

void
PingusSoundSDLMixer::real_play_music(std::string const& filename, float volume, bool loop)
{
  if (!globals::music_enabled || m_master_volume <= 0.0f || m_music_volume <= 0.0f)
    return;

  real_stop_music();

  log_info("SDL_mixer: playing music: {}", filename);
  m_music = Mix_LoadMUS(filename.c_str());
  if (!m_music)
  {
    log_error("can't load music '{}': {}", filename, Mix_GetError());
    return;
  }

  m_music_track_volume = volume;
  apply_music_volume();
  if (Mix_PlayMusic(m_music, loop ? -1 : 1) != 0)
  {
    log_error("can't play music '{}': {}", filename, Mix_GetError());
  }
}

void
PingusSoundSDLMixer::real_stop_music()
{
  if (m_music)
  {
    Mix_HaltMusic();
    Mix_FreeMusic(m_music);
    m_music = nullptr;
  }
}

void
PingusSoundSDLMixer::apply_music_volume()
{
  Mix_VolumeMusic(to_mix_volume(m_music_track_volume * m_music_volume * m_master_volume));
}

void
PingusSoundSDLMixer::set_sound_volume(float volume)
{
  m_sound_volume = volume;
}

void
PingusSoundSDLMixer::set_music_volume(float volume)
{
  m_music_volume = volume;
  apply_music_volume();
}

void
PingusSoundSDLMixer::set_master_volume(float volume)
{
  m_master_volume = volume;
  apply_music_volume();
}

} // namespace pingus::sound

/* EOF */
