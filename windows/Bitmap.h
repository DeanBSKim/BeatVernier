#pragma once
#include <windows.h>
#include <algorithm>
#include "ui/Pixels.h"

namespace win {
struct Bitmap {
  struct Viewport { int x, y, w, h; };
  BITMAPINFOHEADER header{};
  RGBQUAD colors[256]{};

  Bitmap() {
    header.biSize = sizeof(BITMAPINFOHEADER);
    header.biWidth = pixel::width;
    header.biHeight = -pixel::height;
    header.biPlanes = 1;
    header.biBitCount = 8;
    header.biClrUsed = UINT(pixel::palette.size());
    for (size_t i = 0; i < pixel::palette.size(); ++i) {
      auto c = pixel::palette[i];
      colors[i] = {BYTE(c), BYTE(c >> 8), BYTE(c >> 16), 0};
    }
  }

  // Fit the largest 16:9 viewport centered inside the client area.
  static Viewport fit(int clientW, int clientH) {
    if (clientW <= 0 || clientH <= 0) return {0, 0, pixel::width, pixel::height};
    int w = clientW;
    int h = clientW * pixel::height / pixel::width;
    if (h > clientH) {
      h = clientH;
      w = clientH * pixel::width / pixel::height;
    }
    return {(clientW - w) / 2, (clientH - h) / 2, std::max(1, w), std::max(1, h)};
  }

  static bool toCanvas(HWND window, int mx, int my, int& cx, int& cy) {
    RECT rc{};
    if (!GetClientRect(window, &rc)) return false;
    const auto vp = fit(rc.right - rc.left, rc.bottom - rc.top);
    if (mx < vp.x || mx >= vp.x + vp.w || my < vp.y || my >= vp.y + vp.h) return false;
    cx = std::clamp((mx - vp.x) * pixel::width / vp.w, 0, pixel::width - 1);
    cy = std::clamp((my - vp.y) * pixel::height / vp.h, 0, pixel::height - 1);
    return true;
  }

  void paint(HWND window, const pixel::Canvas& canvas) {
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(window, &ps);
    RECT rc{};
    GetClientRect(window, &rc);
    const int cw = rc.right - rc.left, ch = rc.bottom - rc.top;
    const auto vp = fit(cw, ch);
    if (vp.x > 0 || vp.y > 0) {
      const auto bg = pixel::palette[pixel::Void];
      HBRUSH brush = CreateSolidBrush(RGB(BYTE(bg >> 16), BYTE(bg >> 8), BYTE(bg)));
      if (vp.y > 0) {
        RECT top{0, 0, cw, vp.y}, bot{0, vp.y + vp.h, cw, ch};
        FillRect(dc, &top, brush);
        FillRect(dc, &bot, brush);
      }
      if (vp.x > 0) {
        RECT left{0, vp.y, vp.x, vp.y + vp.h}, right{vp.x + vp.w, vp.y, cw, vp.y + vp.h};
        FillRect(dc, &left, brush);
        FillRect(dc, &right, brush);
      }
      DeleteObject(brush);
    }
    SetStretchBltMode(dc, COLORONCOLOR);
    StretchDIBits(dc, vp.x, vp.y, vp.w, vp.h, 0, 0, pixel::width, pixel::height,
                  canvas.pixels.data(), reinterpret_cast<BITMAPINFO*>(this), DIB_RGB_COLORS, SRCCOPY);
    EndPaint(window, &ps);
  }
};
} // namespace win
