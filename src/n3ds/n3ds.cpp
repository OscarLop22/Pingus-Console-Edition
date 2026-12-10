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

#include "n3ds/n3ds.hpp"

#include <algorithm>
#include <atomic>
#include <exception>
#include <fstream>
#include <malloc.h>
#include <stdarg.h>
#include <stdio.h>
#include <string>
#include <string_view>
#include <sys/iosupport.h>
#include <sys/stat.h>
#include <time.h>

#include <3ds.h>
#include <SDL.h>

// Size of the newlib heap, set up by libctru at startup.
extern "C" u32 __ctru_heap_size;

// libctru gives the main thread only 32 KiB of stack by default, far too
// little for Pingus (recursive sexp/prio parsing, SDL's software blitters,
// ...); an overflow silently corrupts memory or hangs the console.
//
// By default libctru splits the free memory in two, capping the regular
// heap; give linear memory (GPU/DSP buffers, textures later on) a fixed
// size and the rest to the heap (libctru does that when only the linear
// size is set). Same split as the SuperTux 3DS port.
extern "C" {
u32 __stacksize__ = 1024 * 1024;
u32 __ctru_linear_heap_size = 20 * 1024 * 1024;

// libctru only starts ir:rst (ZL/ZR and the C-stick) on the New 3DS. On
// the Old 3DS the same service talks to the Circle Pad Pro; starting it
// there too makes the CPP work (and is harmless without one). hidInit()
// asks this weak hook, and hidScanInput() then merges the extra buttons.
bool hidShouldUseIrrst(void)
{
  return true;
}
}

namespace pingus::n3ds {

namespace {

constexpr char const* kUserDir   = "sdmc:/3ds/pingus";
constexpr char const* kLogFile   = "sdmc:/3ds/pingus/pingus.log";
constexpr char const* kArgsFile  = "sdmc:/3ds/pingus/args.txt";
constexpr char const* kUserControllerFile = "sdmc:/3ds/pingus/controller.scm";
constexpr char const* kOldLogFile = "sdmc:/3ds/pingus/pingus.old.log";

PrintConsole g_console;

/** The renderer took over the bottom screen; the console stays quiet
    until restore_console(). */
bool g_console_released = false;

/** The last console lines, shown again if the game ends with an error. */
constexpr size_t kConsoleHistory = 26;
std::string g_console_history[kConsoleHistory];
size_t g_console_history_pos = 0;
bool g_had_error = false;
unsigned int g_frames = 0;
size_t g_heap_peak = 0;
u64 g_fps_start_ms = 0;
unsigned int g_fps_start_frame = 0;
u64 g_last_frame_ms = 0;
u64 g_slowest_frame_ms = 0;

/** A frame longer than this is a loading stall, not a slow frame. */
constexpr u64 kStallMs = 500;

constexpr int kLoadKinds = static_cast<int>(Load::COUNT);
constexpr char const* kLoadNames[kLoadKinds] = { "png", "encode", "n3t", "sound" };
u64 g_load_ticks[kLoadKinds] = {};
unsigned int g_load_count[kLoadKinds] = {};

std::atomic<unsigned long long> g_audio_decode_ticks{0};
std::atomic<unsigned long long> g_audio_frames{0};
std::atomic<int> g_audio_rate{0};
int g_audio_core = -1;

double ticks_to_ms(u64 ticks)
{
  return static_cast<double>(ticks) / (static_cast<double>(SYSCLOCK_ARM11) / 1000.0);
}

// ---------------------------------------------------------------------------
// Log file
//
// stdout and stderr (where logmich writes) are redirected through a custom
// devoptab: every complete line goes to the log file with a timestamp, and
// to the on-screen console unless it is an INFO/DEBUG/TRACE message (those
// would flood the 40x30 console and slow the game down).

FILE* g_log = nullptr;
LightLock g_log_lock;
u64 g_start_ms = 0;
ssize_t (*g_console_write)(struct _reent*, void*, char const*, size_t) = nullptr;

// Until the first frame everything is flushed line by line, so a crash
// while loading still leaves a complete log; afterwards flushing is
// periodic (and immediate for warnings and errors).
bool g_flush_every_line = true;

struct LineBuffer
{
  std::string line;
};
LineBuffer g_stdout_buf;
LineBuffer g_stderr_buf;

devoptab_t g_stdout_tab;
devoptab_t g_stderr_tab;

void console_write(std::string_view text)
{
  if (g_console_write && !g_console_released)
    g_console_write(nullptr, nullptr, text.data(), text.size());
}

bool is_verbose_line(std::string_view line)
{
  return line.starts_with("[INFO ]") ||
         line.starts_with("[DEBUG]") ||
         line.starts_with("[TRACE]");
}

bool is_important_line(std::string_view line)
{
  return line.starts_with("[WARN ]") ||
         line.starts_with("[ERROR]") ||
         line.starts_with("[FATAL]");
}

void log_file_line(std::string_view line)
{
  if (!g_log)
    return;

  u64 const ms = osGetTime() - g_start_ms;
  fprintf(g_log, "[%5llu.%03llu] %.*s\n",
          ms / 1000, ms % 1000,
          static_cast<int>(line.size()), line.data());

  if (g_flush_every_line || is_important_line(line))
    fflush(g_log);
}

void emit_line(std::string_view line)
{
  log_file_line(line);

  if (!is_verbose_line(line))
  {
    console_write(line);
    console_write("\n");

    g_console_history[g_console_history_pos] = std::string(line.substr(0, 120));
    g_console_history_pos = (g_console_history_pos + 1) % kConsoleHistory;
  }

  if (line.starts_with("[ERROR]") || line.starts_with("[FATAL]") ||
      line.starts_with("Pingus: "))  // "Pingus: Standard exception caught!" etc.
  {
    g_had_error = true;
  }
}

ssize_t tee_write(LineBuffer& buf, char const* ptr, size_t len)
{
  LightLock_Lock(&g_log_lock);
  for (size_t i = 0; i < len; ++i)
  {
    char const c = ptr[i];
    if (c == '\n')
    {
      emit_line(buf.line);
      buf.line.clear();
    }
    else if (c != '\r')
    {
      buf.line += c;
    }
  }
  LightLock_Unlock(&g_log_lock);
  return static_cast<ssize_t>(len);
}

ssize_t stdout_write(struct _reent*, void*, char const* ptr, size_t len)
{
  return tee_write(g_stdout_buf, ptr, len);
}

ssize_t stderr_write(struct _reent*, void*, char const* ptr, size_t len)
{
  return tee_write(g_stderr_buf, ptr, len);
}

void flush_partial(LineBuffer& buf)
{
  if (!buf.line.empty())
  {
    emit_line(buf.line);
    buf.line.clear();
  }
}

void log_flush()
{
  fflush(stdout);
  fflush(stderr);
  LightLock_Lock(&g_log_lock);
  flush_partial(g_stdout_buf);
  flush_partial(g_stderr_buf);
  if (g_log)
    fflush(g_log);
  LightLock_Unlock(&g_log_lock);
}

/** Writes only to the log file (not the console). */
void log_printf(char const* fmt, ...)
{
  char text[512];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(text, sizeof(text), fmt, ap);
  va_end(ap);

  LightLock_Lock(&g_log_lock);
  log_file_line(text);
  LightLock_Unlock(&g_log_lock);
}

void log_open()
{
  LightLock_Init(&g_log_lock);
  g_start_ms = osGetTime();

  mkdir("sdmc:/3ds", 0777);
  mkdir(kUserDir, 0777);

  // keep the log of the previous run
  remove(kOldLogFile);
  rename(kLogFile, kOldLogFile);

  g_log = fopen(kLogFile, "w");
  if (g_log)
  {
    setvbuf(g_log, nullptr, _IOFBF, 16 * 1024);
  }

  // Route stdout/stderr through the tee, keeping the console's own write
  // function for the on-screen part.
  g_console_write = devoptab_list[STD_OUT]->write_r;

  g_stdout_tab = *devoptab_list[STD_OUT];
  g_stdout_tab.name = "stdout";
  g_stdout_tab.write_r = stdout_write;
  devoptab_list[STD_OUT] = &g_stdout_tab;

  g_stderr_tab = *devoptab_list[STD_OUT];
  g_stderr_tab.name = "stderr";
  g_stderr_tab.write_r = stderr_write;
  devoptab_list[STD_ERR] = &g_stderr_tab;

  setvbuf(stdout, nullptr, _IONBF, 0);
  setvbuf(stderr, nullptr, _IONBF, 0);

  if (!g_log)
  {
    printf("WARNING: can't open %s\n", kLogFile);
  }
}

void log_close()
{
  log_flush();
  if (g_log)
  {
    fclose(g_log);
    g_log = nullptr;
  }
}

void log_memory(char const* when)
{
  struct mallinfo const info = mallinfo();
  g_heap_peak = std::max(g_heap_peak, static_cast<size_t>(info.uordblks));
  TextureStats const tex = texture_stats();
  log_printf("[MEM  ] %s: heap used %.2f MB, peak %.2f MB, heap size %.2f MB, "
             "linear free %.2f MB, vram free %.2f MB, textures %u (%.2f MB, %.2f MB in vram)",
             when,
             static_cast<double>(info.uordblks) / (1024.0 * 1024.0),
             static_cast<double>(g_heap_peak) / (1024.0 * 1024.0),
             static_cast<double>(__ctru_heap_size) / (1024.0 * 1024.0),
             static_cast<double>(linearSpaceFree()) / (1024.0 * 1024.0),
             static_cast<double>(vramSpaceFree()) / (1024.0 * 1024.0),
             static_cast<unsigned>(tex.count),
             static_cast<double>(tex.memory) / (1024.0 * 1024.0),
             static_cast<double>(tex.vram) / (1024.0 * 1024.0));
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
  fprintf(stderr, "[FATAL] std::terminate called, uncaught exception: %s\n", what);
  log_memory("terminate");
  log_close();
  abort();
}

/** Present the debug console. Only the bottom screen is touched: the top
    screen belongs to SDL, which presents it itself. */
void present()
{
  if (g_console_released)
    return;

  u16 width = 0;
  u16 height = 0;
  u8* fb = gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, &width, &height);
  GSPGPU_FlushDataCache(fb, static_cast<u32>(width) * height * 2); // console is RGB565
  gfxScreenSwapBuffers(GFX_BOTTOM, false);
}

} // namespace

Platform::Platform(int argc, char** argv) :
  m_args(),
  m_argv()
{
  // SDL's 3DS video driver calls gfxInit() itself, so it has to come up
  // before the console. SDLSystem's later SDL_Init() is reference counted
  // and will not re-initialize the screens.
  bool const sdl_ok = SDL_InitSubSystem(SDL_INIT_VIDEO) == 0;
  if (!sdl_ok)
  {
    // Without SDL video there is no gfx either: bring up a bare console so
    // the error can be read at all.
    gfxInitDefault();
  }

  consoleInit(GFX_BOTTOM, &g_console);
  log_open();
  std::set_terminate(terminate_handler);

  bool is_new = false;
  APT_CheckNew3DS(&is_new);

  printf("Pingus 3DS - " PROJECT_VERSION "\n");
  printf("%s 3DS, renderer: citro2d, sound: ndsp\n", is_new ? "New" : "Old");
  printf("Log: %s\n", kLogFile);
  printf("Quit from the main menu or HOME\n\n");

  time_t const now = time(nullptr);
  char date[64];
  strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", localtime(&now));
  log_printf("[3DS  ] date: %s", date);
  log_printf("[3DS  ] model: %s 3DS, firmware %lu.%lu-%lu, kernel %lu.%lu",
             is_new ? "New" : "Old",
             GET_VERSION_MAJOR(osGetFirmVersion()),
             GET_VERSION_MINOR(osGetFirmVersion()),
             GET_VERSION_REVISION(osGetFirmVersion()),
             GET_VERSION_MAJOR(osGetKernelVersion()),
             GET_VERSION_MINOR(osGetKernelVersion()));
  log_printf("[3DS  ] homebrew env: %s", envIsHomebrew() ? "3dsx" : "cia");
  if (!sdl_ok)
  {
    printf("[ERROR] SDL_InitSubSystem(VIDEO) failed: %s\n", SDL_GetError());
  }
  log_memory("startup");
  present();

  // Defaults: citro2d renderer at a logical 800x480 (exactly 2x the top
  // screen), data from RomFS (mounted by SDL2main), INFO log
  // level. Anything given on the command line (e.g. via 3dslink) comes after
  // them and so takes precedence (e.g. "--renderer sdl", "--renderer null"
  // or -D).
  m_args.emplace_back(argc > 0 ? argv[0] : "pingus");
  m_args.emplace_back("--renderer");
  m_args.emplace_back("n3ds");
  m_args.emplace_back("--geometry");
  m_args.emplace_back("800x480");
  m_args.emplace_back("--datadir");
  m_args.emplace_back("romfs:/data");
  m_args.emplace_back("--verbose");

  // Controls: sdmc:/3ds/pingus/controller.scm if the user made one, else
  // the one in the game data (data/controller/n3ds.scm).
  struct stat st;
  if (stat(kUserControllerFile, &st) == 0 && S_ISREG(st.st_mode))
  {
    log_printf("[3DS  ] using the controls from %s", kUserControllerFile);
    m_args.emplace_back("--controller");
    m_args.emplace_back(kUserControllerFile);
  }
  else
  {
    m_args.emplace_back("--controller");
    m_args.emplace_back("romfs:/data/controller/n3ds.scm");
  }
  // the Circle Pad moves the cursor, so it has to be visible
  m_args.emplace_back("--software-cursor");

  // extra arguments, one per word (e.g. "--renderer sdl" or "-D")
  if (std::ifstream in(kArgsFile); in)
  {
    log_printf("[3DS  ] reading extra arguments from %s", kArgsFile);
    std::string arg;
    while (in >> arg)
      m_args.emplace_back(arg);
  }

  for (int i = 1; i < argc; ++i)
  {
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
  log_printf("[3DS  ] args:%s", cmdline.c_str());
}

Platform::~Platform()
{
  log_memory("shutdown");
  log_printf("[3DS  ] frames rendered: %u", g_frames);
  log_printf("[3DS  ] log closed");
  log_close();
}

void
Platform::exited(int ret)
{
  log_flush();
  log_printf("[3DS  ] PingusMain::run() returned %d", ret);
  log_flush();
}

void
Platform::wait_for_exit()
{
  log_flush();

  // A normal exit (menu, HOME) just ends; after an error the console comes
  // back with the last messages, so they can be read on the console.
  if (!g_had_error || !aptMainLoop())
    return;

  if (g_console_released)
  {
    // consoleInit() puts the bottom screen back to RGB565, single buffered
    consoleInit(GFX_BOTTOM, &g_console);
    g_console_released = false;
    for (size_t i = 0; i < kConsoleHistory; ++i)
    {
      std::string const& line = g_console_history[(g_console_history_pos + i) % kConsoleHistory];
      if (!line.empty())
      {
        console_write(line);
        console_write("\n");
      }
    }
  }

  console_write("\nPingus exited with an error (see\n");
  console_write(kLogFile);
  console_write("), press START\n");
  while (aptMainLoop())
  {
    hidScanInput();
    if (hidKeysDown() & KEY_START)
      break;
    present();
    gspWaitForVBlank();
  }
}

/** Logs where the time of a loading stall went and resets the counters. */
void report_load(u64 stall_ms)
{
  char text[384];
  int len = snprintf(text, sizeof(text), "[LOAD ] %llu ms:", stall_ms);
  double accounted = 0.0;
  for (int i = 0; i < kLoadKinds; ++i)
  {
    double const ms = ticks_to_ms(g_load_ticks[i]);
    accounted += ms;
    if (g_load_count[i] > 0 && len < static_cast<int>(sizeof(text)))
    {
      len += snprintf(text + len, sizeof(text) - static_cast<size_t>(len),
                      " %s %u (%.0f ms),", kLoadNames[i], g_load_count[i], ms);
    }
    g_load_ticks[i] = 0;
    g_load_count[i] = 0;
  }
  if (len < static_cast<int>(sizeof(text)))
  {
    snprintf(text + len, sizeof(text) - static_cast<size_t>(len), " other %.0f ms",
             std::max(0.0, static_cast<double>(stall_ms) - accounted));
  }
  log_printf("%s", text);
}

void load_add(Load kind, unsigned long long ticks)
{
  int const i = static_cast<int>(kind);
  g_load_ticks[i] += ticks;
  g_load_count[i] += 1;
}

ScopedLoad::ScopedLoad(Load kind) :
  m_kind(kind),
  m_start(svcGetSystemTick())
{
}

ScopedLoad::~ScopedLoad()
{
  load_add(m_kind, svcGetSystemTick() - m_start);
}

void audio_decode_add(unsigned long long ticks, int frames, int rate)
{
  g_audio_decode_ticks += ticks;
  g_audio_frames += static_cast<unsigned long long>(frames);
  g_audio_rate = rate;
}

void audio_set_core(int core)
{
  g_audio_core = core;
}

void release_console()
{
  log_flush();
  g_console_released = true;
}

void frame()
{
  g_frames += 1;

  u64 const now_ms = osGetTime();
  u64 const frame_ms = (g_frames == 1) ? (now_ms - g_start_ms) : (now_ms - g_last_frame_ms);
  g_last_frame_ms = now_ms;

  if (g_frames > 1 && frame_ms > kStallMs)
  {
    report_load(frame_ms);
    log_memory("after load");
    // don't count the stall in the frame rate
    g_fps_start_ms = now_ms;
    g_fps_start_frame = g_frames;
  }
  else if (g_frames > 1)
  {
    g_slowest_frame_ms = std::max(g_slowest_frame_ms, frame_ms);
  }

  if (g_frames == 1)
  {
    g_fps_start_ms = now_ms;
    g_fps_start_frame = g_frames;
    log_printf("[3DS  ] first frame reached");
    report_load(frame_ms);
    log_memory("first frame");
    log_flush();
    g_flush_every_line = false;
  }

  if (g_frames % 30 == 0)
  {
    struct mallinfo const info = mallinfo();
    g_heap_peak = std::max(g_heap_peak, static_cast<size_t>(info.uordblks));

    // status line: console only, it would just clutter the log
    char status[64];
    snprintf(status, sizeof(status), "\rframe %6u  heap %5.1f/%5.1f MB ",
             g_frames,
             static_cast<double>(info.uordblks) / (1024.0 * 1024.0),
             static_cast<double>(__ctru_heap_size) / (1024.0 * 1024.0));
    console_write(status);
  }

  if (g_frames % 300 == 0)
  {
    u64 const now = osGetTime();
    double const secs = static_cast<double>(now - g_fps_start_ms) / 1000.0;
    if (secs > 0.0 && g_frames > g_fps_start_frame)
    {
      log_printf("[FPS  ] %.1f fps over the last %u frames, slowest frame %llu ms",
                 static_cast<double>(g_frames - g_fps_start_frame) / secs,
                 g_frames - g_fps_start_frame, g_slowest_frame_ms);
    }
    g_fps_start_ms = now;
    g_fps_start_frame = g_frames;
    g_slowest_frame_ms = 0;

    unsigned long long const audio_frames = g_audio_frames.exchange(0);
    unsigned long long const decode_ticks = g_audio_decode_ticks.exchange(0);
    int const rate = g_audio_rate.load();
    if (audio_frames > 0 && rate > 0)
    {
      double const audio_ms = static_cast<double>(audio_frames) * 1000.0 / rate;
      log_printf("[AUDIO] music decoding: %.1f%% of core %d (%.0f ms for %.0f ms of audio)",
                 100.0 * ticks_to_ms(decode_ticks) / audio_ms, g_audio_core,
                 ticks_to_ms(decode_ticks), audio_ms);
    }

    char when[32];
    snprintf(when, sizeof(when), "frame %u", g_frames);
    log_memory(when);
    log_flush();
  }

  present();
}

} // namespace pingus::n3ds

/* EOF */
