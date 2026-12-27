#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

#include "Onset.h"
#include "Noise.h"
#include "Reference.h"

namespace bv {
// Calculate absolute positions from the origin. Never accumulate rounded periods.
class Grid {
  std::int64_t rate, stepsPerMinute;
public:
  Grid(int hz, Settings s) : rate(hz), stepsPerMinute(s.bpm * s.division) {}

  std::int64_t position(std::int64_t step) const {
    const auto bias = step < 0 ? -stepsPerMinute / 2 : stepsPerMinute / 2;
    return (step * rate * 60 + bias) / stepsPerMinute;
  }

  Hit match(std::int64_t origin, std::int64_t sample) const {
    const auto offset = sample - origin;
    const auto step = (offset * stepsPerMinute + (offset < 0 ? -rate : rate) * 30) / (rate * 60);
    return {sample, step, (offset - position(step)) * 1000.0 / rate, false};
  }
};

class Analyzer {
  Grid grid{48000, {}};
  Settings settings;
  int rate = 0;
  bool tracking = false, segment = false;
  std::int64_t cursor = 0, origin = -1;
  int holdoff = 0;
  OnsetDetector detector;
  HostTimeline timeline;

public:
  void reset(int hz, Settings s) {
    *this = Analyzer{};
    grid = Grid(hz, s);
    settings = s;
    rate = hz;
    if (s.mode == Mode::Internal) origin = 0;
    detector.reset(hz, s.gateDb);
    // Keep fast sixteenths available even if the displayed grid is coarser.
    holdoff = std::min(hz * 70 / 1000, hz * 9 / s.bpm);
  }

  // One-based sixteenth-note phase, zero before a reference is established.
  unsigned phase() const {
    if (settings.mode == Mode::Host) {
      const auto tick = static_cast<std::int64_t>(std::floor(timeline.nextBeat() * 4));
      return unsigned((tick % 16 + 16) % 16) + 1;
    }
    if (origin < 0) return 0;
    return unsigned(((cursor - origin) * settings.bpm / (rate * 15)) % 16) + 1;
  }

  template<class T, class Emit>
  float process(T* const* inputs, int channels, int frames, Emit emit, Transport host = {}) {
    const bool synced = settings.mode == Mode::Host;
    if (synced) {
      if (host.state(frames) != State::Running) {
        tracking = false;
        return 0;
      }
      if (!tracking || std::abs(timeline.nextBeat() - host.ppq) > host.bpm * 2 / (60 * rate)) {
        reset(rate, settings);
        segment = true;
      }
      tracking = true;
      timeline.append(cursor, frames, rate, host);
      holdoff = std::min(rate * 70 / 1000, int(rate * 9 / host.bpm));
    }
    float peak = 0;
    for (int i = 0; i < frames; ++i, ++cursor) {
      const auto at = detector.detect(inputs, channels, i, cursor, holdoff, peak);
      if (at < 0) continue;
      if (synced) {
        auto hit = timeline.match(at, rate, settings);
        hit.newSegment = segment;
        segment = false;
        emit(hit);
      } else if (origin < 0) {
        origin = at;
        emit(Hit{at, 0, 0, true});
      } else {
        const auto delay = settings.mode == Mode::Internal
          ? std::llround(settings.offset * rate / 10000.0) : 0;
        emit(grid.match(origin + delay, at));
      }
    }
    return peak;
  }
};

// The editor publishes one complete configuration per take. Only the audio
// thread writes the ring, and only the editor advances the read index.
class Input {
  struct Event { unsigned take; Hit hit; };
  static constexpr unsigned capacity = 256;
  static_assert(std::atomic<unsigned>::is_always_lock_free);
  std::array<Event, capacity> events{};
  static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
  std::atomic<std::uint64_t> request{0}, status{0};
  std::atomic<unsigned> write{0}, read{0}, overflow{0}, level{0};
  unsigned serial = 0; // editor only
  unsigned active = 0; // audio only
  int rate = 0;
  Analyzer analyzer;
  Settings settings;
  DelayMeter delay;
  NoiseMeter noise;
  bool measuringNoise = false;
  float gate = 0;

public:
  unsigned start(Settings s, bool measureNoise = false) {
    // Publish the take ID and its settings in one atomic operation.
    if (++serial == 0) ++serial;
    const unsigned take = serial;
    const unsigned config = s.bpm | (s.division << 8) | (-s.gateDb << 11) |
      (unsigned(s.mode) << 17) | (unsigned(s.offset + 1500) << 19) |
      (unsigned(measureNoise) << 31);
    read.store(write.load());
    level.store(0);
    overflow.store(0);
    status.store(0);
    request.store((std::uint64_t(take) << 32) | config);
    return take;
  }

  struct Display {
    State state;
    unsigned phase;
    int value; // tempo in tenths of BPM or delay in tenths of ms, or negated noise dBFS
    bool operator==(const Display&) const = default;
  };

  Display display(unsigned take) const {
    const auto v = status.load();
    if ((v >> 32) != take) return {};
    return {State(v & 7), (unsigned(v) >> 3) & 31, int(unsigned(v) >> 8)};
  }

  void stop() { request.store(0); }
  void resetAudio() { active = 0; }
  bool lost(unsigned take) const { return take != 0 && overflow.load() == take; }
  // Zero means no input callback. A silent callback reports one.
  unsigned readLevel() { return level.exchange(0); }

  template<class Emit>
  void drain(unsigned take, Emit emit) {
    auto r = read.load(std::memory_order_relaxed);
    const auto end = write.load(std::memory_order_acquire);
    while (r != end) {
      const auto& event = events[r++ % capacity];
      if (event.take == take) emit(event.hit);
    }
    read.store(r, std::memory_order_release);
  }

  template<class T>
  void process(int hz, T* const* inputs, int channels, int frames, Transport host = {}) {
    const auto command = request.load(std::memory_order_acquire);
    const unsigned take = command >> 32;
    if (!take || channels <= 0 || hz < 8000 || hz > 768000 || frames <= 0) return;
    if (active != take || rate != hz) {
      active = take;
      rate = hz;
      const unsigned config = unsigned(command);
      settings = {int(config & 255), int((config >> 8) & 7), -int((config >> 11) & 63),
                  Mode((config >> 17) & 3), int((config >> 19) & 4095) - 1500};
      measuringNoise = config >> 31;
      noise = {};
      analyzer.reset(rate, settings);
      delay = {};
      gate = std::pow(10.f, settings.gateDb / 20.f);
    }
    if (measuringNoise) {
      const float peak = noise.process(inputs, channels, frames, rate);
      const auto state = !noise.done() ? State::Running :
        noise.usable() ? State::Measured : State::Unstable;
      status.store((std::uint64_t(take) << 32) | unsigned(state) |
                   (noise.progress() << 3) | (unsigned(-noise.floorDb) << 8));
      publishLevel(peak);
      return;
    }
    if (settings.mode == Mode::Measure) {
      delay.process(inputs, channels, frames, rate, gate);
      status.store((std::uint64_t(take) << 32) | unsigned(delay.state) | (delay.progress() << 3) | (delay.offset << 8));
      level.store(1);
      return;
    }
    const float value = analyzer.process(inputs, channels, frames, [&](Hit hit) {
      const auto w = write.load(std::memory_order_relaxed);
      if (w - read.load(std::memory_order_acquire) >= capacity) {
        overflow.store(take);
        return;
      }
      events[w % capacity] = {take, hit};
      write.store(w + 1, std::memory_order_release);
    }, host);
    const bool synced = settings.mode == Mode::Host;
    const auto state = synced ? host.state(frames) : State::Running;
    const unsigned bpm = synced ? (state == State::Missing ? 0 : unsigned(std::lround(host.bpm*10))) : settings.bpm*10;
    const unsigned phase = state == State::Running ? analyzer.phase() : 0;
    status.store((std::uint64_t(take) << 32) | unsigned(state) | (phase << 3) | (bpm << 8));
    publishLevel(value);
  }
private:
  void publishLevel(float value) {
    const unsigned scaled = 1 + static_cast<unsigned>(std::min(1.f, value) * 10000);
    if (scaled > level.load(std::memory_order_relaxed)) level.store(scaled);
  }
};
} // namespace bv
