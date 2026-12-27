#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace bv {
enum class Mode { First, Internal, Host, Measure };
enum class State { Waiting, Running, Missing, Paused, Stereo, Unstable, Measured };

struct Settings {
  int bpm = 120;
  int division = 1; // steps per quarter note
  int gateDb = -36;
  Mode mode = Mode::First;
  int offset = 0; // tenths of a millisecond, positive for late input
  // Editor-only profile memory. The audio thread receives the active pair.
  bool mic = false;
  int otherGateDb = -30, otherOffset = 0;
  void selectMic(bool enabled) {
    if (mic == enabled) return;
    std::swap(gateDb, otherGateDb);
    std::swap(offset, otherOffset);
    mic = enabled;
  }
  bool operator==(const Settings&) const = default;
};

struct Hit {
  std::int64_t sample;
  std::int64_t step;
  double deltaMs;
  bool reference;
  bool newSegment = false;
};

// Host position at frame zero, in quarter notes. Never reuse a missing context.
struct Transport {
  double ppq = 0, bpm = 0, increment = 0;
  bool playing = false;

  double position(double frame, int hz) const {
    return ppq + frame * (bpm + (frame - 1) * increment * 0.5) / (60.0 * hz);
  }

  State state(int frames) const {
    const double end = bpm + frames * increment;
    if (!std::isfinite(ppq) || std::abs(ppq) > 1e10 ||
        !(bpm >= 1 && bpm <= 1000 && end >= 1 && end <= 1000))
      return State::Missing;
    return playing ? State::Running : State::Paused;
  }
};

// Map beat positions to samples across tempo changes. Only changes consume
// slots, so a long run at constant tempo occupies one entry. Outside the
// known interval extend the boundary tempo, never extrapolate a ramp.
class HostTimeline {
  struct Span {
    std::int64_t start = 0;
    Transport time;
  };
  static constexpr unsigned capacity = 32;
  std::array<Span, capacity> spans{};
  unsigned count = 0, newest = 0;
  std::int64_t end = 0;
  double endBeat = 0, endTempo = 0;

  const Span& back(unsigned age) const {
    return spans[(newest + capacity - age) % capacity];
  }

  double beatAt(double sample, int hz) const {
    if (sample >= end) return endBeat + (sample-end)*endTempo/(60.*hz);
    for (unsigned i=0; i<count; ++i) {
      const auto& s = back(i);
      if (sample >= s.start) return s.time.position(sample-s.start, hz);
    }
    const auto& first = back(count-1);
    return first.time.ppq + (sample-first.start)*first.time.bpm/(60.*hz);
  }

  double sampleAt(double beat, int hz) const {
    if (beat >= endBeat) return end + (beat-endBeat)*(60.*hz)/endTempo;
    for (unsigned i=0; i<count; ++i) {
      const auto& s = back(i);
      const double area = (beat-s.time.ppq)*(60.*hz);
      if (area < 0 && i+1 < count) continue;
      if (area <= 0 || s.time.increment == 0) return s.start + area/s.time.bpm;
      // Invert position(n) using the stable root of
      // area = n * (bpm - increment/2) + increment * n^2 / 2.
      const double b = s.time.bpm - s.time.increment*0.5;
      const double root = std::sqrt(std::max(0., b*b + 2*s.time.increment*area));
      return s.start + 2*area/(b+root);
    }
    return 0; // match is called only after append
  }

public:
  double nextBeat() const { return endBeat; }

  void append(std::int64_t start, int frames, int hz, Transport time) {
    if (!count || back(0).time.increment != time.increment ||
        std::abs(endTempo-time.bpm) > 1e-9 ||
        std::abs(back(0).time.position(start-back(0).start,hz)-time.ppq) > 1e-8) {
      newest = (newest+1) % capacity;
      spans[newest] = {start,time};
      count = std::min(capacity,count+1);
    }
    end = start + frames;
    endBeat = time.position(frames,hz);
    endTempo = time.bpm + frames*time.increment;
  }

  Hit match(std::int64_t sample, int hz, Settings settings) const {
    const double corrected = sample - settings.offset * hz / 10000.;
    const double index = beatAt(corrected,hz)*settings.division;
    const auto step = static_cast<std::int64_t>(std::floor(index));
    const double left = corrected - sampleAt(double(step)/settings.division,hz);
    const double right = corrected - sampleAt(double(step+1)/settings.division,hz);
    // Nearest in elapsed time. Preserve round-away-from-zero for exact ties.
    const bool next = std::abs(right) < std::abs(left) ||
      (std::abs(right) == std::abs(left) && index >= 0);
    return {sample, step + next, (next ? right : left)*1000./hz, false};
  }
};

// Measure the relative delay between an external direct signal on L and its
// return on R. Reject inconsistent groups rather than learning a player's bias.
class DelayMeter {
  std::array<int, 5> values{};
  std::int64_t cursor = 0, left = -1, ready = 0;
  bool highL = false, highR = false;
  int count = 0;
public:
  State state = State::Waiting;
  int offset = 0;
  int progress() const { return count; }

  template<class T>
  void process(T* const* in, int channels, int frames, int hz, float gate) {
    if (state == State::Measured || state == State::Unstable) return;
    if (channels < 2) {
      *this = {};
      state = State::Stereo;
      return;
    }
    state = State::Running;
    for (int i = 0; i < frames; ++i, ++cursor) {
      const bool l = std::abs(in[0][i]) >= gate, r = std::abs(in[1][i]) >= gate;
      if (cursor >= ready && l && !highL) {
        left = cursor;
        ready = cursor + hz / 4;
      }
      if (left >= 0 && cursor - left > hz * 150 / 1000) left = -1;
      if (left >= 0 && r && !highR) {
        values[count++] = int(std::lround((cursor - left) * 10000.0 / hz));
        left = -1;
        if (count == int(values.size())) {
          std::sort(values.begin(), values.end());
          offset = values[2];
          state = values[3] - values[1] <= 10 ? State::Measured : State::Unstable;
          return;
        }
      }
      highL = l;
      highR = r;
    }
  }
};
} // namespace bv
