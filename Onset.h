#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace bv {
// Keep the level estimate and leading edge independent for each band.
// A loud low-frequency tail must not raise the gate for a short transient.
class OnsetDetector {
  struct Channel {
    float bass = 0;
    bool aboveGate = false, possibleNull = false;
    std::array<float, 2> first{}, second{}, pickFirst{}, pickSecond{};
  } channels[2];

  struct Band {
    float background = 0;
    std::int64_t candidate = -1;
    bool armed = true;

    // A bright sustained note can have a large crest factor. Require a
    // new peak above the last full bass cycle, independently in each band.
    std::array<float, 8> peaks{};
    float current = 0, sustained = 0;
    bool quiet = false;
    void advance(unsigned index, float sustainedGain) {
      if (quiet && current == 0) peaks.fill(0);
      quiet = current == 0;
      // Exclude the most recent window so the onset's own rising edge
      // cannot raise its threshold when it straddles a window boundary.
      sustained = sustainedGain * *std::max_element(peaks.begin(), peaks.end());
      peaks[index] = current;
      current = 0;
    }

    float threshold(float gate) const { return std::max({gate, 4.0f * background, sustained}); }

    std::int64_t update(float value, float gate, float follow, std::int64_t now, bool blocked) {
      current = std::max(current, value);
      const float adaptive = 4.0f * background;
      const float limit = threshold(gate);
      background += follow * (value - background);
      if (background < 1e-20f) background = 0;
      if (value < 0.5f * limit) armed = true;
      // A sinusoid's peaks are about 1.57 times its rectified mean.
      // Keep those peaks out of the lookback, even under a weak attack.
      if (blocked || !armed || value < std::max({0.35f * gate, 0.55f * adaptive, 0.9f * sustained})) {
        candidate = -1;
        return -1;
      }
      if (candidate < 0) candidate = now;
      return value >= limit ? candidate : -1;
    }
  } wide, transient, pick;

  int lookback = 0, window = 0, remaining = 0, strongWindow = 0;
  unsigned index = 0;
  std::int64_t nextAllowed = 0, lastAbove = -1, lastStrong = -1;
  float gate = 0, follow = 0, lowpass = 0, recentPeak = 0, peakDecay = 0;

  struct HighPass {
    float norm, a1, a2;
    void setup(float k, float damping) {
      norm = 1 / (1 + damping*k + k*k);
      a1 = 2 * (k*k - 1) * norm;
      a2 = (1 - damping*k + k*k) * norm;
    }
    float step(float x, std::array<float, 2>& z) const {
      float y = norm*x + z[0];
      z[0] = z[1] - 2*norm*x - a1*y;
      z[1] = norm*x - a2*y;
      if (std::abs(z[0]) < 1e-20f) z[0] = 0;
      if (std::abs(z[1]) < 1e-20f) z[1] = 0;
      return y;
    }
  } hp1{}, hp2{}, pickHp1{}, pickHp2{};

  static float filter(float x, float& state, float coefficient) {
    state += coefficient * (x - state);
    if (std::abs(state) < 1e-20f) state = 0;
    return state;
  }

public:
  // Keep filter and sustain history, but count-in hits cannot lock out beat one.
  void endCountIn() { nextAllowed=0; }
  void reset(int hz, int gateDb) {
    *this = OnsetDetector{};
    gate = std::pow(10.f, gateDb / 20.f);
    follow = 1.f / (0.020f * hz);
    lowpass = 1.f - std::exp(-(2 * std::numbers::pi_v<float> * 100.f) / hz);
    // Fourth-order Butterworth high-pass, expressed as two biquads.
    // This parallel path is for detection only. Never filter the host output.
    const float k = std::tan(std::numbers::pi_v<float> * 320.f / hz);
    hp1.setup(k, 1.847759f);
    hp2.setup(k, 0.765367f);
    // High-frequency pick-attack path (~1.8 kHz) used only while >320 Hz sustain
    // masks the mid/high band (e.g. ringing electric guitar strings).
    const float kp = std::tan(std::numbers::pi_v<float> * std::min(1800.f, 0.35f * hz) / hz);
    pickHp1.setup(kp, 1.847759f);
    pickHp2.setup(kp, 0.765367f);
    lookback = hz / 500;
    strongWindow = std::max(1, hz / 250);
    peakDecay = std::exp(-1.f / (1.5f * hz));
    // Eight windows span ~33 ms, enough for one cycle of a low B.
    remaining = window = hz / 240;
  }

  template<class T>
  std::int64_t detect(T* const* in, int count, int i, std::int64_t now, int holdoff, float& peak) {
    if (!remaining) {
      wide.advance(index, 1.15f);
      transient.advance(index, 1.60f);
      pick.advance(index, 1.50f);
      index = (index + 1) % wide.peaks.size();
      remaining = window;
    }
    --remaining;
    float level = 0, edge = 0, spark = 0;
    bool recovered = false;
    bool blocked = now < nextAllowed;
    // Allow separated, high-contrast thumb attacks after 50 ms.
    const bool separated = blocked && now >= nextAllowed-holdoff+25*lookback &&
                           now-lastAbove >= 4*lookback;
    // Track a slow-decaying playing level (tau = 1.5 s) so hot DI gain does
    // not turn low-level finger touches and release chatter into false hits.
    // Band scaling (0.16 raw / 0.12 wide / 0.05 transient) keeps -16 dB ghost notes.
    recentPeak *= peakDecay;
    if (recentPeak < 1e-20f) recentPeak = 0;
    const float strongGate = std::max(gate, 0.16f * recentPeak);
    const float wideGate = std::max(gate, 0.12f * recentPeak);
    const float transientGate = std::max(gate, 0.05f * recentPeak);
    const float pickGate = std::max(gate, 0.06f * recentPeak);
    float sampleMax = 0;
    for (int ch = 0; ch < std::min(count, 2); ++ch) {
      float x = static_cast<float>(in[ch][i]);
      const bool finite = std::isfinite(x);
      if (!finite) x = 0;
      const float ax = std::abs(x);
      peak = std::max(peak, ax);
      sampleMax = std::max(sampleMax, ax);
      auto& channel = channels[ch];
      const float low = filter(x, channel.bass, lowpass);
      const float high = hp2.step(hp1.step(x, channel.first), channel.second);
      const float ultra = pickHp2.step(pickHp1.step(x, channel.pickFirst), channel.pickSecond);
      // A cut to silence also excites the filters. Only accept an edge
      // cancelled by opposite polarity if this channel rebounds immediately.
      const bool wasAbove = channel.aboveGate;
      channel.aboveGate = ax >= gate;
      if (channel.aboveGate) lastAbove = now;
      if (ax >= strongGate) lastStrong = now;
      recovered |= channel.possibleNull && channel.aboveGate;
      channel.possibleNull = false;
      if (ax < 0.35f * gate) {
        // Keep the peak history through low passages in a fading note.
        // This history alone cannot confirm a hit.
        if (ax > 0.05f * gate) {
          wide.current = std::max(wide.current, std::abs(x - 0.75f * low));
          transient.current = std::max(transient.current, std::abs(high));
          pick.current = std::max(pick.current, std::abs(ultra));
        }
        channel.possibleNull = wasAbove && finite && !blocked && transient.armed &&
          std::abs(high) >= transient.threshold(transientGate);
        continue;
      }
      level = std::max(level, std::abs(x - 0.75f * low));
      edge = std::max(edge, std::abs(high));
      spark = std::max(spark, std::abs(ultra));
    }
    if (separated && sampleMax >= std::max(2*gate, .6f*recentPeak) &&
        edge >= transient.threshold(transientGate)) blocked=false;
    if (sampleMax > recentPeak) recentPeak = sampleMax;
    const auto broadAt = wide.update(level, wideGate, follow, now, blocked);
    const auto edgeAt = transient.update(edge, transientGate, follow, now, blocked);
    // Engage the 1.8 kHz pick band only when >320 Hz sustain is high relative to
    // broadband sustain, preserving bass rejection without a Bass/Guitar mode switch.
    const bool highSustain = transient.background >= 0.45f * wide.background &&
                             transient.sustained >= 0.10f * recentPeak;
    const auto rawPickAt = pick.update(spark, pickGate, follow, now, blocked);
    const auto pickAt = highSustain ? rawPickAt : -1;
    // Keep the raw-gate check at 1 ms for polarity cancellation. Use a 4 ms
    // strong-level window so 31 Hz low-B zero crossings do not block transients.
    if (!recovered && broadAt < 0 && edgeAt < 0 && pickAt < 0) return -1;
    if (blocked || lastAbove < 0 || now - lastAbove > lookback / 2 ||
        lastStrong < 0 || now - lastStrong > strongWindow) return -1;
    wide.armed = transient.armed = pick.armed = false;
    wide.candidate = transient.candidate = pick.candidate = -1;
    nextAllowed = now + holdoff;
    if (recovered) return now - 1;
    const auto bestAt = pickAt >= 0 ? pickAt : (edgeAt >= 0 ? edgeAt : broadAt);
    return std::max(bestAt, now - lookback);
  }
};
} // namespace bv
