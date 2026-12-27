#include "Timing.h"
#include <cstdio>
#include <cstdlib>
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
}
