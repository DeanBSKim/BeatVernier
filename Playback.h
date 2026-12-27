#pragma once
#include "Timing.h"
#include <vector>

namespace bv {
// Round up to the driver's supported granularity, aiming for 3 ms.
// Zero requests the standard shared mode when there is no shorter period.
inline unsigned shortPeriodFrames(unsigned hz, unsigned normal, unsigned step,
                                  unsigned minimum, unsigned maximum) {
  if (!step || !minimum || minimum>=normal || normal>maximum) return 0;
  const auto goal = std::max(minimum,(hz*3+999)/1000);
  const auto rounded = ((goal+step-1)/step)*step;
  return rounded<normal && rounded<=maximum ? rounded : 0;
}

inline unsigned renderTarget(unsigned capacity, unsigned period) {
  return std::min(capacity,period+(period+1)/2);
}

// Monitor channel mask (bit 0 = input 1, bit 1 = input 2). The click
// follows quarter notes, regardless of the scoring subdivision.
struct Playback {
  unsigned monitor = 0;
  float click = 0;
  int bpm = 120;
  bool lowLatency = true;
  bool enabled() const { return monitor || click > 0; }
};

// Called on one audio thread. Prepare all storage before starting the
// streams. The monitor FIFO and the metronome have independent cursors.
class Mixer {
  Playback config;
  std::vector<float> fifo;
  std::array<std::vector<float>,2> ticks;
  unsigned read = 0, count = 0, inputRate = 0, outputRate = 0;
  unsigned leadSilence = 0, reserve = 0;
  unsigned fraction = 0;
  bool primed = false;
  Grid grid{48000,{}};
  std::int64_t frame = 0, beat = 0, next = 0;
  unsigned tick = 0, age = 0;

  float monitorSample() {
    if (!config.monitor) return 0;
    if (leadSilence) {
      --leadSilence;
      return 0;
    }
    if (!count) {
      if (primed) ++starved;
      primed = false;
      return 0;
    }
    primed = true;
    const float a = fifo[read];
    const float b = count>1 ? fifo[(read+1)%fifo.size()] : a;
    const float sample = a + (b-a)*(float(fraction)/outputRate);
    fraction += inputRate;
    const unsigned consume = std::min(count,fraction/outputRate);
    fraction %= outputRate;
    read = (read+consume)%fifo.size();
    count -= consume;
    return sample;
  }

public:
  unsigned starved = 0, dropped = 0, trimmed = 0;
  unsigned maxQueue = 0, maxPadding = 0, blocks = 0;
  double queueSum = 0, paddingSum = 0;
  std::int64_t clicks() const { return beat; }
  std::int64_t rendered() const { return frame; }

  void prepare(Playback options, unsigned inRate, unsigned outRate,
               unsigned inPeriod = 0, unsigned outPeriod = 0) {
    config = options;
    inputRate = inRate;
    outputRate = outRate;
    read = count = fraction = starved = dropped = tick = age = 0;
    primed = false;
    frame = beat = next = 0;
    leadSilence = trimmed = maxQueue = maxPadding = blocks = 0;
    queueSum = paddingSum = 0;
    // Keep up to one period of slack for unsynchronised device clocks.
    reserve = std::max(inPeriod, unsigned(std::ceil(double(outPeriod)*inRate/outRate)));
    if (!reserve) reserve = inRate/100;
    fifo.resize(config.monitor ? inRate/16 : 0);
    if (config.click <= 0) return;
    grid = Grid(int(outRate),{config.bpm,1});
    // Short, decaying metronome pulses. Accent beat one of each group of four.
    for (int accent=0; accent<2; ++accent) {
      auto& sound = ticks[accent];
      sound.resize(outRate*12/1000);
      for (unsigned i=0; i<sound.size(); ++i) {
        const double t = double(i)/outRate;
        const double phase = 2*std::numbers::pi*(accent ? 1760 : 1170)*t;
        sound[i] = float(config.click*(accent ? 1. : .75)*std::sin(phase)*std::exp(-550*t));
      }
    }
  }

  void push(float* const* in, unsigned channels, unsigned frames) {
    if (!config.monitor) return;
    for (unsigned i=0; i<frames; ++i) {
      float x = 0;
      for (unsigned ch=0; ch<std::min(2u,channels); ++ch)
        if ((config.monitor & (1u<<ch)) && std::isfinite(in[ch][i])) x += in[ch][i];
      if (count == fifo.size()) {
        read = (read+1)%fifo.size();
        --count;
        ++dropped;
      }
      fifo[(read+count)%fifo.size()] = .8f*std::clamp(x,-1.f,1.f);
      ++count;
    }
  }

  // Account for a complete render request, independent of the sample rate.
  // If capture is late, put silence BEFORE the available audio rather than
  // waiting another whole callback. Never change the metronome clock.
  void beginBlock(unsigned frames, unsigned padding) {
    if (!config.monitor) return;
    const auto needed = unsigned(std::ceil(double(frames)*inputRate/outputRate));
    if (config.lowLatency && count > needed + reserve) {
      const unsigned skip = count - needed - reserve;
      // Crossfade up to 1 ms at the join to avoid a hard step in the bass.
      const unsigned fade = std::min({skip, count-skip, inputRate/1000});
      for (unsigned i=0; i<fade; ++i) {
        const float old = fifo[(read+i)%fifo.size()];
        float& recent = fifo[(read+skip+i)%fifo.size()];
        recent = old + (recent-old)*float(i+1)/fade;
      }
      read = (read+skip)%fifo.size();
      count -= skip;
      trimmed += skip;
    }
    const auto available = std::uint64_t(count)*outputRate;
    const auto playable = available > fraction ? (available-fraction)/inputRate : 0;
    leadSilence = playable < frames ? frames-unsigned(playable) : 0;
    if (leadSilence && primed) {
      ++starved;
      primed = false;
    }
    const unsigned queued = count > needed ? count-needed : 0;
    maxQueue = std::max(maxQueue,queued);
    maxPadding = std::max(maxPadding,padding);
    queueSum += queued;
    paddingSum += padding;
    ++blocks;
  }

  float sample() {
    float out = monitorSample();
    if (config.click > 0) {
      if (frame == next) {
        tick = beat%4 == 0;
        age = 0;
        next = grid.position(++beat);
      }
      if (age < ticks[tick].size()) out += ticks[tick][age++];
    }
    ++frame;
    return std::clamp(out,-.98f,.98f);
  }
};
} // namespace bv
