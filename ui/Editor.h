#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#ifdef BV_PIXEL
#include "Strings.h"
#endif

// Both editors share all input, session and timing logic.
namespace bvui {
using Clock = std::chrono::steady_clock;
#ifdef BV_PIXEL
struct Box {
  int L, T, R, B;
  int W() const { return R-L; }
  int H() const { return B-T; }
  int MW() const { return (L+R)/2; }
  int MH() const { return (T+B)/2; }
  bool Contains(float x, float y) const { return x >= L && x < R && y >= T && y < B; }
};
constexpr int stepWidth = 28;

// Header (Viewing Area)
constexpr Box statusPill{180, 11, 266, 31};
constexpr Box langBtn{478, 9, 518, 33};
constexpr Box setupBtn{524, 9, 582, 33};
constexpr Box fullBtn{588, 9, 630, 33};

// Bottom 5 Controls (Interaction Area)
constexpr Box button{12, 313, 126, 347};
constexpr Box tempo{136, 313, 280, 347};
constexpr Box grid{290, 313, 398, 347};
constexpr Box clickBox{408, 313, 520, 347};
constexpr Box optionsBtn{530, 313, 628, 347};

// Options Popover (above optionsBtn)
constexpr Box popoverBox{438, 194, 628, 309};
constexpr Box optBlind{448, 204, 618, 234};
constexpr Box optReport{448, 238, 618, 268};
constexpr Box optDemo{448, 272, 618, 302};

// Collapsible 3-Tab Setup Drawer
constexpr Box drawerBox{244, 44, 634, 356};
constexpr Box drawerClose{600, 48, 628, 68};
constexpr Box tabAudio{245, 72, 374, 98};
constexpr Box tabSync{374, 72, 503, 98};
constexpr Box tabView{503, 72, 633, 98};

// Tab 0: Audio
constexpr Box inDi{256, 124, 435, 152};
constexpr Box inMic{443, 124, 622, 152};
constexpr Box monBtns[4]{
  {256, 174, 343, 202}, {349, 174, 436, 202},
  {442, 174, 529, 202}, {535, 174, 622, 202}
};
constexpr Box drvBtn{256, 224, 622, 252};
constexpr Box bufBtns[5]{
  {256, 274, 326, 302}, {332, 274, 399, 302}, {405, 274, 472, 302},
  {478, 274, 545, 302}, {551, 274, 622, 302}
};

// Tab 1: Gate & Sync
constexpr Box reference{256, 124, 622, 152};
constexpr Box gate{256, 174, 514, 202};
constexpr Box autoGate{522, 174, 622, 202};
constexpr Box delay{256, 224, 622, 252};
constexpr Box asioDelayBtn{256, 266, 435, 294};
constexpr Box measure{443, 266, 622, 294};

// Tab 2: View & Tools
constexpr Box langKoBtn{256, 124, 435, 152};
constexpr Box langEnBtn{443, 124, 622, 152};
constexpr Box sizeBtns[3]{
  {256, 174, 374, 202}, {380, 174, 498, 202}, {504, 174, 622, 202}
};
constexpr Box toolDemoBtn{256, 224, 622, 252};
constexpr Box toolMarkBtn{256, 262, 435, 290};
constexpr Box toolLogsBtn{443, 262, 622, 290};

// Summary Report Overlay
constexpr Box reportBox{76, 58, 564, 302};
constexpr Box reportClose{528, 64, 556, 84};
constexpr Box reportRetry{438, 266, 552, 294};
#else
using Box = IRECT;
constexpr int stepWidth = 40;
const IRECT mode{394, 352, 559, 398};
const IRECT button{584, 352, 728, 398};

const IRECT source{573, 16, 728, 55};
const IRECT tempo{32, 431, 214, 475};
const IRECT grid{230, 431, 337, 475};
const IRECT gate{353, 431, 527, 475};
const IRECT mic{547,431,607,475}, direct{607,431,655,475}, autoGate{660,431,728,475};
const IRECT reference{32, 497, 337, 541};
const IRECT delay{353, 497, 527, 541};
const IRECT measure{547, 497, 728, 541};
#endif
using bv::Mode;
using bv::State;
#ifdef APP_API
constexpr int options = 2;
#else
constexpr int options = 3;
#endif

class Editor
{
protected:
  bool dirty = true;
  Editor(bv::Input& stream, bv::Settings& config) : input(stream), settings(config) {}
  bv::Input& input;
  bv::Settings& settings;
  bv::Input::Display display{};
  bool calibrating = false, measuringNoise = false;
  unsigned beat = 0;
  Clock::time_point started{};

#ifdef BV_PIXEL
  Lang lang = Lang::En;
  bool setupOpen = false, optionsOpen = false, reportOpen = false, blindMode = false;
  int setupTab = 0; // 0=Audio, 1=Sync, 2=View
  bool isStandalone = false;
  bool isFullscreen = false;
  int uiScale = 1;
  unsigned clickLevel = 0, monitorMask = 0, bufferChoice = 2;
  bool usingAsio = false;
  int asioDelayTenths = -1;
  char statusText[24] = "READY";
  std::array<std::int64_t, 9> hitStep{};
  int totalCount = 0, totalGood = 0;
  double totalSum = 0, totalSumSq = 0;
  std::array<double, 4> beatSum{};
  std::array<int, 4> beatCount{};
#endif

  void resetSessionStats() {
#ifdef BV_PIXEL
    totalCount = totalGood = 0;
    totalSum = totalSumSq = 0;
    beatSum.fill(0);
    beatCount.fill(0);
    hitStep.fill(0);
#endif
  }

  void begin(bool calibration, bool noise = false) {
    count = meter = 0;
    referenced = noStream = overflow = false;
    running = true;
    calibrating = calibration;
    measuringNoise = noise;
#ifdef BV_PIXEL
    reportOpen = false;
    optionsOpen = false;
    resetSessionStats();
#endif
    started = lastInput = Clock::now();
    beat = 0;
    display = {};
    auto config = settings;
    if (calibrating) config.mode = Mode::Measure;
    take = input.start(config, noise);
    dirty = true;
  }

  void updateStatus() {
    auto next = input.display(take);
    unsigned pulse = next.phase;
    // No callback means no audio timeline. In this case only the visual
    // rehearsal clock runs. Incoming audio always uses sample time.
    if (!calibrating && settings.mode == Mode::Internal && (noStream || !pulse)) {
      const auto seconds = std::chrono::duration<double>(Clock::now() - started).count();
      pulse = 1 + (static_cast<unsigned>(seconds * settings.bpm / 15) % 16);
    }
    unsigned current = pulse ? (pulse-1)/4 + 1 : 0;
    if (next.state != display.state || next.value != display.value || current != beat ||
        (calibrating && next.phase != display.phase)) dirty = true;
    display = next;
    beat = current;
    if (calibrating && (display.state == State::Measured || display.state == State::Unstable)) {
      if (display.state == State::Measured) {
        if (measuringNoise) settings.gateDb = bv::NoiseMeter::gateDb(-display.value);
        else settings.offset = display.value;
      }
      input.stop();
      running = false;
    }
  }

  const char* message() const {
#ifdef BV_PIXEL
    if (calibrating) {
      if (measuringNoise) {
        if (display.state == State::Measured) return tr(lang, Str::GateApplied);
        if (display.state == State::Unstable)
          return -display.value == bv::NoiseMeter::silent ? tr(lang, Str::NoSignal) : tr(lang, Str::TooLoud);
        return noStream ? tr(lang, Str::NoInput) : tr(lang, Str::Quiet3s);
      }
      if (display.state == State::Measured) return tr(lang, Str::DelayApplied);
      if (display.state == State::Unstable) return tr(lang, Str::DelayUnstable);
      if (display.state == State::Stereo) return tr(lang, Str::StereoReq);
      return noStream ? tr(lang, Str::NoInput) : tr(lang, Str::DelayPrompt);
    }
    if (!running) return tr(lang, Str::Ready);
    if (noStream) return settings.mode == Mode::Internal ? tr(lang, Str::VisualOnly) : tr(lang, Str::NoInput);
    if (settings.mode == Mode::Host) {
      if (display.state == State::Missing) return tr(lang, Str::NoDaw);
      if (display.state == State::Paused) return tr(lang, Str::StartDaw);
    }
    return referenced ? tr(lang, Str::RefSet) : tr(lang, Str::WaitingFirst);
#else
    if (calibrating) {
      if (measuringNoise) {
        if (display.state == State::Measured) return "Mic gate applied";
        if (display.state == State::Unstable)
          return -display.value == bv::NoiseMeter::silent ? "No signal - retry" : "Too loud - retry";
        return noStream ? "Check audio input" : "Stay quiet for 3s";
      }
      if (display.state == State::Measured) return "Delay applied";
      if (display.state == State::Unstable) return "Unstable delay - retry";
      if (display.state == State::Stereo) return "Stereo input required";
      return noStream ? "Check audio input" : "L direct   /   R return";
    }
    if (!running) return "Ready";
    if (noStream) return settings.mode == Mode::Internal ? "Visual only" : "Check audio input";
    if (settings.mode == Mode::Host) {
      if (display.state == State::Missing) return "No DAW timing";
      if (display.state == State::Paused) return "Start DAW playback";
    }
    return referenced ? "Reference set" : "Waiting for first hit";
#endif
  }

  unsigned take = 0;
  bool demo = false, referenced = false, overflow = false;
  std::array<double, 9> history{};
  int count = 0, meter = 0;
  bool noStream = false;
  Clock::time_point nextMeter{}, lastInput{};
  static constexpr std::array offsets{4, -6, 12, 8, -3, 1, -17, -8, 6, 3, 14, -5,
                                      -28, -12, 7, 2, -3, 11, -7, 3, 6, -2, 8, -4};
  bool running = false;
  bool smooth = false;
  long long lastStep = -1;

  long long millis() const
  {
    auto t = elapsed;
    if (running) t += Clock::now() - start;
    return std::chrono::duration_cast<std::chrono::milliseconds>(t).count();
  }
  Clock::time_point start;
  Clock::duration elapsed{};

  // Called only by the editor consumer, never on the audio thread.
  virtual void onHit(const bv::Hit&) {}
#ifdef BV_PIXEL
  virtual void onLiveChange(bool /*audioRestartNeeded*/) {}
  virtual void onCycleClick() {}
  virtual void onSelectMonitor(unsigned) {}
  virtual void onCycleDriver() {}
  virtual void onSelectBuffer(unsigned) {}
  virtual void onToggleFullscreen() {}
  virtual void onSelectScale(int) {}
  virtual void onMark() {}
  virtual void onOpenLogs() {}
  virtual void onLangChanged() {}

  void setStatusText(const char* text) {
    if (!text) return;
    std::snprintf(statusText, sizeof statusText, "%s", text);
    dirty = true;
  }

  bool closeOverlays() {
    if (optionsOpen) { optionsOpen = false; dirty = true; return true; }
    if (setupOpen) { setupOpen = false; dirty = true; return true; }
    if (reportOpen) { reportOpen = false; dirty = true; return true; }
    return false;
  }
#endif

  void collect() {
    input.drain(take, [&](bv::Hit hit) {
      onHit(hit);
      if (hit.newSegment) {
        count = 0;
        resetSessionStats();
      }
      if (hit.reference) {
        referenced = true;
        count = 0;
        resetSessionStats();
      } else {
        std::move_backward(history.begin(), history.end()-1, history.end());
        history[0] = hit.deltaMs;
#ifdef BV_PIXEL
        std::move_backward(hitStep.begin(), hitStep.end()-1, hitStep.end());
        hitStep[0] = hit.step;
        ++totalCount;
        totalSum += hit.deltaMs;
        totalSumSq += hit.deltaMs * hit.deltaMs;
        if (std::abs(hit.deltaMs) <= 10.0) ++totalGood;
        const int div = std::max(1, settings.division);
        const int q = int(((hit.step / div) % 4 + 4) % 4);
        beatSum[q] += hit.deltaMs;
        ++beatCount[q];
#endif
        count = std::min(9, count+1);
      }
      dirty = true;
    });
    if (input.lost(take) && !overflow) {
      overflow = true;
      dirty = true;
    }
  }

  void adjust(const Box& rect, float x, int& v, int step, int lo, int hi) {
    if (x < rect.L+stepWidth || x > rect.R-stepWidth)
      v = std::clamp(v + (x < rect.MW() ? -step : step), lo, hi);
  }

  bool changed()
  {
    if (running && !demo) {
      collect();
      updateStatus();
      if (!running) {
        meter = 0;
        noStream = false;
      } else if (Clock::now() >= nextMeter) {
        const auto level = input.readLevel();
        if (level) lastInput = Clock::now();
        const bool stale = Clock::now() - lastInput > std::chrono::milliseconds(750);
        const float amplitude = level ? (level - 1) / 10000.f : 0;
        const float db = 20 * std::log10(std::max(0.0001f, amplitude));
        const int n = std::clamp(int(std::ceil((db + 60) / 4)), 0, 15);
        if (meter != n || stale != noStream) dirty = true;
        noStream = stale;
        meter = n;
        nextMeter = Clock::now() + std::chrono::milliseconds(80);
      }
    }
    return dirty || (demo && running && (smooth || millis() / 250 != lastStep));
  }

  void resetResults() {
    calibrating = false;
    count = 0;
    resetSessionStats();
    referenced = overflow = false;
    dirty = true;
  }

#ifdef BV_PIXEL
  void applyLiveSetting(const bv::Settings& before) {
    const bool bpmChanged = before.bpm != settings.bpm;
    const bool modeChanged = before.mode != settings.mode;
    const bool gridChanged = before.division != settings.division;
    const bool killMonitor = !before.mic && settings.mic && monitorMask != 0;
    const bool killClick = modeChanged && settings.mode != Mode::Internal && clickLevel > 0;
    if (settings.mic) monitorMask = 0;
    if (settings.mode != Mode::Internal) clickLevel = 0;
    if (bpmChanged || modeChanged || gridChanged) resetResults();
    else dirty = true;
    if (running && !demo && !calibrating) {
      const bool restartAudio = isStandalone && (killMonitor || killClick || ((bpmChanged || modeChanged) && clickLevel > 0));
      if (restartAudio) {
        onLiveChange(true);
      } else {
        take = input.start(settings, false);
        referenced = false;
        started = Clock::now();
        onLiveChange(false);
      }
    }
  }

  void toggleDemoMode(bool wantDemo) {
    if (demo == wantDemo) return;
    input.stop();
    demo = wantDemo;
    running = referenced = overflow = noStream = calibrating = reportOpen = optionsOpen = false;
    count = meter = 0;
    resetSessionStats();
    elapsed = {};
    dirty = true;
  }

  void clickSetup(float x, float y, bool shift, bool ctrl) {
    if (drawerClose.Contains(x, y)) { setupOpen = false; dirty = true; return; }
    if (tabAudio.Contains(x, y)) { setupTab = 0; dirty = true; return; }
    if (tabSync.Contains(x, y)) { setupTab = 1; dirty = true; return; }
    if (tabView.Contains(x, y)) { setupTab = 2; dirty = true; return; }

    const auto before = settings;
    if (setupTab == 0) {
      if (inDi.Contains(x, y)) settings.selectMic(false);
      if (inMic.Contains(x, y)) settings.selectMic(true);
      if (isStandalone) {
        for (unsigned i = 0; i < 4; ++i)
          if (monBtns[i].Contains(x, y)) { onSelectMonitor(i); dirty = true; return; }
        if (drvBtn.Contains(x, y)) { onCycleDriver(); dirty = true; return; }
        if (usingAsio) {
          for (unsigned i = 0; i < 5; ++i)
            if (bufBtns[i].Contains(x, y)) { onSelectBuffer(i); dirty = true; return; }
        }
      }
      if (before != settings) {
        if (!demo && !calibrating) applyLiveSetting(before);
        else { if (settings.mic) monitorMask = 0; dirty = true; }
      }
      return;
    }
    if (setupTab == 1) {
      if (reference.Contains(x, y) && !calibrating) {
        settings.mode = Mode(std::min(options-1, int((x-reference.L)*options/reference.W())));
      }
      if (gate.Contains(x, y) && !calibrating)
        adjust(gate, x, settings.gateDb, 3, -60, -6);
      if (settings.mic && autoGate.Contains(x, y) && !running && !demo) {
        setupOpen = false;
        begin(true, true);
        return;
      }
      if (settings.mode != Mode::First && !calibrating) {
        if (delay.Contains(x, y))
          adjust(delay, x, settings.offset, shift ? 100 : ctrl ? 1 : 10, -1500, 1500);
        if (asioDelayBtn.Contains(x, y) && asioDelayTenths >= 0)
          settings.offset = std::clamp(asioDelayTenths, -1500, 1500);
        if (measure.Contains(x, y) && !running && !demo) {
          setupOpen = false;
          begin(true);
          return;
        }
      }
      if (before != settings) {
        if (!demo && !calibrating) applyLiveSetting(before);
        else dirty = true;
      }
      return;
    }
    // Tab 2: View & Tools
    if (langKoBtn.Contains(x, y) && lang != Lang::Ko) { lang = Lang::Ko; onLangChanged(); dirty = true; return; }
    if (langEnBtn.Contains(x, y) && lang != Lang::En) { lang = Lang::En; onLangChanged(); dirty = true; return; }
    if (sizeBtns[0].Contains(x, y)) { onSelectScale(1); dirty = true; return; }
    if (sizeBtns[1].Contains(x, y)) { onSelectScale(2); dirty = true; return; }
    if (isStandalone && sizeBtns[2].Contains(x, y)) { onToggleFullscreen(); dirty = true; return; }
    if (toolDemoBtn.Contains(x, y)) { setupOpen = false; toggleDemoMode(!demo); return; }
    if (isStandalone && toolMarkBtn.Contains(x, y)) { onMark(); return; }
    if (isStandalone && toolLogsBtn.Contains(x, y)) { onOpenLogs(); return; }
  }

  void click(float x, float y, bool shift, bool ctrl)
  {
    // 1. Report overlay intercepts clicks when open
    if (reportOpen) {
      if (reportClose.Contains(x, y) || !reportBox.Contains(x, y)) {
        reportOpen = false;
        dirty = true;
      } else if (reportRetry.Contains(x, y)) {
        reportOpen = false;
        begin(false);
      }
      return;
    }

    // 2. Setup drawer intercepts clicks when open (header buttons stay clickable)
    if (setupOpen) {
      if (setupBtn.Contains(x, y)) { setupOpen = false; dirty = true; return; }
      if (langBtn.Contains(x, y)) { lang = (lang == Lang::Ko ? Lang::En : Lang::Ko); onLangChanged(); dirty = true; return; }
      if (fullBtn.Contains(x, y)) { onToggleFullscreen(); dirty = true; return; }
      if (drawerBox.Contains(x, y)) { clickSetup(x, y, shift, ctrl); return; }
      setupOpen = false;
      dirty = true;
      return;
    }

    // 3. Header controls
    if (langBtn.Contains(x, y)) { lang = (lang == Lang::Ko ? Lang::En : Lang::Ko); onLangChanged(); dirty = true; return; }
    if (setupBtn.Contains(x, y)) { optionsOpen = false; setupOpen = true; dirty = true; return; }
    if (fullBtn.Contains(x, y)) { onToggleFullscreen(); dirty = true; return; }
    if (statusPill.Contains(x, y)) { optionsOpen = false; setupOpen = true; setupTab = isStandalone ? 0 : 1; dirty = true; return; }

    // 4. Options popover
    if (optionsOpen) {
      if (optionsBtn.Contains(x, y)) { optionsOpen = false; dirty = true; return; }
      if (popoverBox.Contains(x, y)) {
        if (optBlind.Contains(x, y)) { blindMode = !blindMode; dirty = true; return; }
        if (optReport.Contains(x, y)) {
          optionsOpen = false;
          if (demo) smooth = !smooth;
          else if (totalCount > 0) reportOpen = true;
          dirty = true;
          return;
        }
        if (optDemo.Contains(x, y)) { toggleDemoMode(!demo); return; }
        return;
      }
      optionsOpen = false;
      dirty = true;
      return;
    }

    // 5. Bottom 5 controls (ALWAYS editable even while running!)
    if (optionsBtn.Contains(x, y)) { optionsOpen = true; dirty = true; return; }

    if (!demo && !calibrating) {
      const auto before = settings;
      if (settings.mode != Mode::Host && tempo.Contains(x, y))
        adjust(tempo, x, settings.bpm, shift ? 10 : 1, 40, 240);
      if (grid.Contains(x, y))
        settings.division = settings.division == 4 ? 1 : settings.division * 2;
      if (clickBox.Contains(x, y)) {
        if (isStandalone) { onCycleClick(); dirty = true; return; }
        if (settings.mode != Mode::First) { setupOpen = true; setupTab = 1; dirty = true; return; }
      }
      if (before != settings) { applyLiveSetting(before); return; }
    }

    if (!button.Contains(x, y)) return;
    if (!demo) {
      noStream = false;
      lastInput = Clock::now();
      if (running) {
        const bool showReport = blindMode && !calibrating;
        input.stop();
        collect();
        meter = 0;
        running = calibrating = false;
        if (showReport && totalCount >= 2) reportOpen = true;
      } else {
        begin(false);
      }
      dirty = true;
      return;
    }
    const auto now = Clock::now();
    if (running) elapsed += now - start;
    else start = now;
    running = !running;
    dirty = true;
  }
#else
  void click(float x, float y, bool shift, bool ctrl)
  {
    if (source.Contains(x, y)) {
      const bool wantDemo = x >= source.MW();
      if (demo == wantDemo) return;
      input.stop();
      demo = wantDemo;
      running = referenced = overflow = noStream = calibrating = false;
      count = meter = 0;
      elapsed = {};
      dirty = true;
      return;
    }
    if (!demo && !running) {
      const auto before = settings;
      if (mic.Contains(x,y)) settings.selectMic(true);
      if (direct.Contains(x,y)) settings.selectMic(false);
      if (settings.mic && autoGate.Contains(x,y)) {
        begin(true, true);
        return;
      }
      if (reference.Contains(x,y)) {
        settings.mode = Mode(std::min(options-1, int((x-reference.L)*options/reference.W())));
      }
      if (settings.mode != Mode::First) {
        if (delay.Contains(x,y)) adjust(delay, x, settings.offset, shift ? 100 : ctrl ? 1 : 10, -1500, 1500);
        if (measure.Contains(x,y)) {
          begin(true);
          return;
        }
      }
      if (settings.mode != Mode::Host && tempo.Contains(x,y)) adjust(tempo, x, settings.bpm, shift ? 10 : 1, 40, 240);
      if (gate.Contains(x,y)) adjust(gate, x, settings.gateDb, 3, -60, -6);
      if (grid.Contains(x,y)) settings.division = settings.division == 4 ? 1 : settings.division * 2;
      if (before != settings) resetResults();
    }
    if (demo && mode.Contains(x, y)) {
      smooth = !smooth;
      dirty = true;
      return;
    }
    if (!button.Contains(x, y)) return;
    if (!demo) {
      noStream = false;
      lastInput = Clock::now();
      if (running) {
        input.stop();
        collect();
        meter = 0;
        running = calibrating = false;
      } else {
        begin(false);
      }
      dirty = true;
      return;
    }
    const auto now = Clock::now();
    if (running) elapsed += now - start;
    else start = now;
    running = !running;
    dirty = true;
  }
#endif

  struct Frame {
    int index;
    float phase;
    int visible;
    int n;
    double avg;
    int good;
    bool waiting;
#ifdef BV_PIXEL
    int totalN;
    double sessionAvg;
    double sessionSd;
    int totalGood;
#endif
  };

  double reading(int index, int age) const {
    return demo ? offsets[(index + offsets.size() - age) % offsets.size()] : history[age];
  }

  Frame snapshot() {
    dirty = false;
    const auto ms = demo ? millis() : 0;
    lastStep = ms / 250;
    const int index = lastStep % offsets.size();
    const float phase = smooth ? (ms % 250) / 250.f : 0.f;
    const int visible = demo ? 9 : count;
    const bool waiting = !demo && running && (noStream || (settings.mode == Mode::Host &&
      !calibrating && (display.state == State::Missing || display.state == State::Paused)));
    int n = std::min(8, visible), good = 0;
    double sum = 0;
    for (int i = 0; i < n; ++i) {
      auto delta = reading(index, i);
      sum += delta;
      good += std::abs(delta) <= 10;
    }
#ifdef BV_PIXEL
    if (demo) {
      double sSum = 0, sSq = 0;
      int sGood = 0;
      for (int i = 0; i < n; ++i) {
        const double d = reading(index, i);
        sSum += d;
        sSq += d * d;
        sGood += std::abs(d) <= 10;
      }
      const double avgD = n ? sSum / n : 0.;
      const double varD = n ? std::max(0., sSq / n - avgD * avgD) : 0.;
      return {index, phase, visible, n, avgD, good, waiting, n, avgD, std::sqrt(varD), sGood};
    }
    const double sAvg = totalCount ? totalSum / totalCount : 0.;
    const double sVar = totalCount ? std::max(0., totalSumSq / totalCount - sAvg * sAvg) : 0.;
    return {index, phase, visible, n, n ? sum/n : 0., good, waiting, totalCount, sAvg, std::sqrt(sVar), totalGood};
#else
    return {index, phase, visible, n, n ? sum/n : 0., good, waiting};
#endif
  }
};
} // namespace bvui
