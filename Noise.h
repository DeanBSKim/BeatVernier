#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace bv {
// Independent of onset detection. Collect 60 peaks in 3 seconds of audio,
// ignoring short isolated noises (e.g. releasing the mouse button).
class NoiseMeter {
  std::array<unsigned, 121> histogram{};
  int samples = 0, windows = 0;
  float peak = 0;
public:
  static constexpr int silent = -120;
  int floorDb = silent;
  bool done() const { return windows == 60; }
  unsigned progress() const { return windows / 12; }
  // Leave at least 9 dB above the room and 12 dB of headroom for attacks.
  bool usable() const { return done() && floorDb > silent && floorDb <= -21; }
  static int gateDb(int db) { return std::max(-36, db + 9); }

  template<class T>
  float process(T* const* in, int channels, int frames, int hz) {
    float level = 0;
    for (int i=0; i<frames && !done(); ++i) {
      for (int ch=0; ch<std::min(2,channels); ++ch) {
        const float x = float(in[ch][i]);
        if (std::isfinite(x)) peak = std::max(peak, std::abs(x));
      }
      level = std::max(level, peak);
      // Compare absolute sample positions so even odd rates take exactly 3 s.
      if (++samples * 20 < (windows + 1) * hz) continue;
      const int db = int(std::ceil(20.f * std::log10(std::clamp(peak, 1e-6f, 1.f))));
      ++histogram[std::clamp(db, silent, 0) - silent];
      peak = 0;
      if (++windows == 60) {
        unsigned total = 0;
        for (auto n : histogram) {
          total += n;
          if (total >= 54) break;
          ++floorDb;
        }
      }
    }
    return level;
  }
};
} // namespace bv
