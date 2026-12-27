#pragma once
#include <windows.h>
#include "ui/Pixels.h"

namespace win {
struct Bitmap {
  BITMAPINFOHEADER header{};
  RGBQUAD colors[256]{};

  Bitmap() {
    header.biSize = sizeof(BITMAPINFOHEADER);
    header.biWidth = pixel::width;
    header.biHeight = -pixel::height;
    header.biPlanes = 1;
    header.biBitCount = 8;
    header.biClrUsed = UINT(pixel::palette.size());
    for (size_t i=0; i<pixel::palette.size(); ++i) {
      auto c = pixel::palette[i];
      colors[i] = {BYTE(c),BYTE(c>>8),BYTE(c>>16),0};
    }
  }
  void paint(HWND window, const pixel::Canvas& canvas, int scale=1) {
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(window,&ps);
    SetStretchBltMode(dc,COLORONCOLOR);
    StretchDIBits(dc,0,0,pixel::width*scale,pixel::height*scale,0,0,pixel::width,pixel::height,
                  canvas.pixels.data(),reinterpret_cast<BITMAPINFO*>(this),DIB_RGB_COLORS,SRCCOPY);
    EndPaint(window,&ps);
  }
};
}
