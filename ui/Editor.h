#pragma once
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
constexpr int stepWidth = 30;
constexpr Box source{500, 8, 628, 34}, mode{337, 218, 480, 260}, button{490, 218, 628, 260};
constexpr Box tempo{12, 272, 192, 304}, grid{200, 272, 325, 304}, gate{333, 272, 487, 304};
constexpr Box mic{495,272,537,304}, direct{537,272,573,304}, autoGate{577,272,628,304};
constexpr Box reference{12, 314, 325, 346}, delay{333, 314, 487, 346}, measure{495, 314, 628, 346};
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

  void begin(bool calibration, bool noise = false) {
    count = meter = 0;
    referenced = noStream = overflow = false;
    running = true;
    calibrating = calibration;
    measuringNoise = noise;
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

  void collect() {
    input.drain(take, [&](bv::Hit hit) {
      onHit(hit);
      if (hit.newSegment) count = 0;
      if (hit.reference) {
        referenced = true;
        count = 0;
      } else {
        std::move_backward(history.begin(), history.end()-1, history.end());
        history[0] = hit.deltaMs;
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
    referenced = overflow = false;
    dirty = true;
  }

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

  struct Frame {
    int index;
    float phase;
    int visible;
    int n;
    double avg;
    int good;
    bool waiting;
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
    return {index, phase, visible, n, n ? sum/n : 0., good, waiting};
  }
};
}
