#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>

#include "Hangul.h"
#include "Sprites.h"

namespace pixel {
constexpr int width = 640, height = 360;
using Byte = std::uint8_t;

// Studio Graphite 16-color indexed palette (role-based semantic slots).
// Neutral chrome (14% sat), WCAG AA text >= 6.5:1, UI borders >= 3.0:1,
// Okabe-Ito colorblind-safe Rush (sky blue) / Drag (orange) axis.
enum Color : Byte {
  Void, Base, Surface, Elevated, Line, Border, Muted, Text, Bright,
  PocketBg, PocketLine, Pocket, Rush, Drag, Alert, Blush,
  // Compatibility aliases
  Black = Void, Panel = Surface, Shade = Elevated, Ice = Text, White = Bright,
  GreenBase = PocketBg, GreenDim = PocketLine, Mint = Pocket, Cyan = Rush,
  Amber = Drag, Red = Alert, Blue = Blush
};
constexpr std::array<std::uint32_t, 16> palette{
  0x0e1014, 0x15171c, 0x1e2128, 0x282c36, 0x3b414f, 0x626b7e, 0x9ea6b5, 0xdfe3ea, 0xf4f6f9,
  0x122b23, 0x389474, 0x4ad89d, 0x5cb8f2, 0xf0a448, 0xe86b66, 0xf2a7b8
};

// Sprite LUT mapping packed 4-bit indices (1..5) to pixel::Color (0 = transparent).
inline constexpr Color bunnyLut[6]{Void, Void, Bright, Text, Rush, Pocket};

// Hand-drawn 5x7 glyphs. Each byte is a row, bit 4 is the left edge.
constexpr char alphabet[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ+-./:%<>[]?";
constexpr Byte glyphs[][7] = {
  {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14}, {14,17,1,2,4,8,31},
  {30,1,1,14,1,1,30}, {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30},
  {6,8,16,30,17,17,14}, {31,1,2,4,8,8,8}, {14,17,17,14,17,17,14},
  {14,17,17,15,1,2,12},
  {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30}, {15,16,16,16,16,16,15},
  {30,17,17,17,17,17,30}, {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
  {15,16,16,23,17,17,15}, {17,17,17,31,17,17,17}, {14,4,4,4,4,4,14},
  {7,2,2,2,2,18,12}, {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
  {17,27,21,21,17,17,17}, {17,25,21,21,19,17,17}, {14,17,17,17,17,17,14},
  {30,17,17,30,16,16,16}, {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},
  {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4}, {17,17,17,17,17,17,14},
  {17,17,17,17,17,10,4}, {17,17,17,21,21,27,17}, {17,17,10,4,10,17,17},
  {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31},
  {0,4,4,31,4,4,0}, {0,0,0,31,0,0,0}, {0,0,0,0,0,6,6}, {1,1,2,4,8,16,16},
  {0,6,6,0,6,6,0}, {25,25,2,4,8,19,19}, {2,4,8,16,8,4,2}, {8,4,2,1,2,4,8},
  {14,8,8,8,8,8,14}, {14,2,2,2,2,2,14}, {14,17,1,2,4,0,4}
};
static_assert(sizeof(glyphs) == (sizeof(alphabet)-1)*7);

// 7x11 glyphs for captions and axis numbers have a 9-pixel advance.
// One byte per row, bit 6 is the left edge. Same order as alphabet above.
constexpr Byte captionGlyphs[][11] = {
  {62,99,99,99,99,99,99,99,99,99,62}, {12,28,60,12,12,12,12,12,12,12,63},
  {62,99,3,3,6,12,24,48,96,96,127}, {126,3,3,3,6,28,6,3,3,99,62},
  {6,14,30,54,102,102,127,6,6,6,6}, {127,96,96,96,126,3,3,3,3,99,62},
  {30,48,96,96,126,99,99,99,99,99,62}, {127,3,3,6,6,12,12,24,24,24,24},
  {62,99,99,99,99,62,99,99,99,99,62}, {62,99,99,99,99,99,63,3,3,6,60},
  {28,54,99,99,99,99,127,99,99,99,99}, {126,99,99,99,99,126,99,99,99,99,126},
  {62,99,99,96,96,96,96,96,99,99,62}, {124,102,99,99,99,99,99,99,99,102,124},
  {127,96,96,96,96,126,96,96,96,96,127}, {127,96,96,96,96,126,96,96,96,96,96},
  {62,99,99,96,96,111,99,99,99,99,63}, {99,99,99,99,99,127,99,99,99,99,99},
  {63,12,12,12,12,12,12,12,12,12,63}, {31,3,3,3,3,3,3,3,99,99,62},
  {99,99,102,108,120,112,120,108,102,99,99}, {96,96,96,96,96,96,96,96,96,96,127},
  {99,119,119,127,107,107,99,99,99,99,99}, {99,99,115,115,123,107,111,103,103,99,99},
  {62,99,99,99,99,99,99,99,99,99,62}, {126,99,99,99,99,126,96,96,96,96,96},
  {62,99,99,99,99,99,99,99,107,102,61}, {126,99,99,99,99,126,120,108,102,99,99},
  {62,99,99,96,112,62,7,3,99,99,62}, {127,12,12,12,12,12,12,12,12,12,12},
  {99,99,99,99,99,99,99,99,99,99,62}, {99,99,99,99,99,99,54,54,54,28,8},
  {99,99,99,99,99,107,107,107,127,119,99}, {99,99,99,54,28,8,28,54,99,99,99},
  {99,99,99,54,54,28,8,8,8,8,8}, {127,3,3,6,12,24,48,96,96,96,127},
  {0,0,8,8,8,127,8,8,8,0,0}, {0,0,0,0,0,127,0,0,0,0,0},
  {0,0,0,0,0,0,0,0,0,24,24}, {3,3,6,6,12,12,24,24,48,48,96},
  {0,0,24,24,0,0,0,24,24,0,0}, {99,99,6,6,12,12,24,24,48,99,99},
  {0,3,6,12,24,48,24,12,6,3,0}, {0,96,48,24,12,6,12,24,48,96,0},
  {30,24,24,24,24,24,24,24,24,24,30}, {60,12,12,12,12,12,12,12,12,12,60},
  {62,99,99,3,6,12,12,0,0,12,12}
};
static_assert(sizeof(captionGlyphs) == (sizeof(alphabet)-1)*11);

inline char32_t decodeUtf8(const char*& p) {
  const auto c0 = static_cast<std::uint8_t>(*p++);
  if (c0 < 0x80) return c0;
  if ((c0 & 0xE0) == 0xC0 && p[0]) {
    const auto c1 = static_cast<std::uint8_t>(*p++);
    return ((c0 & 0x1Fu) << 6) | (c1 & 0x3Fu);
  }
  if ((c0 & 0xF0) == 0xE0 && p[0] && p[1]) {
    const auto c1 = static_cast<std::uint8_t>(*p++);
    const auto c2 = static_cast<std::uint8_t>(*p++);
    return ((c0 & 0x0Fu) << 12) | ((c1 & 0x3Fu) << 6) | (c2 & 0x3Fu);
  }
  if ((c0 & 0xF8) == 0xF0 && p[0] && p[1] && p[2]) {
    const auto c1 = static_cast<std::uint8_t>(*p++);
    const auto c2 = static_cast<std::uint8_t>(*p++);
    const auto c3 = static_cast<std::uint8_t>(*p++);
    return ((c0 & 0x07u) << 18) | ((c1 & 0x3Fu) << 12) | ((c2 & 0x3Fu) << 6) | (c3 & 0x3Fu);
  }
  return '?';
}

struct Canvas {
  std::array<Byte, width*height> pixels{};
  void set(int x, int y, Color color) {
    if (x >= 0 && x < width && y >= 0 && y < height) pixels[y*width+x] = color;
  }
  void fill(int x, int y, int w, int h, Color color) {
    const int left = std::max(x, 0), right = std::min(x+w, width);
    if (left >= right) return;
    for (int row = std::max(0,y); row < std::min(height,y+h); ++row)
      std::memset(pixels.data()+row*width+left, color, right-left);
  }
  void box(int x, int y, int w, int h, Color edge, Color color) {
    fill(x,y,w,h,edge);
    if (w > 2 && h > 2) fill(x+1,y+1,w-2,h-2,color);
  }
  void outline(int x, int y, int w, int h, Color edge) {
    fill(x,y,w,1,edge);
    fill(x,y+h-1,w,1,edge);
    fill(x,y,1,h,edge);
    fill(x+w-1,y,1,h,edge);
  }
  // Subtle dark scrim using a 1px checkerboard for drawers/modals
  void dim(int x, int y, int w, int h, Color color = Void) {
    const int x0 = std::max(0, x), x1 = std::min(width, x+w);
    const int y0 = std::max(0, y), y1 = std::min(height, y+h);
    for (int row = y0; row < y1; ++row)
      for (int col = x0 + ((row & 1) ? 1 : 0); col < x1; col += 2)
        pixels[row*width + col] = color;
  }
  void sprite32(int x, int y, const std::array<std::uint8_t, 512>& data, const Color* lut = bunnyLut) {
    for (int row = 0; row < bunnySize; ++row) {
      for (int pair = 0; pair < 16; ++pair) {
        const auto byte = data[row*16 + pair];
        const unsigned hi = byte >> 4, lo = byte & 0x0Fu;
        if (hi && hi < 6) set(x + pair*2, y + row, lut[hi]);
        if (lo && lo < 6) set(x + pair*2 + 1, y + row, lut[lo]);
      }
    }
  }
  // Double-encoded Rush (-1) / Drag (+1) crisp pixel chevron triangle
  void chevron(int cx, int cy, int dir, int radius, Color fillCol, Color edgeCol, bool hollow = false) {
    // Draw outer edge border first
    for (int dy = -radius-1; dy <= radius+1; ++dy) {
      const int span = std::max(0, radius + 1 - std::abs(dy));
      if (span <= 0) continue;
      for (int step = 0; step < span + 1; ++step) {
        const int px = cx + dir * (step - (radius/2));
        set(px, cy + dy, edgeCol);
      }
    }
    if (hollow) {
      // Hollow core for extreme (> ±25ms) alerts
      for (int dy = -(radius-2); dy <= radius-2; ++dy) {
        const int span = std::max(0, radius - 1 - std::abs(dy));
        for (int step = 1; step < span; ++step) {
          const int px = cx + dir * (step - (radius/2));
          set(px, cy + dy, Void);
        }
      }
      return;
    }
    for (int dy = -radius; dy <= radius; ++dy) {
      const int span = std::max(0, radius - std::abs(dy));
      for (int step = 0; step < span + 1; ++step) {
        const int px = cx + dir * (step - (radius/2));
        set(px, cy + dy, fillCol);
      }
    }
  }
  static int advance(int scale) { return scale == 1 ? 8 : 6*scale; }
  static int hangulScale(int scale) { return scale <= 1 ? 1 : std::max(1, (scale*7 + 5) / 12); }
  static int charAdvance(char32_t cp, int scale) {
    if (cp == ' ') return scale == 1 ? 5 : 4*scale;
    if (cp == '(' || cp == ')' || cp == ':') return scale == 1 ? 6 : 5*scale;
    if (cp < 0x80) return advance(scale);
    if (cp == 0x00B7) return 5 * hangulScale(scale); // ·
    if (cp == 0x25C0 || cp == 0x25B6 || cp == 0x25BE) return 8 * hangulScale(scale); // ◀ ▶ ▾
    return 12 * hangulScale(scale) + 1;
  }
  static int measure(const char* str, int scale = 1, int weight = 0) {
    if (!str || !*str) return 0;
    int total = 0;
    const char* p = str;
    while (*p) total += charAdvance(decodeUtf8(p), scale);
    return std::max(0, total - 1 + weight);
  }
  void text(int x, int y, const char* str, Color color, int scale = 1, int weight = 0) {
    if (!str) return;
    const int rowsPerGlyph = scale == 1 ? 11 : 7;
    const int columns = scale == 1 ? 7 : 5;
    const int hs = hangulScale(scale);
    const int hOffsetY = (rowsPerGlyph * scale - 12 * hs) / 2;
    const char* p = str;
    while (*p) {
      char32_t cp = decodeUtf8(p);
      if (cp < 0x80) {
        if (cp == '(') cp = '[';
        if (cp == ')') cp = ']';
        char c = static_cast<char>(cp);
        if (c >= 'a' && c <= 'z') c -= 'a'-'A';
        const char* found = std::strchr(alphabet, c);
        if (found) {
          const auto* rows = scale == 1 ? captionGlyphs[found-alphabet] : glyphs[found-alphabet];
          const int pad = (cp == '[' || cp == ']') ? -1 : 0;
          for (int r = 0; r < rowsPerGlyph; ++r)
            for (int col = 0; col < columns; ++col)
              if (rows[r] & (1 << (columns-1-col)))
                fill(x + pad + col*scale, y + r*scale, scale + weight, scale, color);
        }
        x += charAdvance(cp, scale);
      } else {
        if (const auto* g = findGlyph12(cp)) {
          const int leftTrim = (cp == 0x00B7) ? -4*hs : (cp == 0x25C0 || cp == 0x25B6 || cp == 0x25BE) ? -2*hs : 0;
          for (int r = 0; r < 12; ++r)
            for (int col = 0; col < 12; ++col)
              if (g->rows[r] & (1u << (11 - col)))
                fill(x + leftTrim + col*hs, y + hOffsetY + r*hs, hs + weight, hs, color);
        }
        x += charAdvance(cp, scale);
      }
    }
  }
  void center(int x, int y, const char* str, Color color, int scale = 1, int weight = 0) {
    const int w = measure(str, scale, weight);
    const int h = (scale == 1 ? 11 : 7*scale);
    text(x - w/2, y - h/2, str, color, scale, weight);
  }
  void right(int rx, int y, const char* str, Color color, int scale = 1, int weight = 0) {
    const int w = measure(str, scale, weight);
    const int h = (scale == 1 ? 11 : 7*scale);
    text(rx - w, y - h/2, str, color, scale, weight);
  }
};
} // namespace pixel
