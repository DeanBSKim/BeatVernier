#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>

namespace pixel {
constexpr int width = 640, height = 360;
using Byte = std::uint8_t;
enum Color : Byte {
  Black, Base, Panel, Shade, Line, Border, Muted, Ice, White,
  GreenBase, GreenDim, Mint, Cyan, Amber, Red, Blue
};
constexpr std::array<std::uint32_t, 16> palette{
  0x060e18, 0x0c1827, 0x14263a, 0x203750, 0x30516b, 0x4c718a, 0xabc4d3, 0xd2e6f0, 0xe1f4ef,
  0x0c302e, 0x267861, 0x5cf2af, 0x56d5f6, 0xffc85b, 0xff7170, 0x28619a
};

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

struct Canvas {
  std::array<Byte, width*height> pixels{};
  void fill(int x, int y, int w, int h, Color color) {
    const int left = std::max(x, 0), right = std::min(x+w, width);
    if (left >= right) return;
    for (int row = std::max(0,y); row < std::min(height,y+h); ++row)
      std::memset(pixels.data()+row*width+left, color, right-left);
  }
  void box(int x, int y, int w, int h, Color edge, Color color) {
    fill(x,y,w,h,edge);
    fill(x+1,y+1,w-2,h-2,color);
  }
  static int advance(int scale) { return scale == 1 ? 9 : 6*scale; }
  void text(int x, int y, const char* str, Color color, int scale = 1, int weight = 0) {
    const int rowsPerGlyph = scale == 1 ? 11 : 7;
    const int columns = scale == 1 ? 7 : 5;
    for (; *str; ++str, x += advance(scale)) {
      char c = *str;
      if (c >= 'a' && c <= 'z') c -= 'a'-'A';
      const char* p = std::strchr(alphabet,c);
      if (!p) continue;
      const auto* rows = scale == 1 ? captionGlyphs[p-alphabet] : glyphs[p-alphabet];
      for (int r=0; r<rowsPerGlyph; ++r)
        for (int col=0; col<columns; ++col)
          if (rows[r] & (1 << (columns-1-col)))
            fill(x+col*scale,y+r*scale,scale+weight,scale,color);
    }
  }
  void center(int x, int y, const char* str, Color color, int scale = 1, int weight = 0) {
    const int w = int(std::strlen(str))*advance(scale) - (scale == 1 ? 2 : scale) + weight;
    text(x-w/2,y-(scale == 1 ? 11 : 7*scale)/2,str,color,scale,weight);
  }
};
} // namespace pixel
