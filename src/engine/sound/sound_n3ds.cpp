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

#include "engine/sound/sound_n3ds.hpp"

#include <3ds.h>
#include <SDL.h>
#include <xmp.h>

#include <algorithm>
#include <cstdio>
#include <dirent.h>
#include <cstring>
#include <stdexcept>
#include <unordered_map>
#include <vector>

#include <logmich/log.hpp>

#include "n3ds/n3ds.hpp"
#include "pingus/globals.hpp"
#include "pingus/path_manager.hpp"

namespace pingus::sound {

namespace {

constexpr int NUM_SFX_CHANNELS = 22;  // channels 0-21
constexpr int MUSIC_CHANNEL = 23;

/** The DSP's native output rate: music rendered at it needs no resampling. */
constexpr int MUSIC_RATE = 32728;
constexpr int MUSIC_BUFFERS = 4;
constexpr int MUSIC_FRAMES = 4096;    // per buffer, ~125 ms; 0.5 s queued in total
constexpr size_t MUSIC_BUFFER_BYTES = MUSIC_FRAMES * 2 * sizeof(int16_t); // stereo

constexpr size_t MUSIC_THREAD_STACK = 32 * 1024;

struct Sample
{
  void* data = nullptr;   // linear memory
  u32 frames = 0;
  u16 format = NDSP_FORMAT_MONO_PCM16;
  float rate = 44100.0f;
};

void set_mix(int channel, float left, float right)
{
  float mix[12] = {};
  mix[0] = left;
  mix[1] = right;
  ndspChnSetMix(channel, mix);
}

bool read_file(std::string const& filename, std::vector<uint8_t>& data)
{
  FILE* fp = std::fopen(filename.c_str(), "rb");
  if (!fp)
    return false;

  std::fseek(fp, 0, SEEK_END);
  long const size = std::ftell(fp);
  std::fseek(fp, 0, SEEK_SET);
  if (size <= 0)
  {
    std::fclose(fp);
    return false;
  }

  data.resize(static_cast<size_t>(size));
  bool const ok = std::fread(data.data(), 1, data.size(), fp) == data.size();
  std::fclose(fp);
  return ok;
}

} // namespace

struct PingusSoundN3DS::Impl
{
  float sound_volume = 1.0f;
  float music_volume = 1.0f;
  float master_volume = 1.0f;

  // sound effects
  std::unordered_map<std::string, Sample> samples;
  ndspWaveBuf sfx_wavebufs[NUM_SFX_CHANNELS] = {};
  int next_sfx_channel = 0;

  // music, shared with the music thread (guarded by music_lock)
  LightLock music_lock;
  LightEvent music_event;
  xmp_context xmp = nullptr;
  bool music_loaded = false;
  bool music_playing = false;
  bool music_loop = true;
  float music_track_volume = 1.0f;
  int16_t* music_data = nullptr;  // MUSIC_BUFFERS buffers, linear memory
  ndspWaveBuf music_wavebufs[MUSIC_BUFFERS] = {};

  Thread music_thread = nullptr;
  volatile bool quit = false;

  static void dsp_callback(void* data)
  {
    LightEvent_Signal(&static_cast<Impl*>(data)->music_event);
  }

  static void music_thread_main(void* data)
  {
    static_cast<Impl*>(data)->music_loop_run();
  }

  void music_loop_run()
  {
    while (!quit)
    {
      LightEvent_Wait(&music_event);
      if (quit)
        break;

      LightLock_Lock(&music_lock);
      if (music_playing)
      {
        for (ndspWaveBuf& wb : music_wavebufs)
        {
          if (wb.status != NDSP_WBUF_DONE)
            continue;

          u64 const start = svcGetSystemTick();
          auto* out = const_cast<int16_t*>(static_cast<int16_t const*>(wb.data_vaddr));
          int const ret = xmp_play_buffer(xmp, out, static_cast<int>(MUSIC_BUFFER_BYTES), music_loop ? 0 : 1);
          if (ret != 0)
          {
            // end of a non-looping song (or an error): pad with silence and
            // stop feeding; the buffers already queued still play
            std::memset(out, 0, MUSIC_BUFFER_BYTES);
            music_playing = false;
          }
          DSP_FlushDataCache(out, MUSIC_BUFFER_BYTES);
          ndspChnWaveBufAdd(MUSIC_CHANNEL, &wb);
          n3ds::audio_decode_add(svcGetSystemTick() - start, MUSIC_FRAMES, MUSIC_RATE);

          if (!music_playing)
            break;
        }
      }
      LightLock_Unlock(&music_lock);
    }
  }

  /** Stops the music channel and unloads the module. music_lock must be held. */
  void unload_music_locked()
  {
    ndspChnWaveBufClear(MUSIC_CHANNEL);
    music_playing = false;
    if (music_loaded)
    {
      xmp_end_player(xmp);
      xmp_release_module(xmp);
      music_loaded = false;
    }
    for (ndspWaveBuf& wb : music_wavebufs)
    {
      wb.status = NDSP_WBUF_DONE;
    }
  }

  void apply_music_volume()
  {
    float const v = music_volume * music_track_volume;
    set_mix(MUSIC_CHANNEL, v, v);
  }

  Sample const* get_sample(std::string const& filename)
  {
    auto it = samples.find(filename);
    if (it != samples.end())
      return it->second.data ? &it->second : nullptr;

    n3ds::ScopedLoad const timer(n3ds::Load::SOUND);

    // Cache failures too (data == nullptr), so a missing file is only
    // reported once.
    Sample& sample = samples[filename];

    SDL_AudioSpec spec;
    Uint8* buf = nullptr;
    Uint32 len = 0;
    if (!SDL_LoadWAV(filename.c_str(), &spec, &buf, &len))
    {
      log_error("couldn't load {}: {}", filename, SDL_GetError());
      return nullptr;
    }

    int const channels = std::clamp<int>(spec.channels, 1, 2);
    Uint8* pcm = buf;
    size_t pcm_len = len;
    std::vector<Uint8> converted;
    if (spec.format != AUDIO_S16SYS || spec.channels != channels)
    {
      SDL_AudioCVT cvt;
      if (SDL_BuildAudioCVT(&cvt, spec.format, spec.channels, spec.freq,
                            AUDIO_S16SYS, static_cast<Uint8>(channels), spec.freq) < 0)
      {
        log_error("couldn't convert {}: {}", filename, SDL_GetError());
        SDL_FreeWAV(buf);
        return nullptr;
      }
      converted.resize(static_cast<size_t>(len) * static_cast<size_t>(cvt.len_mult));
      std::memcpy(converted.data(), buf, len);
      cvt.buf = converted.data();
      cvt.len = static_cast<int>(len);
      SDL_ConvertAudio(&cvt);
      pcm = converted.data();
      pcm_len = static_cast<size_t>(cvt.len_cvt);
    }

    void* data = linearAlloc(pcm_len);
    if (!data)
    {
      log_error("out of linear memory loading {}", filename);
      SDL_FreeWAV(buf);
      return nullptr;
    }
    std::memcpy(data, pcm, pcm_len);
    DSP_FlushDataCache(data, static_cast<u32>(pcm_len));
    SDL_FreeWAV(buf);

    sample.data = data;
    sample.frames = static_cast<u32>(pcm_len / (sizeof(int16_t) * static_cast<size_t>(channels)));
    sample.format = (channels == 2) ? NDSP_FORMAT_STEREO_PCM16 : NDSP_FORMAT_MONO_PCM16;
    sample.rate = static_cast<float>(spec.freq);
    return &sample;
  }

  int pick_sfx_channel()
  {
    for (int i = 0; i < NUM_SFX_CHANNELS; ++i)
    {
      int const ch = (next_sfx_channel + i) % NUM_SFX_CHANNELS;
      u8 const status = sfx_wavebufs[ch].status;
      if (status == NDSP_WBUF_FREE || status == NDSP_WBUF_DONE)
      {
        next_sfx_channel = (ch + 1) % NUM_SFX_CHANNELS;
        return ch;
      }
    }

    // all busy: cut off the oldest one (round robin)
    int const ch = next_sfx_channel;
    next_sfx_channel = (ch + 1) % NUM_SFX_CHANNELS;
    ndspChnWaveBufClear(ch);
    return ch;
  }
};

PingusSoundN3DS::PingusSoundN3DS() :
  m_impl(std::make_unique<Impl>())
{
  Impl& d = *m_impl;

  Result const res = ndspInit();
  if (R_FAILED(res))
  {
    char msg[160];
    std::snprintf(msg, sizeof(msg),
                  "ndspInit() failed (0x%08lX); sound needs the DSP firmware at "
                  "sdmc:/3ds/dspfirm.cdc (dump it with DSP1)",
                  static_cast<unsigned long>(res));
    throw std::runtime_error(msg);
  }

  ndspSetOutputMode(NDSP_OUTPUT_STEREO);
  ndspSetMasterVol(1.0f);

  d.xmp = xmp_create_context();
  d.music_data = static_cast<int16_t*>(linearAlloc(MUSIC_BUFFER_BYTES * MUSIC_BUFFERS));
  if (!d.xmp || !d.music_data)
  {
    if (d.xmp)
      xmp_free_context(d.xmp);
    linearFree(d.music_data);
    ndspExit();
    throw std::runtime_error("couldn't allocate the music player");
  }

  for (int i = 0; i < MUSIC_BUFFERS; ++i)
  {
    ndspWaveBuf& wb = d.music_wavebufs[i];
    std::memset(&wb, 0, sizeof(wb));
    wb.data_vaddr = d.music_data + static_cast<size_t>(i) * MUSIC_FRAMES * 2;
    wb.nsamples = MUSIC_FRAMES;
    wb.status = NDSP_WBUF_DONE;
  }

  LightLock_Init(&d.music_lock);
  LightEvent_Init(&d.music_event, RESET_ONESHOT);
  ndspSetCallback(&Impl::dsp_callback, &d);

  // Higher priority than the game, so the music thread gets to run as soon
  // as the DSP needs data; it sleeps the rest of the time. Prefer the
  // second core (shared with the system on the Old 3DS, which has to allow
  // it first) so decoding doesn't take time away from the game.
  s32 main_prio = 0x30;
  svcGetThreadPriority(&main_prio, CUR_THREAD_HANDLE);
  int const prio = std::clamp(static_cast<int>(main_prio) - 1, 0x18, 0x3F);

  int core = -1;
  if (R_SUCCEEDED(APT_SetAppCpuTimeLimit(30)))
  {
    d.music_thread = threadCreate(&Impl::music_thread_main, &d, MUSIC_THREAD_STACK, prio, 1, false);
    if (d.music_thread)
      core = 1;
  }
  if (!d.music_thread)
  {
    d.music_thread = threadCreate(&Impl::music_thread_main, &d, MUSIC_THREAD_STACK, prio, -2, false);
    if (d.music_thread)
      core = 0;
  }
  if (!d.music_thread)
  {
    log_error("couldn't start the music thread, music disabled");
  }

  // Load every sound effect now, right after the music buffers: they stay
  // in linear memory for good, and loaded later (the first time each one
  // plays, in the middle of a level) they would sit between the textures
  // and split the free memory into pieces too small for big textures.
  {
    std::string const dir = g_path_manager.complete("sounds");
    if (DIR* dp = opendir(dir.c_str()))
    {
      int count = 0;
      while (dirent* entry = readdir(dp))
      {
        std::string const name = entry->d_name;
        if (name.size() > 4 && name.compare(name.size() - 4, 4, ".wav") == 0)
        {
          // the same path real_play_sound() asks for
          if (d.get_sample(g_path_manager.complete("sounds/" + name)))
            count += 1;
        }
      }
      closedir(dp);
      log_info("PingusSoundN3DS: {} sound effects preloaded", count);
    }
  }

  n3ds::audio_set_core(core);
  log_info("PingusSoundN3DS: NDSP initialized, music thread on core {} (priority 0x{:x}), {} Hz",
           core, prio, MUSIC_RATE);
}

PingusSoundN3DS::~PingusSoundN3DS()
{
  Impl& d = *m_impl;

  if (d.music_thread)
  {
    d.quit = true;
    LightEvent_Signal(&d.music_event);
    threadJoin(d.music_thread, U64_MAX);
    threadFree(d.music_thread);
  }
  ndspSetCallback(nullptr, nullptr);

  LightLock_Lock(&d.music_lock);
  d.unload_music_locked();
  LightLock_Unlock(&d.music_lock);

  for (int ch = 0; ch < 24; ++ch)
  {
    ndspChnWaveBufClear(ch);
  }

  xmp_free_context(d.xmp);
  linearFree(d.music_data);
  for (auto& entry : d.samples)
  {
    linearFree(entry.second.data);
  }

  ndspExit();
}

void
PingusSoundN3DS::update(float /*delta*/)
{
  // the music thread does all the work
}

void
PingusSoundN3DS::real_play_music(std::string const& filename, float volume, bool loop)
{
  Impl& d = *m_impl;

  if (!globals::music_enabled || !d.music_thread)
    return;

  log_info("PingusSoundN3DS: playing music: {}", filename);

  std::vector<uint8_t> file;
  {
    n3ds::ScopedLoad const timer(n3ds::Load::SOUND);
    if (!read_file(filename, file))
    {
      log_error("couldn't read music {}", filename);
      return;
    }
  }

  LightLock_Lock(&d.music_lock);
  d.unload_music_locked();

  if (xmp_load_module_from_memory(d.xmp, file.data(), static_cast<long>(file.size())) != 0)
  {
    LightLock_Unlock(&d.music_lock);
    log_error("couldn't load music module {}", filename);
    return;
  }
  d.music_loaded = true;

  if (xmp_start_player(d.xmp, MUSIC_RATE, 0) != 0)
  {
    xmp_release_module(d.xmp);
    d.music_loaded = false;
    LightLock_Unlock(&d.music_lock);
    log_error("couldn't start playing {}", filename);
    return;
  }

  d.music_loop = loop;
  d.music_track_volume = volume;

  ndspChnReset(MUSIC_CHANNEL);
  ndspChnSetInterp(MUSIC_CHANNEL, NDSP_INTERP_NONE);
  ndspChnSetRate(MUSIC_CHANNEL, static_cast<float>(MUSIC_RATE));
  ndspChnSetFormat(MUSIC_CHANNEL, NDSP_FORMAT_STEREO_PCM16);
  d.apply_music_volume();

  d.music_playing = true;
  LightLock_Unlock(&d.music_lock);

  // fill the buffers right away instead of waiting for the next DSP frame
  LightEvent_Signal(&d.music_event);
}

void
PingusSoundN3DS::real_stop_music()
{
  Impl& d = *m_impl;
  LightLock_Lock(&d.music_lock);
  d.unload_music_locked();
  LightLock_Unlock(&d.music_lock);
}

void
PingusSoundN3DS::real_play_sound(std::string const& name, float volume, float panning)
{
  Impl& d = *m_impl;

  if (!globals::sound_enabled || d.sound_volume <= 0.0f || d.master_volume <= 0.0f)
    return;

  Sample const* sample = d.get_sample(g_path_manager.complete("sounds/" + name + ".wav"));
  if (!sample)
    return;

  int const ch = d.pick_sfx_channel();

  ndspChnReset(ch);
  ndspChnSetInterp(ch, NDSP_INTERP_LINEAR);
  ndspChnSetRate(ch, sample->rate);
  ndspChnSetFormat(ch, sample->format);

  float const gain = volume * d.sound_volume;
  float const pan = std::clamp(panning, -1.0f, 1.0f);
  set_mix(ch, gain * std::min(1.0f, 1.0f - pan), gain * std::min(1.0f, 1.0f + pan));

  ndspWaveBuf& wb = d.sfx_wavebufs[ch];
  std::memset(&wb, 0, sizeof(wb));
  wb.data_vaddr = sample->data;
  wb.nsamples = sample->frames;
  wb.looping = false;
  ndspChnWaveBufAdd(ch, &wb);
}

void
PingusSoundN3DS::set_sound_volume(float volume)
{
  m_impl->sound_volume = volume;
}

void
PingusSoundN3DS::set_music_volume(float volume)
{
  Impl& d = *m_impl;
  d.music_volume = volume;
  d.apply_music_volume();
}

void
PingusSoundN3DS::set_master_volume(float volume)
{
  m_impl->master_volume = volume;
  ndspSetMasterVol(std::clamp(volume, 0.0f, 1.0f));
}

float
PingusSoundN3DS::get_sound_volume() const
{
  return m_impl->sound_volume;
}

float
PingusSoundN3DS::get_music_volume() const
{
  return m_impl->music_volume;
}

float
PingusSoundN3DS::get_master_volume() const
{
  return m_impl->master_volume;
}

} // namespace pingus::sound

/* EOF */
