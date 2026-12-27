// A small DXT5 (BC3) block encoder for the button icons loaded from PNG files. Pure C++, no
// game dependencies.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdlib>

namespace wet::button_icons
{
  // Encodes one 4x4 block of straight-alpha RGBA pixels (row by row, 16 pixels, 4 bytes each)
  // into the standard 16-byte DXT5 layout: alpha endpoints + 3-bit indices, then two RGB565
  // colour endpoints + 2-bit indices (BC3 colour is always four-colour mode).
  inline void EncodeDxt5Block(const uint8_t (&rgba)[16][4], uint8_t (&out)[16])
  {
    // --- alpha
    int amin = 255, amax = 0;
    for (const auto &p : rgba)
      amin = std::min<int>(amin, p[3]), amax = std::max<int>(amax, p[3]);
    int a0 = amax, a1 = amin;  // a0 > a1: eight-level mode; a0 == a1: one level is enough
    int palette[8] = {a0, a1};
    if (a0 > a1)
      for (int k = 1; k < 7; ++k)
        palette[k + 1] = ((7 - k) * a0 + k * a1) / 7;
    else
      for (int k = 1; k < 5; ++k)
        palette[k + 1] = ((5 - k) * a0 + k * a1) / 5, palette[6] = 0, palette[7] = 255;
    uint64_t alpha_bits = 0;
    for (int i = 0; i < 16; ++i)
    {
      int best = 0, best_distance = 1 << 30;
      for (int k = 0; k < 8; ++k)
      {
        const int distance = std::abs(int(rgba[i][3]) - palette[k]);
        if (distance < best_distance)
          best = k, best_distance = distance;
      }
      alpha_bits |= uint64_t(best) << (3 * i);
    }
    out[0] = uint8_t(a0);
    out[1] = uint8_t(a1);
    for (int i = 0; i < 6; ++i)
      out[2 + i] = uint8_t(alpha_bits >> (8 * i));

    // --- colour: the endpoints are the darkest and the lightest pixel that is visible (fully
    // transparent pixels hold no colour of their own)
    int lo = -1, hi = -1, lo_luma = 1 << 30, hi_luma = -1;
    for (int i = 0; i < 16; ++i)
    {
      if (rgba[i][3] == 0)
        continue;
      const int luma = 3 * rgba[i][0] + 6 * rgba[i][1] + rgba[i][2];
      if (luma < lo_luma)
        lo = i, lo_luma = luma;
      if (luma > hi_luma)
        hi = i, hi_luma = luma;
    }
    if (lo < 0)
      lo = hi = 0;
    const auto to565 = [](const uint8_t *c)
    { return uint16_t(((c[0] * 31 + 127) / 255) << 11 | ((c[1] * 63 + 127) / 255) << 5 | ((c[2] * 31 + 127) / 255)); };
    const uint16_t c0 = to565(rgba[hi]), c1 = to565(rgba[lo]);
    int endpoints[2][3];
    const uint16_t values[2] = {c0, c1};
    for (int e = 0; e < 2; ++e)
    {
      endpoints[e][0] = (values[e] >> 11 & 31) * 255 / 31;
      endpoints[e][1] = (values[e] >> 5 & 63) * 255 / 63;
      endpoints[e][2] = (values[e] & 31) * 255 / 31;
    }
    int colors[4][3];
    for (int c = 0; c < 3; ++c)
    {
      colors[0][c] = endpoints[0][c];
      colors[1][c] = endpoints[1][c];
      colors[2][c] = (2 * endpoints[0][c] + endpoints[1][c]) / 3;
      colors[3][c] = (endpoints[0][c] + 2 * endpoints[1][c]) / 3;
    }
    uint32_t color_bits = 0;
    for (int i = 0; i < 16; ++i)
    {
      int best = 0, best_distance = 1 << 30;
      for (int k = 0; k < 4; ++k)
      {
        int distance = 0;
        for (int c = 0; c < 3; ++c)
          distance += (rgba[i][c] - colors[k][c]) * (rgba[i][c] - colors[k][c]);
        if (distance < best_distance)
          best = k, best_distance = distance;
      }
      color_bits |= uint32_t(best) << (2 * i);
    }
    out[8] = uint8_t(c0), out[9] = uint8_t(c0 >> 8);
    out[10] = uint8_t(c1), out[11] = uint8_t(c1 >> 8);
    for (int i = 0; i < 4; ++i)
      out[12 + i] = uint8_t(color_bits >> (8 * i));
  }
}
