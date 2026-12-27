#include "Capture.h"
#include "Bitmap.h"
#include "AudioChoice.h"
#include "Diagnostics.h"
#include <windowsx.h>
#include <chrono>
#include <cwchar>
#include "ui/Editor.h"
#include "ui/PixelView.h"

namespace {
constexpr wchar_t title[] = L"BeatVernier 0.5.1";
constexpr DWORD style = WS_OVERLAPPEDWINDOW;
enum Command { Logs=1, Mark, Refresh, Small, Large, RefreshOutput, LowLatency, Fullscreen,
               Monitor=10, Click=20, Buffer=30, Panel=40, Scan=41, Default=100, OutputDefault=400, Driver=700, Route=1000 };
constexpr UINT timer = 1;

class App final : private bvui::PixelView {
  HWND window{};
  HMENU menu = CreateMenu(), sources = CreatePopupMenu();
  HMENU sinks = CreatePopupMenu(), monitoring = CreatePopupMenu(), clicks = CreatePopupMenu();
  HMENU drivers = CreatePopupMenu();
  std::vector<win::asio::Device> asio;
  unsigned backend=Driver;
  static constexpr auto& samples=win::AudioChoice::buffers;
  bool rememberRoute=false;
  bool lowLatency = true;
  bool fullscreen = false;
  WINDOWPLACEMENT savedPlacement{};
  int scale = 1;
  win::Diagnostics& log;
  win::Capture capture;
  std::vector<win::Endpoint> endpoints, outputs;
  unsigned output = OutputDefault, monitor = 0;
  unsigned selected = Default, hits = 0, scored = 0;
  double sum = 0;
  bool startedLive = false, formatLogged = false, warned = false;
  int maxMeter = 0, intervalPeak = 0;
  ULONGLONG nextReport = 0;
  unsigned marks = 0;
  win::Bitmap image;

  void syncUiState() {
    isStandalone = true;
    isFullscreen = fullscreen;
    uiScale = scale;
    monitorMask = monitor;
    usingAsio = (backend != Driver);
    char pill[24]{};
    if (usingAsio) {
      if (samples[bufferChoice]) std::snprintf(pill, sizeof pill, "ASIO %u", samples[bufferChoice]);
      else std::snprintf(pill, sizeof pill, "ASIO");
    } else {
      std::snprintf(pill, sizeof pill, "WASAPI");
    }
    setStatusText(pill);
  }

  void restartLiveIfRunning() {
    if (startedLive && !calibrating) {
      stopCapture("live_update");
      take = input.start(settings, false);
      referenced = false;
      started = bvui::Clock::now();
      beginCapture();
    }
  }

  void onHit(const bv::Hit& h) override {
    log.hit(take,++hits,h,capture.format.hz,settings);
    if (!h.reference) { ++scored; sum += h.deltaMs; }
  }

  void onLiveChange(bool audioRestartNeeded) override {
    if (settings.mic) monitor = 0;
    if (settings.mode != bv::Mode::Internal) clickLevel = 0;
    syncUiState();
    if (audioRestartNeeded) restartLiveIfRunning();
  }

  void onCycleClick() override {
    clickLevel = (clickLevel + 1) % 4;
    if (clickLevel && settings.mode != bv::Mode::Internal) {
      settings.mode = bv::Mode::Internal;
      resetResults();
    }
    syncUiState();
    soundMenu();
    restartLiveIfRunning();
  }

  void onSelectMonitor(unsigned mask) override {
    if (mask != 0 && settings.mic) {
      MessageBoxW(window,L"Select DI to monitor your bass.\n"
                         L"Use headphones and start at low volume to avoid feedback.",
                  title,MB_ICONINFORMATION);
      return;
    }
    monitor = mask;
    syncUiState();
    soundMenu();
    restartLiveIfRunning();
  }

  void onCycleDriver() override {
    if (asio.empty()) {
      MessageBoxW(window,L"No 64-bit ASIO driver installed.",title,MB_ICONINFORMATION);
      return;
    }
    const bool wasLive = startedLive && !calibrating;
    if (wasLive) stopCapture("live_update");
    const unsigned next = (backend == Driver) ? (Driver + 1) : Driver;
    selectDriver(next, next != Driver ? monitor : 0);
    if (wasLive) {
      take = input.start(settings, false);
      referenced = false;
      started = bvui::Clock::now();
      beginCapture();
    }
  }

  void onSelectBuffer(unsigned idx) override {
    if (idx >= 5) return;
    bufferChoice = idx;
    syncUiState();
    soundMenu();
    if (backend != Driver) restartLiveIfRunning();
  }

  void onToggleFullscreen() override { toggleFullscreen(); }
  void onSelectScale(int factor) override {
    if (fullscreen) toggleFullscreen();
    resize(factor);
  }
  void onMark() override { command(Mark); }
  void onOpenLogs() override { command(Logs); }
  void onLangChanged() override {
    win::saveLang(log.audioPath, lang == bvui::Lang::Ko);
    dirty = true;
  }

  void toggleFullscreen() {
    if (!window) return;
    if (!fullscreen) {
      savedPlacement.length = sizeof(savedPlacement);
      GetWindowPlacement(window, &savedPlacement);
      SetMenu(window, nullptr);
      SetWindowLongPtrW(window, GWL_STYLE, WS_POPUP | WS_VISIBLE);
      MONITORINFO mi{};
      mi.cbSize = sizeof(mi);
      if (GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &mi)) {
        const auto& r = mi.rcMonitor;
        SetWindowPos(window, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top,
                     SWP_FRAMECHANGED | SWP_NOOWNERZORDER);
      }
      fullscreen = true;
    } else {
      SetWindowLongPtrW(window, GWL_STYLE, style | WS_VISIBLE);
      SetMenu(window, menu);
      SetWindowPlacement(window, &savedPlacement);
      SetWindowPos(window, nullptr, 0, 0, 0, 0,
                   SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
      DrawMenuBar(window);
      fullscreen = false;
    }
    syncUiState();
    InvalidateRect(window, nullptr, FALSE);
    log.event("fullscreen=%d", int(fullscreen));
  }

  void refresh(bool playback) {
    HMENU devices = playback ? sinks : sources;
    auto& list = playback ? outputs : endpoints;
    auto& choice = playback ? output : selected;
    const unsigned base = playback ? OutputDefault : Default;
    while (GetMenuItemCount(devices)>0) DeleteMenu(devices,0,MF_BYPOSITION);
    choice = base;
    auto status = win::devices(list,playback ? eRender : eCapture);
    log.event("enumerate flow=%s devices=%u hr=0x%08lX",playback?"out":"in",unsigned(list.size()),DWORD(status));
    AppendMenuW(devices,MF_STRING|MF_CHECKED,base,L"Windows default");
    for (size_t i=0;i<list.size();++i) {
      std::wstring label;
      for (wchar_t c : list[i].label) {
        if (c==L'&') label+=c;
        label+=c;
      }
      AppendMenuW(devices,MF_STRING,base+1+i,label.c_str());
    }
    AppendMenuW(devices,MF_SEPARATOR,0,nullptr);
    AppendMenuW(devices,MF_STRING,playback?RefreshOutput:Refresh,playback?L"Refresh outputs":L"Refresh inputs");
  }

  std::wstring driverLabel(unsigned i) const {
    std::wstring label=L"ASIO / ";
    for (auto c:asio[i].name) {
      if (c==L'&') label+=c;
      label+=c;
    }
    return label;
  }

  void buildMonitorMenu() {
    while (GetMenuItemCount(monitoring)>0) DeleteMenu(monitoring,0,MF_BYPOSITION);
    AppendMenuW(monitoring,MF_STRING,Monitor,L"Off");
    constexpr const wchar_t* channels[]{L"Input 1",L"Input 2",L"Inputs 1 + 2"};
    for (unsigned ch=0;ch<3;++ch) {
      if (backend==Driver && !asio.empty()) {
        HMENU routes=CreatePopupMenu();
        for (unsigned i=0;i<asio.size();++i)
          AppendMenuW(routes,MF_STRING,Route+3*i+ch,driverLabel(i).c_str());
        AppendMenuW(routes,MF_SEPARATOR,0,nullptr);
        AppendMenuW(routes,MF_STRING,Monitor+1+ch,L"WASAPI shared (more delay)");
        AppendMenuW(monitoring,MF_POPUP,UINT_PTR(routes),channels[ch]);
      } else AppendMenuW(monitoring,MF_STRING,Monitor+1+ch,channels[ch]);
    }
    AppendMenuW(monitoring,MF_SEPARATOR,0,nullptr);
    if (backend==Driver)
      AppendMenuW(monitoring,MF_STRING,LowLatency,L"WASAPI: request shorter period");
    AppendMenuW(monitoring,MF_GRAYED,0,L"DI only / use headphones");
  }

  void selectDriver(unsigned cmd,unsigned channel=0) {
    backend=cmd;
    monitor=channel;
    rememberRoute=false;
    asioDelayTenths=-1;
    if (backend!=Driver) settings.selectMic(false);
    else if (!win::AudioChoice{}.save(log.audioPath,asio)) log.event("audio_settings clear_failed");
    buildMonitorMenu();
    syncUiState();
    resetResults();
    soundMenu();
  }

  void scan() {
    while (GetMenuItemCount(drivers)>0) DeleteMenu(drivers,0,MF_BYPOSITION);
    asio=win::asio::devices();
    const auto saved=win::AudioChoice::load(log.audioPath,asio);
    backend=Driver+saved.device;
    bufferChoice=saved.buffer;
    monitor=0;
    asioDelayTenths=-1;
    if (saved.device) settings.selectMic(false);
    buildMonitorMenu();
    syncUiState();
    log.event("asio_enumerate devices=%u restored_index=%u",unsigned(asio.size()),saved.device);
    AppendMenuW(drivers,MF_STRING,Driver,L"Windows shared (WASAPI)");
    for (unsigned i=0;i<asio.size();++i) {
      auto label=driverLabel(i);
      AppendMenuW(drivers,MF_STRING,Driver+i+1,label.c_str());
    }
    if (asio.empty()) AppendMenuW(drivers,MF_GRAYED,0,L"No 64-bit ASIO driver installed");
    AppendMenuW(drivers,MF_STRING,Scan,L"Refresh drivers");
    AppendMenuW(drivers,MF_SEPARATOR,0,nullptr);
    AppendMenuW(drivers,MF_STRING,Panel,L"ASIO control panel...");
    for (unsigned i=0;i<5;++i) {
      auto label=i ? std::to_wstring(samples[i])+L" samples" : std::wstring(L"Driver default");
      AppendMenuW(drivers,MF_STRING,Buffer+i,label.c_str());
    }
  }

  void soundMenu() {
    if (audibleClick != (clickLevel != 0)) {
      audibleClick = clickLevel != 0;
      dirty = true;
    }
    static constexpr const wchar_t* labels[]{L"&Monitor Off",L"&Monitor 1",L"&Monitor 2",L"&Monitor 1+2"};
    static constexpr const wchar_t* levels[]{L"&Click Off",L"&Click Low",L"&Click Mid",L"&Click High"};
    ModifyMenuW(menu,2,MF_BYPOSITION|MF_POPUP,UINT_PTR(monitoring),labels[monitor]);
    ModifyMenuW(menu,3,MF_BYPOSITION|MF_POPUP,UINT_PTR(clicks),levels[clickLevel]);
    CheckMenuRadioItem(monitoring,0,3,monitor,MF_BYPOSITION);
    CheckMenuRadioItem(clicks,Click,Click+3,Click+clickLevel,MF_BYCOMMAND);
    CheckMenuItem(monitoring,LowLatency,MF_BYCOMMAND|(lowLatency?MF_CHECKED:MF_UNCHECKED));
    const bool native=backend!=Driver;
    CheckMenuRadioItem(drivers,Driver,Driver+unsigned(asio.size()),backend,MF_BYCOMMAND);
    CheckMenuRadioItem(drivers,Buffer,Buffer+4,Buffer+bufferChoice,MF_BYCOMMAND);
    ModifyMenuW(menu,4,MF_BYPOSITION|MF_POPUP,UINT_PTR(drivers),native?L"&ASIO":L"&Driver");
    for (unsigned i=0;i<5;++i) {
      EnableMenuItem(drivers,Buffer+i,MF_BYCOMMAND|(native?MF_ENABLED:MF_GRAYED));
      const bool disabled = (i<2 ? (startedLive || native) : (demo || calibrating));
      EnableMenuItem(menu,i,MF_BYPOSITION|(disabled?MF_GRAYED:MF_ENABLED));
    }
    EnableMenuItem(drivers,Panel,MF_BYCOMMAND|((native && !startedLive)?MF_ENABLED:MF_GRAYED));
    if (window && !fullscreen) {
      DrawMenuBar(window);
      if (!startedLive) updateTitle();
    }
  }

  void beginCapture() {
    hits = scored = 0;
    sum = 0;
    maxMeter = intervalPeak = 0;
    nextReport = GetTickCount64()+1000;
    startedLive = true;
    rememberRoute=backend!=Driver && monitor && !calibrating;
    formatLogged = false;
    log.event("start take=%u mode=%s input_index=%u bpm=%d grid=1/%d gate_db=%d offset_ms=%.1f profile=%s",
              take,calibrating?(measuringNoise?"noise":"calibration"):settings.mode==bv::Mode::First?"first":"internal",
              selected-Default,settings.bpm,4*settings.division,settings.gateDb,
              settings.mode==bv::Mode::First?0.:settings.offset/10.,settings.mic?"mic":"di");
    soundMenu();
    constexpr float gains[]{0.f,.04f,.10f,.20f};
    const bv::Playback sound = calibrating ? bv::Playback{} :
      bv::Playback{settings.mic ? 0u : monitor,gains[clickLevel],settings.bpm,lowLatency};
    if (backend!=Driver)
      log.event("playback take=%u monitor_mask=%u click_level=%u",take,sound.monitor,calibrating?0u:clickLevel);
    else log.event("playback take=%u output_index=%u monitor_mask=%u click_level=%u low_latency=%d",
              take,output-OutputDefault,sound.monitor,calibrating?0u:clickLevel,int(sound.monitor && sound.lowLatency));
    log.event("driver take=%u api=%s index=%u requested_frames=%u", take,
              backend==Driver?"WASAPI":"ASIO",backend-Driver,backend==Driver?0:samples[bufferChoice]);
    capture.start(selected==Default ? L"" : endpoints[selected-Default-1].id,
                  output==OutputDefault ? L"" : outputs[output-OutputDefault-1].id,sound,window,
                  backend==Driver?nullptr:&asio[backend-Driver-1],samples[bufferChoice]);
  }

  void updateTitle() {
    const bool live=startedLive && capture.online.load();
    wchar_t label[512]{};
    if (backend==Driver) {
      const auto* hint=asio.empty()?L"":L"  |  ASIO available in Setup";
      if (live)
        std::swprintf(label,512,L"%ls  |  WASAPI shared  |  %.2f ms input period%ls",
                      title,capture.format.period/10000.,hint);
      else std::swprintf(label,512,L"%ls  |  WASAPI shared%ls",title,hint);
    } else {
      const auto& d=capture.direct;
      const auto* name=asio[backend-Driver-1].name.c_str();
      wchar_t delay[96]{};
      if (live && d.outs && d.inputDelay>=0 && d.outputDelay>=0)
        std::swprintf(delay,96,L"  |  Driver IN %.2f / OUT %.2f ms",
                      1000.*d.inputDelay/d.hz,1000.*d.outputDelay/d.hz);
      if (live)
        std::swprintf(label,512,L"%ls  |  ASIO  |  %u Hz / %u samples%ls  |  %ls",
                      title,d.hz,d.frames,delay,name);
      else std::swprintf(label,512,L"%ls  |  ASIO  |  %ls",title,name);
    }
    SetWindowTextW(window,label);
  }

  void writeFormat() {
    if (!formatLogged && capture.online.load()) {
      const auto& f = capture.format;
      log.event("stream hz=%u channels=%u format=%s%u buffer_frames=%u period_ms=%.3f latency_ms=%.3f",
                f.hz,f.channels,f.floating?"float":"pcm",f.bits,f.buffer,f.period/10000.,f.latency/10000.);
      const auto& sink = capture.outputFormat;
      if (sink.hz)
        log.event("output hz=%u channels=%u buffer_frames=%u period_ms=%.3f latency_ms=%.3f",
                  sink.hz,sink.channels,sink.buffer,sink.period/10000.,sink.latency/10000.);
      updateTitle();
      if (capture.usingAsio) {
        auto& d=capture.direct;
        log.event("asio actual_frames=%u preferred_frames=%ld input_latency_frames=%ld "
                  "output_latency_frames=%ld output_ready=%d extra_queue_frames=0",
                  d.frames,d.preferred,d.inputDelay,d.outputDelay,int(d.early));
        if (d.outs && d.inputDelay>=0 && d.outputDelay>=0) {
          const double ioMs = 1000.*(double(d.inputDelay)+d.outputDelay)/d.hz;
          log.event("asio driver_reported_io_ms=%.3f", ioMs);
          asioDelayTenths = int(std::lround(ioMs * 10.0));
          dirty = true;
        }
      } else if (sink.hz && monitor)
        log.event("monitor input_period_hr=0x%08lX output_period_hr=0x%08lX target_frames=%u target_ms=%.3f mmcss=%d",
                  DWORD(f.shortPeriod),DWORD(sink.shortPeriod),sink.target,1000.*sink.target/sink.hz,int(capture.mmcss));
      formatLogged = true;
    }
  }

  void stopCapture(const char* reason) {
    if (!startedLive) return;
    capture.stop();
    writeFormat();
    input.stop();
    collect();
    if (capture.usingAsio)
      log.event("asio_end error=%ld reset=%ld overloads=%u",capture.direct.error,
                capture.direct.resetReason(),capture.direct.xruns());
    if (capture.outputFormat.hz)
      log.event("playback_end frames=%lld clicks=%lld monitor_starved=%u monitor_dropped=%u",
                (long long)capture.mixer.rendered(),(long long)capture.mixer.clicks(),
                capture.mixer.starved,capture.mixer.dropped);
    const auto& mix = capture.mixer;
    if (mix.blocks) {
      const double inMs = 1000./capture.format.hz, outMs = 1000./capture.outputFormat.hz;
      log.event("monitor_end trimmed_frames=%u fifo_after_avg_ms=%.3f fifo_after_max_ms=%.3f "
                "padding_before_avg_ms=%.3f padding_before_max_ms=%.3f",
                mix.trimmed,mix.queueSum*inMs/mix.blocks,mix.maxQueue*inMs,
                mix.paddingSum*outMs/mix.blocks,mix.maxPadding*outMs);
    }
    auto status = input.display(take);
    if (calibrating && measuringNoise) {
      if (!running && (status.state==bv::State::Measured || status.state==bv::State::Unstable)) {
        const char* result = status.state==bv::State::Measured?"applied":
          -status.value==bv::NoiseMeter::silent?"no_signal":"too_loud";
        log.event("noise take=%u result=%s floor_dbfs=%d gate_db=%d",take,result,-status.value,settings.gateDb);
      } else log.event("noise take=%u result=cancelled gate_db=%d",take,settings.gateDb);
    } else if (calibrating) {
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
    if (!fullscreen) updateTitle();
    soundMenu();
  }

  void tick() {
    if (startedLive) {
      capture.poll();
      writeFormat();
      if (rememberRoute && !capture.finished.load() && capture.latestFrame.load()>0) {
        rememberRoute=false;
        const win::AudioChoice route{backend-Driver,bufferChoice};
        if (!route.save(log.audioPath,asio)) log.event("audio_settings save_failed");
      }
    }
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
        const bool soundError = !std::strncmp(capture.stage,"output_",7);
        const bool missing = !std::strcmp(capture.stage,"input_2_missing");
        const bool visual = !capture.usingAsio && !soundError && !missing && !capture.online.load() && settings.mode == bv::Mode::Internal && !calibrating;
        stopCapture("input_error");
        if (visual) {
          noStream = true;
          log.event("visual_only take=%u",take);
        } else {
          running = calibrating = false;
          meter = 0;
        }
        dirty = true;
        soundMenu();
        wchar_t message[512];
        if (capture.usingAsio && !missing) {
          std::swprintf(message,512,L"ASIO stopped (%hs, 0x%08lX, driver %ld).\n"
            L"Close other audio apps, check the device and restart. Try Driver default or Windows shared.",
            capture.stage,DWORD(capture.result),capture.direct.error);
          MessageBoxW(window,message,title,MB_ICONWARNING);
          return;
        }
        if (soundError || missing) {
          std::swprintf(message,512,L"Audio stopped (0x%08lX, %hs).\n%ls",DWORD(capture.result),capture.stage,
            missing ? L"Mono input. Select Monitor > Input 1." :
            L"Check Output or turn Monitor and Click off, then press Start.");
          MessageBoxW(window,message,title,MB_ICONWARNING);
          return;
        }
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
    const bool inOverlay = setupOpen || optionsOpen || reportOpen;
    const bool stopBtn = running && !demo && !inOverlay && bvui::button.Contains(x,y);
    const bool switchToDemo = running && !demo &&
      ((optionsOpen && bvui::optDemo.Contains(x,y)) ||
       (setupOpen && setupTab == 2 && bvui::toolDemoBtn.Contains(x,y)));
    if (stopBtn || switchToDemo) stopCapture("user");
    const bool wasLive = !demo && running, wasDemo = demo, moving = running;
    click(float(x),float(y),GetKeyState(VK_SHIFT)<0,GetKeyState(VK_CONTROL)<0);
    if (settings.mic) monitor = 0;
    if (settings.mode != bv::Mode::Internal) clickLevel = 0;
    syncUiState();
    if (!wasLive && !demo && running && !startedLive) beginCapture();
    else soundMenu();
    if (wasDemo!=demo || (demo && moving!=running))
      log.event("view=%s running=%d smooth=%d",demo?"demo":"live",int(running),int(smooth));
    tick();
  }

  void paint() { image.paint(window,canvas); }

  void resize(int factor) {
    scale = factor;
    RECT bounds{0,0,pixel::width*scale,pixel::height*scale};
    AdjustWindowRect(&bounds,style,TRUE);
    const int w = bounds.right-bounds.left, h = bounds.bottom-bounds.top;
    RECT area{};
    SystemParametersInfoW(SPI_GETWORKAREA,0,&area,0);
    SetWindowPos(window,nullptr,std::max(0,int(area.right-w)/2),std::max(0,int(area.bottom-h)/2),
                 w,h,SWP_NOZORDER);
    syncUiState();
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
      if (!fullscreen) {
        wchar_t label[80];
        std::swprintf(label,80,L"BeatVernier - Marker %u saved (F8)",marks);
        SetWindowTextW(window,label);
        SetTimer(window,2,1200,nullptr);
      }
    } else if (cmd==Fullscreen) toggleFullscreen();
    else if (cmd==Small || cmd==Large) {
      if (fullscreen) toggleFullscreen();
      resize(cmd==Small?1:2);
    } else if (cmd==Refresh || cmd==RefreshOutput) {
      if (!startedLive) refresh(cmd==RefreshOutput);
    } else if (cmd==Scan) {
      if (!startedLive) { scan(); resetResults(); soundMenu(); }
    } else if (cmd>=Route && (cmd-Route)/3<asio.size() && !demo && !calibrating && backend==Driver) {
      const bool wasLive = startedLive;
      if (wasLive) stopCapture("live_update");
      selectDriver(Driver+1+(cmd-Route)/3,1+(cmd-Route)%3);
      if (wasLive) {
        take = input.start(settings, false);
        referenced = false;
        started = bvui::Clock::now();
        beginCapture();
      }
    } else if (cmd>=Driver && cmd-Driver<=asio.size() && !demo && !calibrating) {
      const bool wasLive = startedLive;
      if (wasLive) stopCapture("live_update");
      selectDriver(cmd);
      if (wasLive) {
        take = input.start(settings, false);
        referenced = false;
        started = bvui::Clock::now();
        beginCapture();
      }
    } else if (cmd>=Buffer && cmd<Buffer+5) {
      onSelectBuffer(cmd-Buffer);
    } else if (cmd==Panel && backend!=Driver && !startedLive) {
      win::asio::Instance instance;
      if (FAILED(win::asio::connect(asio[backend-Driver-1],window,instance)) || instance->panel()!=0)
        MessageBoxW(window,L"Cannot open ASIO panel. Try the manufacturer's settings app.",title,MB_ICONWARNING);
    } else if (cmd==LowLatency && !demo && !calibrating) {
      lowLatency = !lowLatency;
      soundMenu();
      restartLiveIfRunning();
    } else if (cmd>=Monitor && cmd<=Monitor+3 && !demo && !calibrating) {
      onSelectMonitor(cmd-Monitor);
    } else if (cmd>=Click && cmd<=Click+3 && !demo && !calibrating) {
      clickLevel = cmd-Click;
      if (clickLevel && settings.mode!=bv::Mode::Internal) {
        settings.mode = bv::Mode::Internal;
        resetResults();
      }
      soundMenu();
      restartLiveIfRunning();
      tick();
    } else if (cmd>=OutputDefault && cmd-OutputDefault<=outputs.size() && !startedLive) {
      output = cmd;
      CheckMenuRadioItem(sinks,OutputDefault,OutputDefault+UINT(outputs.size()),output,MF_BYCOMMAND);
      log.event("selected output_index=%u",output-OutputDefault);
    } else if (cmd>=Default && cmd-Default<=endpoints.size() && !startedLive) {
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
      case WM_ERASEBKGND: return 1;
      case WM_SIZE: InvalidateRect(hwnd,nullptr,FALSE); return 0;
      case WM_GETMINMAXINFO: {
        if (!app->fullscreen) {
          RECT r{0,0,pixel::width,pixel::height};
          AdjustWindowRect(&r,style,TRUE);
          auto* info = reinterpret_cast<MINMAXINFO*>(l);
          info->ptMinTrackSize.x = r.right-r.left;
          info->ptMinTrackSize.y = r.bottom-r.top;
        }
        return 0;
      }
      case WM_TIMER:
        if (w==timer) app->tick();
        else { KillTimer(hwnd,2); if (!app->fullscreen) app->updateTitle(); }
        return 0;
      case WM_LBUTTONDOWN: {
        int cx=0, cy=0;
        if (win::Bitmap::toCanvas(hwnd,GET_X_LPARAM(l),GET_Y_LPARAM(l),cx,cy))
          app->press(cx,cy);
        return 0;
      }
      case WM_COMMAND: app->command(LOWORD(w)); return 0;
      case WM_KEYDOWN:
        if (!(l & (1L<<30))) {
          if (w==VK_F8) app->command(Mark);
          else if (w==VK_F9) app->command(Logs);
          else if (w==VK_F11) app->toggleFullscreen();
          else if (w==VK_ESCAPE) {
            if (app->closeOverlays()) app->tick();
            else if (app->fullscreen) app->toggleFullscreen();
          } else if (w==VK_SPACE) {
            app->setupOpen = app->optionsOpen = app->reportOpen = false;
            app->press(bvui::button.MW(),bvui::button.MH());
          }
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
    const int savedLang = win::loadLang(log.audioPath);
    if (savedLang >= 0) lang = savedLang ? bvui::Lang::Ko : bvui::Lang::En;
    else lang = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_KOREAN ? bvui::Lang::Ko : bvui::Lang::En;

    WNDCLASSW cls{};
    cls.lpfnWndProc = dispatch;
    cls.hInstance = instance;
    cls.hCursor = LoadCursorW(nullptr,IDC_ARROW);
    cls.lpszClassName = L"BeatVernierWin";
    if (!RegisterClassW(&cls)) return 3;
    refresh(false);
    refresh(true);
    AppendMenuW(clicks,MF_STRING,Click,L"Off");
    AppendMenuW(clicks,MF_STRING,Click+1,L"Low");
    AppendMenuW(clicks,MF_STRING,Click+2,L"Medium");
    AppendMenuW(clicks,MF_STRING,Click+3,L"High");
    AppendMenuW(clicks,MF_SEPARATOR,0,nullptr);
    AppendMenuW(clicks,MF_GRAYED,0,L"Click uses Internal tempo");
    AppendMenuW(menu,MF_POPUP,UINT_PTR(sources),L"&Input");
    AppendMenuW(menu,MF_POPUP,UINT_PTR(sinks),L"&Output");
    AppendMenuW(menu,MF_POPUP,UINT_PTR(monitoring),L"Monitor");
    AppendMenuW(menu,MF_POPUP,UINT_PTR(clicks),L"Click");
    scan();
    AppendMenuW(menu,MF_POPUP,UINT_PTR(drivers),L"&Driver");
    soundMenu();
    AppendMenuW(menu,MF_STRING,Small,L"1x");
    AppendMenuW(menu,MF_STRING,Large,L"2x");
    AppendMenuW(menu,MF_STRING,Fullscreen,L"Full (F11)");
    AppendMenuW(menu,MF_STRING,Mark,L"Mark (F8)");
    AppendMenuW(menu,MF_STRING,Logs,L"Logs (F9)");
    if (!CreateWindowW(cls.lpszClassName,title,style,CW_USEDEFAULT,CW_USEDEFAULT,
                       640,360,nullptr,menu,instance,this)) return 4;
    RECT area{};
    SystemParametersInfoW(SPI_GETWORKAREA,0,&area,0);
    resize(area.right>=1310 && area.bottom>=810?2:1);
    updateTitle();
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
  settings.selectMic(true);
  auto app = std::make_unique<App>(input,settings,log);
  int result = app->run(instance);
  if (result) log.event("window_error code=%d win32=%lu",result,GetLastError());
  app.reset();
  if (SUCCEEDED(hr)) CoUninitialize();
  return result;
}
