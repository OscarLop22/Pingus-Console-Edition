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

#include "wiiu/wiiu.hpp"

#include <algorithm>
#include <exception>
#include <malloc.h>
#include <mutex>
#include <stdarg.h>
#include <stdio.h>
#include <string>
#include <string_view>
#include <sys/iosupport.h>
#include <sys/stat.h>
#include <unistd.h>

#include <SDL.h>

#include <coreinit/core.h>
#include <coreinit/memdefaultheap.h>
#include <coreinit/memexpheap.h>
#include <coreinit/memheap.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <whb/log.h>
#include <whb/log_cafe.h>
#include <whb/log_module.h>
#include <whb/log_udp.h>

namespace pingus::wiiu {

namespace {

constexpr char const* kLogFile    = "fs:/vol/external01/wiiu/apps/pingus/pingus.log";
constexpr char const* kOldLogFile = "fs:/vol/external01/wiiu/apps/pingus/pingus.old.log";

// Data inside the .wuhb bundle (Aroma), or next to a plain .rpx on the SD.
constexpr char const* kContentDataDir = "fs:/vol/content/data";
constexpr char const* kSdDataDir      = "fs:/vol/external01/wiiu/apps/pingus/data";

unsigned int g_frames = 0;
OSTime g_start = 0;
OSTime g_last_frame = 0;
OSTime g_fps_start = 0;
unsigned int g_fps_start_frame = 0;
uint64_t g_slowest_frame_ms = 0;
size_t g_heap_peak = 0;

/** A frame longer than this is a loading stall, not a slow frame. */
constexpr uint64_t kStallMs = 500;

uint64_t ms_since(OSTime start)
{
  return static_cast<uint64_t>(OSTicksToMilliseconds(OSGetTime() - start));
}

// ---------------------------------------------------------------------------
// Log
//
// stdout and stderr (where logmich writes) are redirected through a custom
// devoptab: every complete line goes to the log file on the SD card with a
// timestamp, and to WHBLog (UDP for udplogserver, the Aroma logging module,
// and OSReport, which Cemu shows in its log window).

FILE* g_log = nullptr;
std::mutex g_log_mutex;
bool g_whblog = false;

// Until the first frame everything is flushed line by line, so a crash
// while loading still leaves a complete log; afterwards only warnings and
// errors are flushed immediately.
bool g_flush_every_line = true;

std::string g_stdout_line;
std::string g_stderr_line;

devoptab_t g_stdout_tab;
devoptab_t g_stderr_tab;

bool is_important_line(std::string_view line)
{
  return line.starts_with("[WARN ]") ||
         line.starts_with("[ERROR]") ||
         line.starts_with("[FATAL]");
}

/** Caller holds g_log_mutex. */
void emit_line(std::string_view line)
{
  uint64_t const ms = g_start ? ms_since(g_start) : 0;

  if (g_log)
  {
    fprintf(g_log, "[%5llu.%03llu] %.*s\n",
            static_cast<unsigned long long>(ms / 1000),
            static_cast<unsigned long long>(ms % 1000),
            static_cast<int>(line.size()), line.data());
    if (g_flush_every_line || is_important_line(line))
    {
      fflush(g_log);
      if (is_important_line(line))
        fsync(fileno(g_log));
    }
  }

  if (g_whblog)
  {
    std::string text(line);
    WHBLogPrint(text.c_str());
  }
}

ssize_t tee_write(std::string& buf, char const* ptr, size_t len)
{
  std::lock_guard<std::mutex> lock(g_log_mutex);
  for (size_t i = 0; i < len; ++i)
  {
    char const c = ptr[i];
    if (c == '\n')
    {
      emit_line(buf);
      buf.clear();
    }
    else if (c != '\r')
    {
      buf += c;
    }
  }
  return static_cast<ssize_t>(len);
}

ssize_t stdout_write(struct _reent*, void*, char const* ptr, size_t len)
{
  return tee_write(g_stdout_line, ptr, len);
}

ssize_t stderr_write(struct _reent*, void*, char const* ptr, size_t len)
{
  return tee_write(g_stderr_line, ptr, len);
}

void log_flush()
{
  fflush(stdout);
  fflush(stderr);
  std::lock_guard<std::mutex> lock(g_log_mutex);
  for (std::string* buf : { &g_stdout_line, &g_stderr_line })
  {
    if (!buf->empty())
    {
      emit_line(*buf);
      buf->clear();
    }
  }
  if (g_log)
    fflush(g_log);
}

/** Flush and commit the log file to the SD card. Without fsync() the data
    may be written but the file size never updated, so the log of a run
    that does not end with fclose() (crash, power off) would be empty. */
void log_sync()
{
  log_flush();
  std::lock_guard<std::mutex> lock(g_log_mutex);
  if (g_log)
    fsync(fileno(g_log));
}

/** Writes a line to the log (file and WHBLog), bypassing stdout. */
void log_printf(char const* fmt, ...)
{
  char text[512];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(text, sizeof(text), fmt, ap);
  va_end(ap);

  std::lock_guard<std::mutex> lock(g_log_mutex);
  emit_line(text);
}

void log_open()
{
  g_start = OSGetTime();

  // Any of them may fail (no network, no Aroma); WHBLog writes to whatever
  // is available.
  bool const udp = WHBLogUdpInit();
  bool const module = WHBLogModuleInit();
  bool const cafe = WHBLogCafeInit();
  g_whblog = udp || module || cafe;

  mkdir("fs:/vol/external01/wiiu", 0777);
  mkdir("fs:/vol/external01/wiiu/apps", 0777);
  mkdir("fs:/vol/external01/wiiu/apps/pingus", 0777);

  // keep the log of the previous run
  remove(kOldLogFile);
  rename(kLogFile, kOldLogFile);

  g_log = fopen(kLogFile, "w");
  if (g_log)
  {
    setvbuf(g_log, nullptr, _IOFBF, 16 * 1024);
  }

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

  log_printf("[WIIU ] log: file %s, udp %s, logging module %s, cafe %s",
             g_log ? "yes" : "NO (can't open)",
             udp ? "yes" : "no", module ? "yes" : "no", cafe ? "yes" : "no");
}

void log_close()
{
  log_flush();
  std::lock_guard<std::mutex> lock(g_log_mutex);
  if (g_log)
  {
    fclose(g_log);
    g_log = nullptr;
  }
  if (g_whblog)
  {
    WHBLogCafeDeinit();
    WHBLogModuleDeinit();
    WHBLogUdpDeinit();
    g_whblog = false;
  }
}

void log_memory(char const* when)
{
  struct mallinfo const info = mallinfo();
  g_heap_peak = std::max(g_heap_peak, static_cast<size_t>(info.uordblks));

  MEMHeapHandle const mem2 = MEMGetBaseHeapHandle(MEM_BASE_HEAP_MEM2);
  uint32_t const mem2_free = mem2 ? MEMGetTotalFreeSizeForExpHeap(mem2) : 0;

  log_printf("[MEM  ] %s: malloc used %.2f MB, peak %.2f MB, MEM2 free %.2f MB",
             when,
             static_cast<double>(info.uordblks) / (1024.0 * 1024.0),
             static_cast<double>(g_heap_peak) / (1024.0 * 1024.0),
             static_cast<double>(mem2_free) / (1024.0 * 1024.0));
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

bool is_dir(char const* path)
{
  struct stat st;
  return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

/** Commit the log when the game is about to be closed: leaving through the
    HOME menu may not come back to our destructor cleanly. */
int SDLCALL event_watch(void* /*userdata*/, SDL_Event* event)
{
  switch (event->type)
  {
    case SDL_QUIT:
      log_printf("[WIIU ] SDL_QUIT");
      log_sync();
      break;

    case SDL_APP_TERMINATING:
      log_printf("[WIIU ] SDL_APP_TERMINATING");
      log_sync();
      break;

    case SDL_APP_WILLENTERBACKGROUND:
      log_printf("[WIIU ] entering background (HOME menu)");
      log_sync();
      break;

    case SDL_APP_DIDENTERFOREGROUND:
      log_printf("[WIIU ] back in foreground");
      break;

    default:
      break;
  }
  return 1;
}

} // namespace

void sdl_ready()
{
  static bool installed = false;
  if (!installed)
  {
    installed = true;
    SDL_AddEventWatch(event_watch, nullptr);
  }
}

Platform::Platform(int argc, char** argv) :
  m_args(),
  m_argv()
{
  log_open();
  std::set_terminate(terminate_handler);

  log_printf("[WIIU ] Pingus Wii U - " PROJECT_VERSION);
  log_memory("startup");
  log_sync();

  // Pingus recurses quite deeply (sexp/prio parsing, ...); the 3DS port
  // needed 1 MiB. Logged so a too small main thread stack shows up.
  if (OSThread* thread = OSGetCurrentThread())
  {
    size_t const stack = static_cast<size_t>(static_cast<char*>(thread->stackStart) -
                                             static_cast<char*>(thread->stackEnd));
    log_printf("[WIIU ] main thread: core %u, stack %u KiB",
               OSGetCoreId(), static_cast<unsigned>(stack / 1024));
  }

  char const* datadir = kContentDataDir;
  if (!is_dir(kContentDataDir))
  {
    log_printf("[WIIU ] %s not found (not started as .wuhb?), trying %s",
               kContentDataDir, kSdDataDir);
    datadir = kSdDataDir;
  }

  // Controls: sd:/wiiu/apps/pingus/controller.scm if the user made one,
  // else the one in the game data.
  std::string controller = std::string(kUserDir) + "controller.scm";
  struct stat st;
  if (stat(controller.c_str(), &st) == 0 && S_ISREG(st.st_mode))
  {
    log_printf("[WIIU ] using the controls from %s", controller.c_str());
  }
  else
  {
    controller = std::string(datadir) + "/controller/wiiu.scm";
  }

  // Defaults: SDL renderer (GX2) at the TV resolution (see
  // SDLFramebuffer::set_video_mode()), INFO log level. Anything given on
  // the command line comes after them and so takes precedence.
  m_args.emplace_back(argc > 0 && argv[0] ? argv[0] : "pingus");
  m_args.emplace_back("--renderer");
  m_args.emplace_back("sdl");
  m_args.emplace_back("--controller");
  m_args.emplace_back(controller);
  m_args.emplace_back("--datadir");
  m_args.emplace_back(datadir);
  m_args.emplace_back("--userdir");
  m_args.emplace_back(kUserDir);
  m_args.emplace_back("--verbose");
  // the Wii Remote pointer needs a visible cursor
  m_args.emplace_back("--software-cursor");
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
  log_printf("[WIIU ] args:%s", cmdline.c_str());
}

Platform::~Platform()
{
  log_memory("shutdown");
  log_printf("[WIIU ] frames: %u", g_frames);
  log_printf("[WIIU ] log closed");
  log_close();
}

void
Platform::exited(int ret)
{
  log_flush();
  log_printf("[WIIU ] PingusMain::run() returned %d", ret);
  log_flush();
}

void frame()
{
  g_frames += 1;

  OSTime const now = OSGetTime();
  uint64_t const frame_ms = static_cast<uint64_t>(
    OSTicksToMilliseconds(now - (g_frames == 1 ? g_start : g_last_frame)));
  g_last_frame = now;

  if (g_frames == 1)
  {
    log_printf("[WIIU ] first frame reached after %llu ms",
               static_cast<unsigned long long>(frame_ms));
    log_memory("first frame");
    log_sync();
    g_flush_every_line = false;
    g_fps_start = now;
    g_fps_start_frame = g_frames;
    return;
  }

  if (frame_ms > kStallMs)
  {
    log_printf("[LOAD ] %llu ms", static_cast<unsigned long long>(frame_ms));
    log_memory("after load");
    // don't count the stall in the frame rate
    g_fps_start = now;
    g_fps_start_frame = g_frames;
    return;
  }

  g_slowest_frame_ms = std::max(g_slowest_frame_ms, frame_ms);

  if (g_frames % 600 == 0)
  {
    double const secs = static_cast<double>(OSTicksToMilliseconds(now - g_fps_start)) / 1000.0;
    if (secs > 0.0 && g_frames > g_fps_start_frame)
    {
      log_printf("[FPS  ] %.1f fps over the last %u frames, slowest frame %llu ms",
                 static_cast<double>(g_frames - g_fps_start_frame) / secs,
                 g_frames - g_fps_start_frame,
                 static_cast<unsigned long long>(g_slowest_frame_ms));
    }
    g_fps_start = now;
    g_fps_start_frame = g_frames;
    g_slowest_frame_ms = 0;
    log_memory("periodic");
    log_sync();
  }
}

} // namespace pingus::wiiu

/* EOF */
