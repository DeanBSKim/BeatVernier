#pragma once
#include "PixelView.h"
#include <xcb/xcb.h>
#include <cstdlib>
#include <cerrno>
#include <thread>
#include <poll.h>
#include <sys/eventfd.h>
#include <unistd.h>

// An editor owns a separate X connection. No X11 calls, timers or window
// handles are shared with the DAW's event loop or the audio callback.
class PixelWindow final : private bvui::PixelView {
  xcb_connection_t* connection = nullptr;
  xcb_window_t child = 0;
  xcb_gcontext_t gc = 0;
  uint8_t depth = 0;
  static constexpr int scale = BV_SCALE;
  pixel::Canvas previous;
  std::array<uint32_t, pixel::width * scale * 8> scratch{};
  int shutdownFd = -1;
  std::thread worker;

  void present(bool force) {
    using namespace pixel;
    // Compare 8-line strips. Submit only the changed columns in each strip.
    // Expand to TrueColor in bounded chunks, below the core X request limit.
    for (int y = 0; y < height; y += 8) {
      int left = width, right = 0;
      for (int row = y; row < y+8; ++row) {
        auto* old = previous.pixels.data()+row*width;
        const auto* src = canvas.pixels.data()+row*width;
        if (!force && !std::memcmp(old,src,width)) continue;
        int l = 0, r = width;
        if (!force) {
          while (src[l] == old[l]) ++l;
          while (src[r-1] == old[r-1]) --r;
        }
        left = std::min(left,l);
        right = std::max(right,r);
        std::memcpy(old+l,src+l,r-l);
      }
      if (right <= left) continue;
      const int w = (right-left)*scale;
      for (int part=0; part<scale; ++part) {
        auto* dst = scratch.data();
        for (int row=0; row<8; ++row) {
          const int sy = y + (part*8+row)/scale;
          for (int x=left; x<right; ++x)
            dst = std::fill_n(dst,scale,0xff000000u | palette[canvas.pixels[sy*width+x]]);
        }
        xcb_put_image(connection,XCB_IMAGE_FORMAT_Z_PIXMAP,child,gc,w,8,
                      left*scale,y*scale+part*8,0,depth,w*8*4,
                      reinterpret_cast<const uint8_t*>(scratch.data()));
      }
    }
    xcb_flush(connection);
  }

  void run() {
    pollfd fds[]{{xcb_get_file_descriptor(connection),POLLIN,0}, {shutdownFd,POLLIN,0}};
    bool expose = true;
    while (!xcb_connection_has_error(connection)) {
      const auto next = bvui::Clock::now() + std::chrono::microseconds(1000000/PLUG_FPS);
      while (auto* event = xcb_poll_for_event(connection)) {
        const int type = event->response_type & 0x7f;
        if (type == XCB_EXPOSE) expose = true;
        if (type == XCB_BUTTON_PRESS) {
          auto* e = reinterpret_cast<xcb_button_press_event_t*>(event);
          if (e->detail == 1)
            click(e->event_x/scale,e->event_y/scale,e->state & XCB_MOD_MASK_SHIFT,e->state & XCB_MOD_MASK_CONTROL);
        }
        std::free(event);
        if (type == XCB_DESTROY_NOTIFY) return;
      }
      if (changed() || expose) {
        draw();
        present(expose);
        expose = false;
      }
      // Paused editors wake only for window events or teardown. The eco
      // demo has a known next frame, so it needs no 60 Hz polling either.
      int timeout = -1;
      if (running && demo && !smooth)
        timeout = std::max(0LL, (lastStep+1)*250 - millis());
      else if (running)
        timeout = std::max(0, int(std::chrono::ceil<std::chrono::milliseconds>(next - bvui::Clock::now()).count()));
      if (xcb_connection_has_error(connection)) break;
      if (poll(fds,2,timeout) > 0 && fds[1].revents) break;
    }
  }

public:
  PixelWindow(bv::Input& stream, bv::Settings& config) : PixelView(stream,config) {}
  ~PixelWindow() {
    if (worker.joinable()) {
      while (eventfd_write(shutdownFd,1) < 0 && errno == EINTR) {}
      worker.join();
    }
    if (shutdownFd >= 0) close(shutdownFd);
    if (connection) xcb_disconnect(connection);
  }

  xcb_window_t attach(xcb_window_t parent) {
    if (!parent) return 0;
    connection = xcb_connect(nullptr,nullptr);
    if (xcb_connection_has_error(connection)) return 0;
    auto* geom = xcb_get_geometry_reply(connection,xcb_get_geometry(connection,parent),nullptr);
    if (!geom) return 0;
    depth = geom->depth;
    std::free(geom);
    if (depth != 24 && depth != 32) return 0;
    int top = 0;
#ifdef APP_API
    if (auto* offset = std::getenv("IPLUG2_MENU_OFFSET")) top = std::atoi(offset);
#endif
    child = xcb_generate_id(connection);
    const uint32_t attributes[]{0, XCB_EVENT_MASK_EXPOSURE | XCB_EVENT_MASK_BUTTON_PRESS |
                                    XCB_EVENT_MASK_STRUCTURE_NOTIFY};
    auto create = xcb_create_window_checked(connection, XCB_COPY_FROM_PARENT,child,parent,
        0,top,PLUG_WIDTH,PLUG_HEIGHT,0,XCB_WINDOW_CLASS_INPUT_OUTPUT,XCB_COPY_FROM_PARENT,
        XCB_CW_BACK_PIXEL|XCB_CW_EVENT_MASK,attributes);
    if (auto* error = xcb_request_check(connection,create)) {
      std::free(error);
      return 0;
    }
    gc = xcb_generate_id(connection);
    xcb_create_gc(connection,gc,child,0,nullptr);
    xcb_map_window(connection,child);
    xcb_flush(connection);
    shutdownFd = eventfd(0,EFD_CLOEXEC);
    if (shutdownFd < 0) return 0;
    try {
      worker = std::thread([this] { run(); });
    } catch (const std::system_error&) {
      return 0;
    }
    return child;
  }
};
