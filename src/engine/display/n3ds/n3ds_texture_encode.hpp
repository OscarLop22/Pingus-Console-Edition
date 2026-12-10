//  SuperTux
//  Copyright (C) 2026 SuperTux Devs
//
//  This program is free software: you can redistribute it and/or modify
//  it under the terms of the GNU General Public License as published by
//  the Free Software Foundation, either version 3 of the License, or
//  (at your option) any later version.
//
//  This program is distributed in the hope that it will be useful,
//  but WITHOUT ANY WARRANTY; without even the implied warranty of
//  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//  GNU General Public License for more details.
//
//  You should have received a copy of the GNU General Public License
//  along with this program.  If not, see <http://www.gnu.org/licenses/>.

//  Taken from the SuperTux 3DS port (src/video/n3ds/n3ds_texture_encode.hpp).
//  Keep both copies in sync when changing the encoder.

#pragma once

// Turns an image into a ready-to-use 3DS texture: downscaled to the screen
// resolution, fitted into a power-of-two size and swizzled into the GPU's
// tiled layout.
//
// Header-only and free of SDL/libctru, because the same code runs in two
// places: in the game (for images without a pre-converted version) and in
// mk/3ds/tools/n3t_convert.cpp, which converts all images at build time into
// .n3t files, so the 3DS only has to copy them into memory.

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace n3ds_texture {

/** Textures are downscaled by this factor: the game renders at a logical
    800x480 onto the 400x240 top screen. */
constexpr int DOWNSCALE = 2;
constexpr int MAX_TEXTURE_SIZE = 1024;
constexpr int MIN_TEXTURE_SIZE = 8;

inline int next_pow2(int v)
{
  int p = MIN_TEXTURE_SIZE;
  while (p < v)
    p <<= 1;
  return p;
}

/** Pixels are RGBA8888 (0xRRGGBBAA), which is also the GPU_RGBA8 layout. */
inline uint8_t red(uint32_t p) { return static_cast<uint8_t>(p >> 24); }
inline uint8_t green(uint32_t p) { return static_cast<uint8_t>(p >> 16); }
inline uint8_t blue(uint32_t p) { return static_cast<uint8_t>(p >> 8); }
inline uint8_t alpha(uint32_t p) { return static_cast<uint8_t>(p); }

/** Halves an image with a 2x2 box filter. Colors are weighted by alpha so
    transparent pixels don't darken the edges of sprites. get(x, y) returns
    a pixel as RGBA8888. */
template<typename Get>
std::vector<uint32_t> halve(const Get& get, int w, int h, int& out_w, int& out_h)
{
  out_w = std::max(1, (w + 1) / 2);
  out_h = std::max(1, (h + 1) / 2);
  std::vector<uint32_t> dst(static_cast<size_t>(out_w) * static_cast<size_t>(out_h));

  for (int y = 0; y < out_h; ++y)
  {
    const int y0 = std::min(2 * y, h - 1);
    const int y1 = std::min(2 * y + 1, h - 1);
    for (int x = 0; x < out_w; ++x)
    {
      const int x0 = std::min(2 * x, w - 1);
      const int x1 = std::min(2 * x + 1, w - 1);
      const uint32_t px[4] = { get(x0, y0), get(x1, y0), get(x0, y1), get(x1, y1) };

      unsigned r = 0, g = 0, b = 0, a = 0;
      for (uint32_t p : px)
      {
        r += red(p) * alpha(p);
        g += green(p) * alpha(p);
        b += blue(p) * alpha(p);
        a += alpha(p);
      }

      uint32_t out = 0;
      if (a > 0)
      {
        out = ((r / a) << 24) | ((g / a) << 16) | ((b / a) << 8) | ((a + 2) / 4);
      }
      dst[static_cast<size_t>(y * out_w + x)] = out;
    }
  }
  return dst;
}

inline std::vector<uint32_t> halve(const std::vector<uint32_t>& src, int w, int h, int& out_w, int& out_h)
{
  return halve([&src, w](int x, int y) { return src[static_cast<size_t>(y * w + x)]; }, w, h, out_w, out_h);
}

/** Texture size for an image dimension. Large images (backgrounds) are
    shrunk to the power of two below instead of padded to the one above when
    that loses at most a third: 640x360 becomes 512x256 (0.5 MiB) instead of
    being padded to 1024x512 (2 MiB). Small images (sprites, tiles) are
    always padded, so they stay sharp. */
inline int fit_dimension(int v)
{
  constexpr int SHRINK_MIN_SIZE = 256;
  const int upper = next_pow2(v);
  if (v < SHRINK_MIN_SIZE || upper == v)
    return upper;
  const int lower = upper / 2;
  return (v * 2 <= lower * 3) ? lower : upper;
}

/** Bilinear resize of an RGBA8888 image, weighting colors by alpha. Only
    used for shrinking by less than 2x, where bilinear is good enough. */
inline std::vector<uint32_t> resample(const std::vector<uint32_t>& src, int w, int h, int out_w, int out_h)
{
  std::vector<uint32_t> dst(static_cast<size_t>(out_w) * static_cast<size_t>(out_h));
  const float fx = static_cast<float>(w) / static_cast<float>(out_w);
  const float fy = static_cast<float>(h) / static_cast<float>(out_h);

  for (int y = 0; y < out_h; ++y)
  {
    const float sy = std::max(0.0f, (static_cast<float>(y) + 0.5f) * fy - 0.5f);
    const int y0 = std::min(static_cast<int>(sy), h - 1);
    const int y1 = std::min(y0 + 1, h - 1);
    const float ty = sy - static_cast<float>(y0);
    for (int x = 0; x < out_w; ++x)
    {
      const float sx = std::max(0.0f, (static_cast<float>(x) + 0.5f) * fx - 0.5f);
      const int x0 = std::min(static_cast<int>(sx), w - 1);
      const int x1 = std::min(x0 + 1, w - 1);
      const float tx = sx - static_cast<float>(x0);

      const uint32_t px[4] = {
        src[static_cast<size_t>(y0 * w + x0)], src[static_cast<size_t>(y0 * w + x1)],
        src[static_cast<size_t>(y1 * w + x0)], src[static_cast<size_t>(y1 * w + x1)]
      };
      const float wt[4] = { (1 - tx) * (1 - ty), tx * (1 - ty), (1 - tx) * ty, tx * ty };

      float r = 0, g = 0, b = 0, a = 0;
      for (int i = 0; i < 4; ++i)
      {
        const float wa = wt[i] * static_cast<float>(alpha(px[i]));
        r += wa * static_cast<float>(red(px[i]));
        g += wa * static_cast<float>(green(px[i]));
        b += wa * static_cast<float>(blue(px[i]));
        a += wa;
      }

      uint32_t out = 0;
      if (a > 0.0f)
      {
        out = (static_cast<uint32_t>(r / a + 0.5f) << 24) |
              (static_cast<uint32_t>(g / a + 0.5f) << 16) |
              (static_cast<uint32_t>(b / a + 0.5f) << 8) |
              static_cast<uint32_t>(std::min(a, 255.0f) + 0.5f);
      }
      dst[static_cast<size_t>(y * out_w + x)] = out;
    }
  }
  return dst;
}

/** Offset of pixel (x, y) in the tiled texture layout: 8x8 tiles in
    row-major order, Morton (Z) order inside each tile. Rows are stored top
    to bottom, like the image; the GPU maps v = 1.0 to the first row.
    Verified against the output of devkitPro's tex3ds. */
inline size_t tiled_offset(int x, int y, int tex_w)
{
  return static_cast<size_t>((((y >> 3) * (tex_w >> 3) + (x >> 3)) << 6) +
         ((x & 1) | ((y & 1) << 1) | ((x & 2) << 1) | ((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3)));
}

/** A texture ready for upload. */
struct Encoded
{
  int tex_w = 0;
  int tex_h = 0;
  bool rgb565 = false;  // otherwise RGBA8
  float uv_w = 1.0f;    // fraction of the texture covered by the image
  float uv_h = 1.0f;
  std::vector<uint8_t> data;
};

/** Encodes an image of src_w x src_h pixels; get(x, y) returns RGBA8888.
    allow_shrink: see fit_dimension(); off for atlases (tilesets), whose tile
    borders must stay on texel borders.
    downscale: 2 (DOWNSCALE) or 1 to keep the full resolution, for images
    the game shows enlarged (Pingus: the story pictures). */
template<typename Get>
Encoded encode(const Get& get, int src_w, int src_h, bool allow_shrink, int downscale = DOWNSCALE)
{
  int w = src_w;
  int h = src_h;
  std::vector<uint32_t> pixels;
  static_assert(DOWNSCALE == 1 || DOWNSCALE == 2, "only 1x or 2x downscaling is implemented");
  if (downscale == 2)
  {
    pixels = halve(get, src_w, src_h, w, h);
  }
  else
  {
    pixels.resize(static_cast<size_t>(w) * static_cast<size_t>(h));
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x)
        pixels[static_cast<size_t>(y * w + x)] = get(x, y);
  }

  // The GPU limit.
  while (w > MAX_TEXTURE_SIZE || h > MAX_TEXTURE_SIZE)
  {
    int nw, nh;
    pixels = halve(pixels, w, h, nw, nh);
    w = nw;
    h = nh;
  }

  // Shrink large images to fit a power-of-two texture snugly.
  const int fit_w = allow_shrink ? std::min(fit_dimension(w), w) : w;
  const int fit_h = allow_shrink ? std::min(fit_dimension(h), h) : h;
  if (fit_w != w || fit_h != h)
  {
    pixels = resample(pixels, w, h, fit_w, fit_h);
    w = fit_w;
    h = fit_h;
  }

  Encoded out;
  out.rgb565 = std::all_of(pixels.begin(), pixels.end(), [](uint32_t p) { return alpha(p) == 0xFF; });
  out.tex_w = next_pow2(w);
  out.tex_h = next_pow2(h);
  out.uv_w = static_cast<float>(w) / static_cast<float>(out.tex_w);
  out.uv_h = static_cast<float>(h) / static_cast<float>(out.tex_h);
  const size_t bpp = out.rgb565 ? 2 : 4;
  out.data.assign(static_cast<size_t>(out.tex_w) * static_cast<size_t>(out.tex_h) * bpp, 0);

  // The image goes into the top-left corner; the edge pixels are repeated
  // once into the padding so linear filtering doesn't bleed garbage into the
  // image borders.
  const int fill_w = std::min(w + 1, out.tex_w);
  const int fill_h = std::min(h + 1, out.tex_h);
  for (int y = 0; y < fill_h; ++y)
  {
    const int sy = std::min(y, h - 1);
    for (int x = 0; x < fill_w; ++x)
    {
      const uint32_t p = pixels[static_cast<size_t>(sy * w + std::min(x, w - 1))];
      uint8_t* dst = out.data.data() + tiled_offset(x, y, out.tex_w) * bpp;
      if (out.rgb565)
      {
        const uint16_t v = static_cast<uint16_t>(((red(p) >> 3) << 11) | ((green(p) >> 2) << 5) | (blue(p) >> 3));
        std::memcpy(dst, &v, sizeof(v)); // little endian, like the 3DS
      }
      else
      {
        std::memcpy(dst, &p, sizeof(p));
      }
    }
  }
  return out;
}

/** .n3t file: this header followed by Encoded::data. Little endian. */
struct N3THeader
{
  char magic[4];        // "N3T1"
  uint16_t image_w;     // original image size, for validation
  uint16_t image_h;
  uint16_t tex_w;
  uint16_t tex_h;
  uint8_t rgb565;
  uint8_t reserved[3];
  float uv_w;
  float uv_h;
  uint32_t data_size;
};
static_assert(sizeof(N3THeader) == 28, "N3THeader must not have padding");

inline N3THeader make_header(const Encoded& enc, int image_w, int image_h)
{
  N3THeader header{};
  std::memcpy(header.magic, "N3T1", 4);
  header.image_w = static_cast<uint16_t>(image_w);
  header.image_h = static_cast<uint16_t>(image_h);
  header.tex_w = static_cast<uint16_t>(enc.tex_w);
  header.tex_h = static_cast<uint16_t>(enc.tex_h);
  header.rgb565 = enc.rgb565 ? 1 : 0;
  header.uv_w = enc.uv_w;
  header.uv_h = enc.uv_h;
  header.data_size = static_cast<uint32_t>(enc.data.size());
  return header;
}

inline bool header_valid(const N3THeader& header)
{
  const size_t bpp = header.rgb565 ? 2 : 4;
  return std::memcmp(header.magic, "N3T1", 4) == 0 &&
         header.tex_w >= MIN_TEXTURE_SIZE && header.tex_w <= MAX_TEXTURE_SIZE &&
         header.tex_h >= MIN_TEXTURE_SIZE && header.tex_h <= MAX_TEXTURE_SIZE &&
         header.data_size == static_cast<size_t>(header.tex_w) * header.tex_h * bpp;
}

} // namespace n3ds_texture

/* EOF */
