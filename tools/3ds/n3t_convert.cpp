// Pingus - Converts images into pre-encoded 3DS textures (.n3t)
//
// Taken from the SuperTux 3DS port (mk/3ds/tools/n3t_convert.cpp).
//
// Runs on the build machine (see tools/3ds/make-romfs.sh). Decoding PNGs,
// downscaling and swizzling them is a large part of the loading time on the
// Old 3DS; doing it here means the game only copies the result into memory.
// The encoding is the game's own (src/engine/display/n3ds/n3ds_texture_encode.hpp),
// and images are decoded with stb_image, which SDL_image uses on the 3DS too.
//
// Usage: n3t_convert [--no-shrink] [--full] input.png output.n3t
//   --no-shrink  for atlases (tilesets), see n3ds_texture::fit_dimension()
//   --full       keep the full resolution (images the game shows enlarged)
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 3 of the License, or
// (at your option) any later version.

#include <cassert>
#include <climits>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

// SDL_image's copy of stb_image is the decoder the game uses on the 3DS.
// Configure it like SDL_image's IMG_stb.c does, with the few SDL
// definitions it expects, so this tool decodes exactly the same way without
// needing SDL.
typedef uint8_t Uint8;
typedef uint16_t Uint16;
typedef uint32_t Uint32;
typedef int16_t Sint16;
typedef int32_t Sint32;
#define SDL_MAX_UINT32 UINT32_MAX
#define SDL_MAX_SINT32 INT32_MAX
#define SDL_MIN_SINT32 INT32_MIN
#define SDL_MAX_SINT16 INT16_MAX
#define SDL_MIN_SINT16 INT16_MIN
#define SDL_HasNEON() 0

static char g_stb_error[256] = "unknown error";
static int IMG_SetError(const char* fmt, ...)
{
  va_list args;
  va_start(args, fmt);
  std::vsnprintf(g_stb_error, sizeof(g_stb_error), fmt, args);
  va_end(args);
  return -1;
}

#define STB_IMAGE_STATIC
#define STBI_NO_THREAD_LOCALS
#define STBI_FAILURE_USERMSG
#define STBI_NO_STDIO
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_GIF
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_ASSERT assert
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include "engine/display/n3ds/n3ds_texture_encode.hpp"

int main(int argc, char** argv)
{
  bool allow_shrink = true;
  int downscale = n3ds_texture::DOWNSCALE;
  int arg = 1;
  for (; arg < argc && argv[arg][0] == '-'; ++arg)
  {
    if (std::strcmp(argv[arg], "--no-shrink") == 0)
      allow_shrink = false;
    else if (std::strcmp(argv[arg], "--full") == 0)
      downscale = 1;
    else
      break;
  }
  if (argc - arg != 2)
  {
    std::fprintf(stderr, "Usage: %s [--no-shrink] [--full] input.png output.n3t\n", argv[0]);
    return 2;
  }
  const char* input = argv[arg];
  const std::string output = argv[arg + 1];

  std::vector<unsigned char> file;
  if (FILE* in = std::fopen(input, "rb"))
  {
    unsigned char buf[65536];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), in)) > 0)
      file.insert(file.end(), buf, buf + n);
    std::fclose(in);
  }
  else
  {
    std::perror(input);
    return 1;
  }

  // SDL_image's stb_image only reads through callbacks.
  struct Reader { const std::vector<unsigned char>* data; size_t pos; } reader{ &file, 0 };
  stbi_io_callbacks callbacks;
  callbacks.read = [](void* user, char* out, int size) {
    auto* r = static_cast<Reader*>(user);
    const size_t n = std::min(static_cast<size_t>(size), r->data->size() - r->pos);
    std::memcpy(out, r->data->data() + r->pos, n);
    r->pos += n;
    return static_cast<int>(n);
  };
  callbacks.skip = [](void* user, int n) {
    auto* r = static_cast<Reader*>(user);
    const long pos = static_cast<long>(r->pos) + n;
    r->pos = static_cast<size_t>(std::clamp(pos, 0L, static_cast<long>(r->data->size())));
  };
  callbacks.eof = [](void* user) {
    auto* r = static_cast<Reader*>(user);
    return r->pos >= r->data->size() ? 1 : 0;
  };

  int w, h, channels;
  unsigned char* rgba = stbi_load_from_callbacks(&callbacks, &reader, &w, &h, &channels, 4);
  if (!rgba)
  {
    std::fprintf(stderr, "%s: %s\n", input, g_stb_error);
    return 1;
  }
  if (w > 0xFFFF || h > 0xFFFF)
  {
    std::fprintf(stderr, "%s: too large\n", input);
    stbi_image_free(rgba);
    return 1;
  }

  const n3ds_texture::Encoded enc = n3ds_texture::encode(
    [rgba, w](int x, int y) {
      const unsigned char* p = rgba + (static_cast<size_t>(y) * w + x) * 4;
      return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
    },
    w, h, allow_shrink, downscale);
  stbi_image_free(rgba);

  // Write to a temporary file first, so an interrupted run never leaves a
  // truncated .n3t behind.
  const std::string tmp = output + ".tmp";
  FILE* out = std::fopen(tmp.c_str(), "wb");
  if (!out)
  {
    std::perror(tmp.c_str());
    return 1;
  }
  const n3ds_texture::N3THeader header = n3ds_texture::make_header(enc, w, h);
  const bool ok = std::fwrite(&header, sizeof(header), 1, out) == 1 &&
                  std::fwrite(enc.data.data(), 1, enc.data.size(), out) == enc.data.size();
  if (std::fclose(out) != 0 || !ok || std::rename(tmp.c_str(), output.c_str()) != 0)
  {
    std::perror(output.c_str());
    std::remove(tmp.c_str());
    return 1;
  }
  return 0;
}
