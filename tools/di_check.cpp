// Offline comparison against optional labelled onsets (milliseconds by default).
// Usage: di_check input.wav [0|1|2] [labels.txt] [--gate dB] [--window early,late] [--seconds] [--quiet]
#include "Timing.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

static unsigned little(const unsigned char* b, int n) {
  unsigned v = 0;
  while (n) v = v * 256 + b[--n];
  return v;
}

static bool parseInt(const char* s, int& out) {
  if (!s || !*s) return false;
  char* end = nullptr;
  long v = std::strtol(s, &end, 10);
  if (end == s || *end != '\0' || v < -10000 || v > 10000) return false;
  out = int(v);
  return true;
}

static bool parseWindow(const char* s, double& early, double& late) {
  if (!s || !*s) return false;
  const char* comma = std::strchr(s, ',');
  if (!comma) {
    char* end = nullptr;
    double w = std::strtod(s, &end);
    if (end == s || *end != '\0' || !std::isfinite(w) || w < 0) return false;
    early = -w;
    late = w;
    return true;
  }
  char* end1 = nullptr;
  double a = std::strtod(s, &end1);
  if (end1 != comma || !std::isfinite(a)) return false;
  char* end2 = nullptr;
  double b = std::strtod(comma + 1, &end2);
  if (end2 == comma + 1 || *end2 != '\0' || !std::isfinite(b) || a > b) return false;
  early = a;
  late = b;
  return true;
}

int main(int argc, char** argv) {
  const char* wavPath = nullptr;
  const char* chArg = nullptr;
  const char* labelsPath = nullptr;
  int gateDb = -36;
  double winEarly = -10.0, winLate = 10.0;
  bool seconds = false, quiet = false;
  int positional = 0;

  for (int i = 1; i < argc; ++i) {
    const char* arg = argv[i];
    if (!std::strcmp(arg, "--gate")) {
      if (i + 1 >= argc || !parseInt(argv[++i], gateDb) || gateDb < -60 || gateDb > -6) {
        std::fputs("Invalid --gate value (expected integer in -60..-6).\n", stderr);
        return 2;
      }
    } else if (!std::strcmp(arg, "--window")) {
      if (i + 1 >= argc || !parseWindow(argv[++i], winEarly, winLate)) {
        std::fputs("Invalid --window value (expected ms or early,late).\n", stderr);
        return 2;
      }
    } else if (!std::strcmp(arg, "--seconds")) {
      seconds = true;
    } else if (!std::strcmp(arg, "--quiet")) {
      quiet = true;
    } else if (arg[0] == '-' && arg[1] == '-') {
      std::fprintf(stderr, "Unknown option: %s\n", arg);
      return 2;
    } else {
      if (positional == 0) wavPath = arg;
      else if (positional == 1) chArg = arg;
      else if (positional == 2) labelsPath = arg;
      else {
        std::fputs("di_check file.wav [0|1|2] [labels.txt] [--gate dB] [--window ms|early,late] [--seconds] [--quiet]\n", stderr);
        return 2;
      }
      ++positional;
    }
  }

  if (!wavPath || (chArg && (std::strlen(chArg) != 1 || !std::strchr("012", chArg[0])))) {
    std::fputs("di_check file.wav [0|1|2] [labels.txt] [--gate dB] [--window ms|early,late] [--seconds] [--quiet]\n", stderr);
    return 2;
  }

  FILE* f = std::fopen(wavPath, "rb");
  unsigned char b[16];
  if (!f || fread(b, 1, 12, f) != 12 || memcmp(b, "RIFF", 4) || memcmp(b + 8, "WAVE", 4)) return 2;
  unsigned hz = 0, ch = 0, fmt = 0, bytes = 0, size = 0;
  while (fread(b, 1, 8, f) == 8) {
    unsigned n = little(b + 4, 4);
    if (!memcmp(b, "data", 4)) { size = n; break; }
    if (n > 0x7ffffffe) return 2;
    if (!memcmp(b, "fmt ", 4)) {
      if (n < 16 || fread(b, 1, 16, f) != 16) return 2;
      fmt = little(b, 2);
      ch = little(b + 2, 2);
      hz = little(b + 4, 4);
      unsigned bits = little(b + 14, 2);
      if (bits % 8 || little(b + 12, 2) != ch * (bits / 8)) return 2;
      bytes = bits / 8;
      n -= 16;
    }
    if (fseek(f, long(n + (n & 1)), SEEK_CUR)) return 2;
  }

  bv::Settings settings;
  settings.gateDb = gateDb;
  settings.analysis = chArg ? chArg[0] - '0' : 0;
  if (!size || hz < 8000 || hz > 768000 || !ch || ch > 2 || ch < settings.analysis ||
      !((fmt == 1 && bytes >= 2 && bytes <= 4) || (fmt == 3 && bytes == 4)) || size % (bytes * ch)) {
    std::fputs("Expected mono/stereo PCM16/24/32 or float32 WAV and a valid channel.\n", stderr);
    return 2;
  }

  bv::Input in;
  auto take = in.start(settings);
  std::vector<double> detected;
  if (!quiet) puts("sample,time_ms");
  for (unsigned remaining = size / (ch * bytes); remaining;) {
    unsigned frames = std::min(remaining, 512u);
    float a[2][512];
    float* pair[]{a[0], a[1]};
    for (unsigned i = 0; i < frames; ++i) {
      for (unsigned j = 0; j < ch; ++j) {
        if (fread(b, 1, bytes, f) != bytes) return 2;
        unsigned u = little(b, bytes);
        float x = fmt == 3 ? std::bit_cast<float>(u)
                           : std::bit_cast<int>(u << (32 - bytes * 8)) / 2147483648.f;
        a[j][i] = std::isfinite(x) ? x : 0;
      }
    }
    in.process(hz, pair, ch, frames);
    in.drain(take, [&](bv::Hit h) {
      const double ms = h.sample * 1000.0 / hz;
      detected.push_back(ms);
      if (!quiet) printf("%lld,%.4f\n", (long long)h.sample, ms);
    });
    remaining -= frames;
  }
  fclose(f);
  fprintf(stderr, "detected=%zu\n", detected.size());
  if (!labelsPath) return 0;

  FILE* labelsFile = std::fopen(labelsPath, "r");
  if (!labelsFile) return 2;
  std::vector<double> labels;
  double time = 0, prev = -1;
  while (std::fscanf(labelsFile, "%lf", &time) == 1) {
    const double ms = seconds ? time * 1000.0 : time;
    if (!std::isfinite(ms) || ms < 0 || ms <= prev) {
      std::fclose(labelsFile);
      return 2;
    }
    prev = ms;
    labels.push_back(ms);
  }
  const bool eof = std::feof(labelsFile) != 0;
  std::fclose(labelsFile);
  if (!eof || labels.empty()) return 2;

  std::vector<bool> used(detected.size(), false);
  std::vector<double> errors;
  errors.reserve(labels.size());
  size_t matched = 0, missing = 0;
  double maxError = 0;

  for (double target : labels) {
    const double lo = target + winEarly;
    const double hi = target + winLate;
    size_t bestIdx = detected.size();
    double bestDiff = 0;
    for (size_t i = 0; i < detected.size(); ++i) {
      if (used[i]) continue;
      if (detected[i] < lo) continue;
      if (detected[i] > hi) break;
      const double diff = detected[i] - target;
      if (bestIdx == detected.size() || std::abs(diff) < std::abs(bestDiff)) {
        bestIdx = i;
        bestDiff = diff;
      }
    }
    if (bestIdx < detected.size()) {
      used[bestIdx] = true;
      errors.push_back(bestDiff);
      maxError = std::max(maxError, std::abs(bestDiff));
      ++matched;
    } else {
      ++missing;
    }
  }

  const size_t extra = detected.size() - matched;
  const double precision = detected.empty() ? 0.0 : (100.0 * matched / detected.size());
  const double recall = 100.0 * matched / labels.size();
  const double denom = 2.0 * matched + missing + extra;
  const double f1 = denom > 0 ? (200.0 * matched / denom) : 0.0;

  double meanMs = 0, medianMs = 0, sdMs = 0;
  if (!errors.empty()) {
    double sum = 0;
    for (double e : errors) sum += e;
    meanMs = sum / errors.size();
    double var = 0;
    for (double e : errors) var += (e - meanMs) * (e - meanMs);
    sdMs = std::sqrt(var / errors.size());
    std::sort(errors.begin(), errors.end());
    const size_t mid = errors.size() / 2;
    medianMs = (errors.size() % 2) ? errors[mid] : 0.5 * (errors[mid - 1] + errors[mid]);
  }

  fprintf(stderr,
          "matched=%zu missed=%zu extra=%zu precision=%.2f%% recall=%.2f%% f1=%.2f%% "
          "mean_ms=%+.2f median_ms=%+.2f sd_ms=%.2f max_error_ms=%.4f\n",
          matched, missing, extra, precision, recall, f1, meanMs, medianMs, sdMs, maxError);
  return missing || extra ? 1 : 0;
}
