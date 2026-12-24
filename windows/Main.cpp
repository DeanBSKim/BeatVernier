#include "Capture.h"
#include "Diagnostics.h"
#include <windowsx.h>
#include <chrono>
#include <cwchar>
#include "ui/Editor.h"
#include "ui/PixelView.h"

namespace {
constexpr wchar_t title[] = L"BeatVernier 0.3.1 - Windows Test";
constexpr DWORD style = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
enum Command { Logs=1, Mark, Refresh, Small, Large, Default=100 };
constexpr UINT timer = 1;

class App final : private bvui::PixelView {
  HWND window{};
  HMENU menu = CreateMenu(), sources = CreatePopupMenu();
  int scale = 1;
  win::Diagnostics& log;
  win::Capture capture;
  std::vector<win::Endpoint> endpoints;
  unsigned selected = Default, hits = 0, scored = 0;
  double sum = 0;
  bool startedLive = false, formatLogged = false, warned = false;
  int maxMeter = 0, intervalPeak = 0;
  ULONGLONG nextReport = 0;
  unsigned marks = 0;
  struct Bitmap {
    BITMAPINFOHEADER header{};
    RGBQUAD colors[256]{};
  } image;

  void onHit(const bv::Hit& h) override {
    log.hit(take,++hits,h,capture.format.hz,settings);
    if (!h.reference) { ++scored; sum += h.deltaMs; }
  }

  void refresh() {
    while (GetMenuItemCount(sources)>0) DeleteMenu(sources,0,MF_BYPOSITION);
    selected = Default;
    auto status = win::devices(endpoints);
    log.event("enumerate devices=%u hr=0x%08lX",unsigned(endpoints.size()),DWORD(status));
    AppendMenuW(sources,MF_STRING|MF_CHECKED,Default,L"Windows default");
    for (size_t i=0;i<endpoints.size();++i) {
      std::wstring label;
      for (wchar_t c : endpoints[i].label) {
        if (c==L'&') label+=c;
        label+=c;
      }
      AppendMenuW(sources,MF_STRING,Default+1+i,label.c_str());
    }
    AppendMenuW(sources,MF_SEPARATOR,0,nullptr);
    AppendMenuW(sources,MF_STRING,Refresh,L"Refresh inputs");
  }

  void beginCapture() {
    hits = scored = 0;
    sum = 0;
    maxMeter = intervalPeak = 0;
    nextReport = GetTickCount64()+1000;
    startedLive = true;
    formatLogged = false;
    log.event("start take=%u mode=%s input_index=%u bpm=%d grid=1/%d gate_db=%d offset_ms=%.1f",
              take,calibrating?"calibration":settings.mode==bv::Mode::First?"first":"internal",
              selected-Default,settings.bpm,4*settings.division,settings.gateDb,
              settings.mode==bv::Mode::First?0.:settings.offset/10.);
    EnableMenuItem(menu,0,MF_BYPOSITION|MF_GRAYED);
    DrawMenuBar(window);
    capture.start(selected==Default ? L"" : endpoints[selected-Default-1].id);
  }

  void writeFormat() {
    if (!formatLogged && capture.online.load()) {
      const auto& f = capture.format;
      log.event("stream hz=%u channels=%u format=%s%u buffer_frames=%u period_ms=%.3f latency_ms=%.3f",
                f.hz,f.channels,f.floating?"float":"pcm",f.bits,f.buffer,f.period/10000.,f.latency/10000.);
      formatLogged = true;
    }
  }

  void stopCapture(const char* reason) {
    if (!startedLive) return;
    capture.stop();
    writeFormat();
    input.stop();
    collect();
    auto status = input.display(take);
    if (calibrating) {
      const char* result = status.state==bv::State::Measured?"measured":
        status.state==bv::State::Unstable?"unstable":status.state==bv::State::Stereo?"mono":"cancelled";
      log.event("calibration result=%s pairs=%u measured_ms=%.1f",result,status.phase,status.value/10.);
    }
    log.event("end take=%u reason=%s hits=%u scored=%u mean_ms=%.4f peak_meter=%d/15 overflow=%d "
              "packets=%llu frames=%llu silent_frames=%llu max_packet=%u stage=%s hr=0x%08lX",
              take,reason,hits,scored,scored?sum/scored:0.,maxMeter,int(overflow),
              capture.packets,capture.frames,capture.silentFrames,capture.maxPacket,
              capture.stage,DWORD(capture.result));
    startedLive = false;
    EnableMenuItem(menu,0,MF_BYPOSITION|MF_ENABLED);
    DrawMenuBar(window);
  }

  void tick() {
    if (startedLive) writeFormat();
    if (changed()) {
      draw();
      InvalidateRect(window,nullptr,FALSE);
    }
    if (startedLive) {
      maxMeter = std::max(maxMeter,meter);
      intervalPeak = std::max(intervalPeak,meter);
      if (GetTickCount64()>=nextReport) {
        log.event("status take=%u frames=%llu hits=%u peak_meter=%d/15 no_stream=%d overflow=%d",
                  take,capture.latestFrame.load(),hits,intervalPeak,int(noStream),int(overflow));
        nextReport = GetTickCount64()+1000;
        intervalPeak = 0;
      }
      if (!running) stopCapture("complete");
      else if (capture.finished.load()) {
        const bool visual = !capture.online.load() && settings.mode == bv::Mode::Internal && !calibrating;
        stopCapture("input_error");
        if (visual) {
          noStream = true;
          log.event("visual_only take=%u",take);
        } else {
          running = calibrating = false;
          meter = 0;
        }
        dirty = true;
        wchar_t message[512];
        std::swprintf(message,512,L"Input error 0x%08lX (%hs).\n%ls\n\nCheck Input and Windows microphone permissions. "
                     L"Use Open logs to view details.",DWORD(capture.result),capture.stage,
                     visual?L"Continuing in visual-only mode.":L"Capture stopped. Check the input device and restart the take.");
        MessageBoxW(window,message,title,MB_ICONWARNING);
      }
    }
    if (log.failed && !warned) {
      warned = true;
      MessageBoxW(window,L"Log write failed. Check disk space and permissions.",title,MB_ICONERROR);
    }
  }

  void press(int x, int y) {
    const bool stop = running && !demo && (bvui::button.Contains(x,y) ||
                       (bvui::source.Contains(x,y) && x>=bvui::source.MW()));
    if (stop) stopCapture("user");
    const bool wasLive = !demo && running, wasDemo = demo, moving = running;
    click(float(x),float(y),GetKeyState(VK_SHIFT)<0,GetKeyState(VK_CONTROL)<0);
    if (!wasLive && !demo && running) beginCapture();
    if (wasDemo!=demo || (demo && (moving!=running || bvui::mode.Contains(x,y))))
      log.event("view=%s running=%d smooth=%d",demo?"demo":"live",int(running),int(smooth));
    tick();
  }

  void paint() {
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(window,&ps);
    SetStretchBltMode(dc,COLORONCOLOR);
    StretchDIBits(dc,0,0,pixel::width*scale,pixel::height*scale,0,0,pixel::width,pixel::height,
                  canvas.pixels.data(),reinterpret_cast<BITMAPINFO*>(&image),DIB_RGB_COLORS,SRCCOPY);
    EndPaint(window,&ps);
  }

  void resize(int factor) {
    scale = factor;
    RECT bounds{0,0,pixel::width*scale,pixel::height*scale};
    AdjustWindowRect(&bounds,style,TRUE);
    const int w = bounds.right-bounds.left, h = bounds.bottom-bounds.top;
    RECT area{};
    SystemParametersInfoW(SPI_GETWORKAREA,0,&area,0);
    SetWindowPos(window,nullptr,std::max(0,int(area.right-w)/2),std::max(0,int(area.bottom-h)/2),
                 w,h,SWP_NOZORDER);
    InvalidateRect(window,nullptr,FALSE);
    log.event("scale=%d",scale);
  }

  void command(unsigned cmd) {
    if (cmd==Logs) {
      log.event("open_logs");
      if (reinterpret_cast<INT_PTR>(ShellExecuteW(window,L"open",log.folder.c_str(),nullptr,nullptr,SW_SHOW))<=32)
        MessageBoxW(window,log.folder.c_str(),L"Log location",MB_OK);
    } else if (cmd==Mark) {
      log.event("MARK id=%u frame=%llu view=%s take=%u running=%d hits=%u meter=%d/15 no_stream=%d overflow=%d",
                ++marks,startedLive?capture.latestFrame.load():0,
                demo?"demo":"live",demo?0:take,int(running),demo?0:hits,meter,int(noStream),int(overflow));
      wchar_t label[80];
      std::swprintf(label,80,L"BeatVernier - Marker %u saved (F8)",marks);
      SetWindowTextW(window,label);
      SetTimer(window,2,1200,nullptr);
    } else if (cmd==Small || cmd==Large) resize(cmd==Small?1:2);
    else if (!startedLive && cmd==Refresh) refresh();
    else if (!startedLive && cmd>=Default && cmd-Default<=endpoints.size()) {
      selected = cmd;
      CheckMenuRadioItem(sources,Default,Default+UINT(endpoints.size()),selected,MF_BYCOMMAND);
      log.event("selected input_index=%u",selected-Default);
    }
  }

  static LRESULT CALLBACK dispatch(HWND hwnd, UINT msg, WPARAM w, LPARAM l) {
    auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if (msg==WM_NCCREATE) {
      app = static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
      app->window = hwnd;
      SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(app));
    }
    if (!app) return DefWindowProcW(hwnd,msg,w,l);
    switch (msg) {
      case WM_PAINT: app->paint(); return 0;
      case WM_TIMER:
        if (w==timer) app->tick();
        else { KillTimer(hwnd,2); SetWindowTextW(hwnd,title); }
        return 0;
      case WM_LBUTTONDOWN:
        app->press(GET_X_LPARAM(l)/app->scale,GET_Y_LPARAM(l)/app->scale);
        return 0;
      case WM_COMMAND: app->command(LOWORD(w)); return 0;
      case WM_KEYDOWN:
        if (!(l & (1L<<30))) {
          if (w==VK_F8) app->command(Mark);
          if (w==VK_F9) app->command(Logs);
          if (w==VK_SPACE) app->press(bvui::button.MW(),bvui::button.MH());
        }
        return 0;
      case WM_DESTROY:
        app->stopCapture("close");
        app->log.event("shutdown");
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd,msg,w,l);
  }

public:
  App(bv::Input& stream,bv::Settings& config,win::Diagnostics& diagnostics)
    : PixelView(stream,config), log(diagnostics), capture(stream) {}

  int run(HINSTANCE instance) {
    WNDCLASSW cls{};
    cls.lpfnWndProc = dispatch;
    cls.hInstance = instance;
    cls.hCursor = LoadCursorW(nullptr,IDC_ARROW);
    cls.lpszClassName = L"BeatVernierWin";
    if (!RegisterClassW(&cls)) return 3;
    image.header.biSize = sizeof(BITMAPINFOHEADER);
    image.header.biWidth = pixel::width;
    image.header.biHeight = -pixel::height;
    image.header.biPlanes = 1;
    image.header.biBitCount = 8;
    image.header.biClrUsed = UINT(pixel::palette.size());
    for (size_t i=0; i<pixel::palette.size(); ++i) {
      auto c = pixel::palette[i];
      image.colors[i] = {BYTE(c),BYTE(c>>8),BYTE(c>>16),0};
    }
    refresh();
    AppendMenuW(menu,MF_POPUP,UINT_PTR(sources),L"&Input");
    AppendMenuW(menu,MF_STRING,Small,L"1x");
    AppendMenuW(menu,MF_STRING,Large,L"2x");
    AppendMenuW(menu,MF_STRING,Mark,L"Mark (F8)");
    AppendMenuW(menu,MF_STRING,Logs,L"Open logs (F9)");
    if (!CreateWindowW(cls.lpszClassName,title,style,CW_USEDEFAULT,CW_USEDEFAULT,
                       640,360,nullptr,menu,instance,this)) return 4;
    RECT area{};
    SystemParametersInfoW(SPI_GETWORKAREA,0,&area,0);
    resize(area.right>=1310 && area.bottom>=810?2:1);
    tick();
    ShowWindow(window,SW_SHOWNORMAL);
    SetTimer(window,timer,16,nullptr);
    MSG msg{};
    while (GetMessageW(&msg,nullptr,0,0)>0) {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
    return 0;
  }
};
} // namespace

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR args,int) {
  SetProcessDPIAware();
  win::Diagnostics log;
  if (!log.open()) {
    MessageBoxW(nullptr,L"Cannot write to %LOCALAPPDATA%\\BeatVernier\\Logs.",title,MB_ICONERROR);
    return 1;
  }
  bool checkOnly = !std::wcscmp(args,L"--self-test");
  if (!win::selfTest(log,checkOnly)) {
    if (!checkOnly) MessageBoxW(nullptr,log.folder.c_str(),L"Self-test failed. See session.log",MB_ICONERROR);
    return 2;
  }
  if (checkOnly) return 0;
  const HRESULT hr = CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
  log.event("COM hr=0x%08lX",DWORD(hr));
  bv::Input input;
  bv::Settings settings;
  auto app = std::make_unique<App>(input,settings,log);
  int result = app->run(instance);
  if (result) log.event("window_error code=%d win32=%lu",result,GetLastError());
  app.reset();
  if (SUCCEEDED(hr)) CoUninitialize();
  return result;
}
