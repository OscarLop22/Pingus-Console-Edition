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

#include "vita/vita.hpp"

#include <algorithm>
#include <exception>
#include <malloc.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <fstream>
#include <string>
#include <sys/stat.h>

#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>

// Read by the VitaSDK startup code. Pingus recurses quite deeply
// (sexp/prio parsing, ...); the 3DS port needed 1 MiB of stack.
extern "C" {
unsigned int sceUserMainThreadStackSize = 2 * 1024 * 1024;
unsigned int _newlib_heap_size_user = 192 * 1024 * 1024;
}

namespace pingus::vita {

namespace {

constexpr char const* kLogFile    = "ux0:data/pingus/pingus.log";
constexpr char const* kOldLogFile = "ux0:data/pingus/pingus.old.log";

/** Optional extra command line arguments, whitespace separated (there is
    no way to pass any to a LiveArea app), e.g. "--renderer null". */
constexpr char const* kArgsFile = "ux0:data/pingus/args.txt";

uint64_t g_start_us = 0;
uint64_t g_last_frame_us = 0;
uint64_t g_fps_start_us = 0;
unsigned int g_frames = 0;
unsigned int g_fps_start_frame = 0;
uint64_t g_slowest_frame_ms = 0;
size_t g_heap_peak = 0;
bool g_log_ok = false;

/** A frame longer than this is a loading stall, not a slow frame. */
constexpr uint64_t kStallMs = 500;

// time and count per Load kind since the last frame
uint64_t g_load_us[static_cast<int>(Load::COUNT)] = {};
unsigned int g_load_count[static_cast<int>(Load::COUNT)] = {};

uint64_t now_us()
{
  return static_cast<uint64_t>(sceKernelGetProcessTimeWide());
}

uint64_t ms_since(uint64_t start_us)
{
  return (now_us() - start_us) / 1000;
}

// ---------------------------------------------------------------------------
// Log
//
// stdout and stderr (where logmich writes) are reopened onto the log file
// on the memory card, both in append mode so their lines interleave in
// order. Platform lines additionally go to sceClibPrintf, which Vita3K and
// kernel log plugins (e.g. PrincessLog) show.

/** Writes a line to the log file and to sceClibPrintf. */
void log_printf(char const* fmt, ...)
{
  char text[512];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(text, sizeof(text), fmt, ap);
  va_end(ap);

  uint64_t const ms = g_start_us ? ms_since(g_start_us) : 0;
  sceClibPrintf("[%5llu.%03llu] %s\n",
                static_cast<unsigned long long>(ms / 1000),
                static_cast<unsigned long long>(ms % 1000), text);
  fprintf(stderr, "[%5llu.%03llu] %s\n",
          static_cast<unsigned long long>(ms / 1000),
          static_cast<unsigned long long>(ms % 1000), text);
}

void log_flush()
{
  fflush(stdout);
  fflush(stderr);
}

void log_open()
{
  g_start_us = now_us();

  sceIoMkdir("ux0:data", 0777);
  sceIoMkdir("ux0:data/pingus", 0777);

  // keep the log of the previous run
  remove(kOldLogFile);
  rename(kLogFile, kOldLogFile);
  remove(kLogFile);

  bool const out_ok = freopen(kLogFile, "a", stdout) != nullptr;
  bool const err_ok = freopen(kLogFile, "a", stderr) != nullptr;
  g_log_ok = out_ok && err_ok;
  if (out_ok) setvbuf(stdout, nullptr, _IOLBF, 4096);
  if (err_ok) setvbuf(stderr, nullptr, _IOLBF, 4096);

  log_printf("[VITA ] log: %s", g_log_ok ? kLogFile : "NO (can't open log file)");
}

void log_memory(char const* when)
{
  struct mallinfo const info = mallinfo();
  g_heap_peak = std::max(g_heap_peak, static_cast<size_t>(info.uordblks));

  log_printf("[MEM  ] %s: malloc used %.2f MB, peak %.2f MB, heap %.0f MB",
             when,
             static_cast<double>(info.uordblks) / (1024.0 * 1024.0),
             static_cast<double>(g_heap_peak) / (1024.0 * 1024.0),
             static_cast<double>(_newlib_heap_size_user) / (1024.0 * 1024.0));
}

[[noreturn]] void terminate_handler()
{
  char const* what = "unknown";
  if (std::exception_ptr eptr = std::current_exception())
  {
    try {
      std::rethrow_exception(eptr);
    } catch (std::exception const& err) {
      what = err.what();
    } catch (...) {
    }
  }
  log_printf("[FATAL] std::terminate called, uncaught exception: %s", what);
  log_memory("terminate");
  log_flush();
  abort();
}

/** The clocks are left at the system defaults (333 MHz CPU) to save
    battery; logged so the log shows what the game ran at. */
void log_clocks()
{
  log_printf("[VITA ] clocks: CPU %d MHz, bus %d MHz, GPU %d MHz, GPU xbar %d MHz",
             scePowerGetArmClockFrequency(), scePowerGetBusClockFrequency(),
             scePowerGetGpuClockFrequency(), scePowerGetGpuXbarClockFrequency());
}

void report_load(uint64_t frame_ms)
{
  uint64_t const png_ms = g_load_us[static_cast<int>(Load::PNG)] / 1000;
  uint64_t const tex_ms = g_load_us[static_cast<int>(Load::TEXTURE)] / 1000;
  uint64_t const known = png_ms + tex_ms;
  log_printf("[LOAD ] %llu ms: PNG decoding %llu ms (%u files), textures %llu ms (%u), other %llu ms",
             static_cast<unsigned long long>(frame_ms),
             static_cast<unsigned long long>(png_ms), g_load_count[static_cast<int>(Load::PNG)],
             static_cast<unsigned long long>(tex_ms), g_load_count[static_cast<int>(Load::TEXTURE)],
             static_cast<unsigned long long>(frame_ms > known ? frame_ms - known : 0));
}

void reset_load()
{
  for (int i = 0; i < static_cast<int>(Load::COUNT); ++i)
  {
    g_load_us[i] = 0;
    g_load_count[i] = 0;
  }
}

} // namespace

ScopedLoad::ScopedLoad(Load kind) :
  m_kind(kind),
  m_start(now_us())
{
}

ScopedLoad::~ScopedLoad()
{
  g_load_us[static_cast<int>(m_kind)] += now_us() - m_start;
  g_load_count[static_cast<int>(m_kind)] += 1;
}

Platform::Platform(int argc, char** argv) :
  m_args(),
  m_argv()
{
  log_open();
  std::set_terminate(terminate_handler);

  log_printf("[VITA ] Pingus PS Vita - " PROJECT_VERSION);
  log_printf("[VITA ] main thread stack %u KiB", sceUserMainThreadStackSize / 1024);
  log_memory("startup");
  log_clocks();
  log_flush();

  struct stat st;
  if (stat(kDataDir, &st) != 0 || !S_ISDIR(st.st_mode))
  {
    log_printf("[ERROR] %s not found, the VPK is missing its data", kDataDir);
  }

  // Controls: ux0:data/pingus/controller.scm if the user made one, else
  // the one in the game data.
  std::string controller = std::string(kUserDir) + "controller.scm";
  if (stat(controller.c_str(), &st) == 0 && S_ISREG(st.st_mode))
  {
    log_printf("[VITA ] using the controls from %s", controller.c_str());
  }
  else
  {
    controller = std::string(kDataDir) + "/controller/vita.scm";
  }

  // Defaults: SDL renderer (GXM, see SDLFramebuffer::set_video_mode()),
  // SDL_mixer sound, the vita: input driver. Anything from the args file or
  // the command line comes after them and so takes precedence.
  m_args.emplace_back(argc > 0 && argv[0] ? argv[0] : "pingus");
  m_args.emplace_back("--renderer");
  m_args.emplace_back("sdl");
  m_args.emplace_back("--datadir");
  m_args.emplace_back(kDataDir);
  m_args.emplace_back("--userdir");
  m_args.emplace_back(kUserDir);
  m_args.emplace_back("--controller");
  m_args.emplace_back(controller);
  m_args.emplace_back("--verbose");
  // the stick moves the cursor, so it has to be visible
  m_args.emplace_back("--software-cursor");
  if (std::ifstream in(kArgsFile); in)
  {
    log_printf("[VITA ] reading extra arguments from %s", kArgsFile);
    std::string arg;
    while (in >> arg)
      m_args.emplace_back(arg);
  }
  for (int i = 1; i < argc; ++i)
  {
    if (argv[i])
      m_args.emplace_back(argv[i]);
  }

  std::string cmdline;
  for (auto& arg : m_args)
  {
    m_argv.push_back(arg.data());
    cmdline += ' ';
    cmdline += arg;
  }
  m_argv.push_back(nullptr);
  log_printf("[VITA ] args:%s", cmdline.c_str());
  log_flush();
}

Platform::~Platform()
{
  log_memory("shutdown");
  log_printf("[VITA ] frames: %u", g_frames);
  log_printf("[VITA ] log closed");
  log_flush();
}

void
Platform::exited(int ret)
{
  log_flush();
  log_printf("[VITA ] PingusMain::run() returned %d", ret);
  log_flush();
}

void frame()
{
  g_frames += 1;

  uint64_t const now = now_us();
  uint64_t const frame_ms = (now - (g_frames == 1 ? g_start_us : g_last_frame_us)) / 1000;
  g_last_frame_us = now;

  if (g_frames == 1)
  {
    log_printf("[VITA ] first frame reached after %llu ms",
               static_cast<unsigned long long>(frame_ms));
    report_load(frame_ms);
    reset_load();
    log_memory("first frame");
    log_flush();
    g_fps_start_us = now;
    g_fps_start_frame = g_frames;
    return;
  }

  if (frame_ms > kStallMs)
  {
    report_load(frame_ms);
    reset_load();
    log_memory("after load");
    // don't count the stall in the frame rate
    g_fps_start_us = now;
    g_fps_start_frame = g_frames;
    return;
  }

  reset_load();
  g_slowest_frame_ms = std::max(g_slowest_frame_ms, frame_ms);

  if (g_frames % 600 == 0)
  {
    double const secs = static_cast<double>(now - g_fps_start_us) / 1000000.0;
    if (secs > 0.0 && g_frames > g_fps_start_frame)
    {
      log_printf("[FPS  ] %.1f fps over the last %u frames, slowest frame %llu ms",
                 static_cast<double>(g_frames - g_fps_start_frame) / secs,
                 g_frames - g_fps_start_frame,
                 static_cast<unsigned long long>(g_slowest_frame_ms));
    }
    g_fps_start_us = now;
    g_fps_start_frame = g_frames;
    g_slowest_frame_ms = 0;
    log_memory("periodic");
  }
}

} // namespace pingus::vita

/* EOF */
