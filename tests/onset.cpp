#include "Timing.h"
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <numbers>
#include <vector>

#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #cond); std::exit(1); } } while (0)

namespace {
enum class Probe { Impulse, Fast, Slow, Cut, Tail };

// A deterministic, in-memory detector test. The first 50 ms are warm-up.
// The time index of the added perturbation is independent of the detector.
void sweep(Probe probe, const char* name) {
  int cases = 0, found = 0, extra = 0;
  double worst = 0;
  for (int hz : {44100, 48000, 96000}) {
    std::vector<float> values(hz/4);
    const int at = hz/6 + 11;
    for (int f : {31, 41, 55, 73, 98, 110}) {
      for (int phase=0; phase<12; ++phase) {
        for (int sign : {-1,1}) {
          for (int j=0; j<int(values.size()); ++j) {
            const double t = double(j)/hz;
            values[j] = float(0.35 * std::sin(2*std::numbers::pi*(f*t + phase/12.)) * std::exp(-2*t));
          }
          if (probe == Probe::Impulse) values[at] += sign * 0.12f;
          if (probe == Probe::Cut) std::fill(values.begin()+at,values.end(),0.f);
          if (probe == Probe::Fast || probe == Probe::Slow) {
            const double rise = probe == Probe::Fast ? 0.15 : 0.6;
            for (int k=0; k<hz/100; ++k) {
              const double ms = 1000.*k/hz;
              values[at+k] += float(sign * 0.12 * std::min(1.,ms/rise) * std::exp(-ms/2.));
            }
          }
          bv::Analyzer analyzer;
          analyzer.reset(hz,{120,4,-36,bv::Mode::Internal});
          bool seen = false;
          constexpr int blocks[]{1,32,127,256,512,1024};
          const int block = blocks[cases++ % 6];
          for (int i=0; i<int(values.size()); i+=block) {
            float* in[]{values.data()+i};
            analyzer.process(in,1,std::min(block,int(values.size())-i),[&](bv::Hit h) {
              if (h.sample < hz/20) return;
              const double error = std::abs(h.sample-at)*1000./hz;
              if (seen || error > 5 || probe == Probe::Cut || probe == Probe::Tail) {
                ++extra;
                return;
              }
              ++found;
              seen = true;
              worst = std::max(worst,error);
            });
          }
        }
      }
    }
  }
  std::printf("%s: %d cases, %d detected, %d unexpected, max error %.4f ms\n",
              name,cases,found,extra,worst);
  CHECK(found == (probe == Probe::Cut || probe == Probe::Tail ? 0 : cases));
  CHECK(extra == 0 && worst <= (probe == Probe::Impulse ? 0 : 0.5));
}

void checkNoise() {
  // A high-pass filter may briefly overshoot even if all raw samples
  // are below -36 dBFS. Include cold starts at multiple amplitudes.
  unsigned state = 25;
  for (float amp : {0.002f, 0.005f, 0.010f, 0.012f, 0.014f, 0.015f}) {
    for (int run=0; run<24; ++run) {
      bv::Analyzer analyzer;
      analyzer.reset(48000,{});
      std::array<float,128> x{};
      float* in[]{x.data()};
      for (int i=0; i<48000; i+=128) {
        for (float& v : x) {
          state = state*1664525u + 1013904223u;
          v = float(int(state>>16)-32768)*amp/32768.f;
        }
        analyzer.process(in,1,128,[](bv::Hit) { CHECK(false); });
      }
    }
  }
}

void harmonics() {
  // Reproduce the 28 detections on a single two-second low E. Also cover
  // decaying notes, a lower B and a brighter tail near the noise gate.
  for (int hz : {44100,48000,96000}) {
    for (double f : {30.87,41.2,82.0}) {
      for (int decay : {0,2}) {
        std::vector<float> data(hz * 2);
        const int harmonics = f == 82 ? 10 : 5;
        float peak = 0;
        for (int i=0; i<int(data.size()); ++i) {
          for (int n=1; n<=harmonics; ++n)
            data[i] += float(std::cos(2*std::numbers::pi*f*n*i/hz)/n);
          data[i] *= float(std::exp(-decay * double(i)/hz));
          peak = std::max(peak,std::abs(data[i]));
        }
        for (auto& x : data) x *= .4f/peak;
        for (int gate : {-36,-30,-24}) {
          bv::Analyzer a;
          a.reset(hz,{100,1,gate,bv::Mode::Internal});
          int hits = 0;
          for (int i=0; i<int(data.size()); i+=127) {
            float* in[]{data.data()+i};
            a.process(in,1,std::min(127,int(data.size())-i),[&](bv::Hit h) {
              CHECK(h.sample == 0);
              ++hits;
            });
          }
          CHECK(hits == 1);
        }
      }
    }
  }
  // A new transient on the sustained note must still count immediately.
  std::vector<float> data(48000);
  for (int i=0; i<48000; ++i) {
    for (int n=1; n<=5; ++n)
      data[i] += float(.10*std::cos(2*std::numbers::pi*41.2*n*i/48000)/n);
    if (i%3000 == 0) data[i] += .14f;
  }
  bv::Analyzer a;
  a.reset(48000,{240,4,-36,bv::Mode::Internal});
  float* in[]{data.data()};
  int hits = 0;
  a.process(in,1,48000,[&](bv::Hit h){ CHECK(h.sample == 3000*hits); ++hits; });
  CHECK(hits == 16);
}

void boundary() {
  // At 240 BPM, the refractory period ends at frame 1800. A prior
  // spurious edge must neither produce a hit nor move that boundary.
  bv::Analyzer a;
  a.reset(48000,{240,4});
  std::array<float,4200> x{};
  x[0] = x[500] = x[1800] = x[3600] = 0.5f;
  int hits = 0;
  for (auto& v : x) {
    float* in[]{&v};
    a.process(in,1,1,[&](bv::Hit h) { CHECK(h.sample == 1800*hits); ++hits; });
  }
  CHECK(hits == 3);
}

int runDynamicPair(int hz, float loudAmp, float secondAmp, double gapSec, bool noiseLike) {
  std::vector<float> x(size_t((gapSec + 0.5) * hz), 0.f);
  const int noteLen = int(0.18 * hz);
  float pk1 = 0;
  for (int i = 0; i < noteLen; ++i) {
    const double t = double(i) / hz;
    const double env = std::min(1.0, t / 0.002) * std::exp(-t / 0.06);
    double s = 0;
    for (int h = 1; h <= 5; ++h) s += std::sin(2 * std::numbers::pi * 41.2 * h * t) / h;
    x[i] = float(env * s);
    pk1 = std::max(pk1, std::abs(x[i]));
  }
  for (int i = 0; i < noteLen; ++i) x[i] *= loudAmp / pk1;

  const int at2 = int(gapSec * hz);
  if (noiseLike) {
    unsigned rng = 12345;
    const int burstLen = int(0.02 * hz);
    for (int i = 0; i < burstLen; ++i) {
      rng = rng * 1664525u + 1013904223u;
      const double env = std::sin(std::numbers::pi * i / burstLen);
      x[at2 + i] += float(secondAmp * env * (int(rng >> 16) - 32768) / 32768.0);
    }
  } else {
    std::vector<float> n2(noteLen);
    float pk2 = 0;
    for (int i = 0; i < noteLen; ++i) {
      const double t = double(i) / hz;
      const double env = std::min(1.0, t / 0.002) * std::exp(-t / 0.06);
      double s = 0;
      for (int h = 1; h <= 5; ++h) s += std::sin(2 * std::numbers::pi * 55.0 * h * t) / h;
      n2[i] = float(env * s);
      pk2 = std::max(pk2, std::abs(n2[i]));
    }
    for (int i = 0; i < noteLen; ++i) x[at2 + i] += secondAmp * n2[i] / pk2;
  }

  bv::Analyzer a;
  a.reset(hz, {120, 4, -36, bv::Mode::Internal});
  int hits = 0;
  for (int i = 0; i < int(x.size()); i += 128) {
    float* in[]{x.data() + i};
    a.process(in, 1, std::min(128, int(x.size()) - i), [&](bv::Hit) { ++hits; });
  }
  return hits;
}

void dynamicFloor() {
  for (int hz : {44100, 48000, 96000}) {
    // Hot DI note (-6 dBFS) followed 250 ms later by -14 dB and -16 dB ghost notes.
    CHECK(runDynamicPair(hz, 0.50f, 0.10f, 0.25, false) == 2);
    CHECK(runDynamicPair(hz, 0.50f, 0.079f, 0.25, false) == 2);
    // Low-level finger-touch / release noise bursts (-22 dB and -18 dB relative).
    CHECK(runDynamicPair(hz, 0.50f, 0.040f, 0.25, true) == 1);
    CHECK(runDynamicPair(hz, 0.50f, 0.063f, 0.25, true) == 1);
    // After 3.0 s of decay (tau = 1.5 s), a quiet -30 dBFS note is re-acquired.
    CHECK(runDynamicPair(hz, 0.50f, 0.0316f, 3.0, false) == 2);

    // Non-finite samples must not poison recentPeak.
    std::vector<float> x(hz, 0.f);
    x[0] = 0.25f;
    x[hz / 4] = std::numeric_limits<float>::quiet_NaN();
    x[hz / 4 + 1] = std::numeric_limits<float>::infinity();
    x[hz / 2] = 0.25f;
    bv::Analyzer a;
    a.reset(hz, {120, 4, -36, bv::Mode::Internal});
    int hits = 0;
    for (int i = 0; i < int(x.size()); i += 128) {
      float* in[]{x.data() + i};
      a.process(in, 1, std::min(128, int(x.size()) - i), [&](bv::Hit) { ++hits; });
    }
    CHECK(hits == 2);
  }
}

void guitarHighSustain() {
  for (int hz : {44100, 48000, 96000}) {
    const int n = int(0.6 * hz);
    const int at = int(0.25 * hz);
    auto run = [&](const std::vector<float>& buf, std::int64_t* secondAt = nullptr) {
      bv::Analyzer a;
      a.reset(hz, {120, 4, -36, bv::Mode::Internal});
      int hits = 0;
      for (int i = 0; i < int(buf.size()); i += 128) {
        float* in[]{const_cast<float*>(buf.data()) + i};
        a.process(in, 1, std::min(128, int(buf.size()) - i), [&](bv::Hit h) {
          if (hits == 1 && secondAt) *secondAt = h.sample;
          ++hits;
        });
      }
      return hits;
    };

    // 1) Ringing guitar sustain (>320 Hz) alone must emit only the initial hit.
    std::vector<float> sustain(n);
    for (int i = 0; i < n; ++i) {
      const double t = double(i) / hz;
      const double env = std::exp(-0.5 * t);
      sustain[i] = float(env * (0.14 * std::sin(2 * std::numbers::pi * 440.0 * t) +
                                0.14 * std::sin(2 * std::numbers::pi * 659.0 * t)));
    }
    CHECK(run(sustain) == 1);

    // 2) Same >320 Hz sustain with a sharp 2.6 kHz pick transient + soft 523 Hz note at 0.25 s.
    std::vector<float> picked = sustain;
    for (int i = at; i < n; ++i) {
      const double t2 = double(i - at) / hz;
      const double click = 0.08 * std::exp(-t2 / 0.0025) * std::sin(2 * std::numbers::pi * 2600.0 * t2);
      const double tone = 0.08 * std::exp(-1.5 * t2) * std::sin(2 * std::numbers::pi * 523.0 * t2);
      picked[i] += float(click + tone);
    }
    std::int64_t secondSample = -1;
    CHECK(run(picked, &secondSample) == 2);
    CHECK(std::abs(secondSample - at) * 1000.0 / hz <= 3.0);

    // 3) Low bass sustain (41.2 Hz) + smooth 2.6 kHz fret-rub burst must stay rejected.
    std::vector<float> bass(n);
    for (int i = 0; i < n; ++i) {
      const double t = double(i) / hz;
      bass[i] = float(0.40 * std::exp(-0.5 * t) * std::sin(2 * std::numbers::pi * 41.2 * t));
    }
    const int rubLen = int(0.02 * hz);
    for (int i = 0; i < rubLen && at + i < n; ++i) {
      const double t2 = double(i) / hz;
      bass[at + i] += float(0.015 * std::sin(std::numbers::pi * t2 / 0.02) *
                            std::sin(2 * std::numbers::pi * 2600.0 * t2));
    }
    CHECK(run(bass) == 1);
  }

  // 4) Low sample rate stability (8 kHz clamps pick HPF safely below Nyquist).
  std::vector<float> lowRate(8000, 0.f);
  lowRate[100] = 0.4f;
  lowRate[4100] = 0.4f;
  bv::Analyzer a;
  a.reset(8000, {120, 4, -36, bv::Mode::Internal});
  int hits = 0;
  for (int i = 0; i < int(lowRate.size()); i += 128) {
    float* in[]{lowRate.data() + i};
    a.process(in, 1, std::min(128, int(lowRate.size()) - i), [&](bv::Hit) { ++hits; });
  }
  CHECK(hits == 2);
}
}

int main() {
  sweep(Probe::Impulse,"impulse");
  sweep(Probe::Fast,"0.15 ms rise");
  sweep(Probe::Slow,"0.60 ms rise");
  sweep(Probe::Cut,"cut to zero");
  sweep(Probe::Tail,"tail only");
  checkNoise();
  boundary();
  harmonics();
  dynamicFloor();
  guitarHighSustain();
}
