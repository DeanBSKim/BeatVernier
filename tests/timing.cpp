#include "Timing.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <limits>

#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #cond); std::exit(1); } } while (0)

using namespace bv;

void checkGrid() {
  std::int64_t tested = 0;
  for (int hz : {44100, 48000, 96000}) {
    for (int bpm : {40, 73, 119, 120, 137, 199, 240}) {
      for (int div : {1, 2, 4}) {
        Grid g(hz, {bpm, div});
        for (int i = 0; i <= 1440 * bpm * div; ++i) {
          auto pos = g.position(i);
          auto error = pos * bpm * div - std::int64_t(i) * hz * 60;
          CHECK(std::abs(error) * 2 <= bpm * div);
          const auto h = g.match(1001, 1001 + pos);
          CHECK(h.step == i && h.deltaMs == 0);
          ++tested;
        }
      }
    }
  }
  std::printf("%lld positions checked over 24h per grid\n", (long long)tested);
}

void checkInput(int hz, int block) {
  // Start at a non-aligned origin. Include opposite polarities, skipped beats,
  // a quiet floor and a second edge 5 ms after each attack.
  Settings s{137, 2, -36};
  const int start = 1023;
  std::vector<float> a(3*hz, 0.0002f), b(a.size());
  const int steps[]{0, 1, 2, 4, 5, 7, 9};
  const int ms[]{0, -15, 25, -8, 0, 5, -2};
  std::vector<int> expected;
  for (int i = 0; i < 7; ++i) {
    int at = start + std::lround(steps[i] * hz * 30. / s.bpm + ms[i] * hz / 1000.);
    a[at] = i % 2 ? 0 : -0.4f;
    b[at] = 0.4f;
    b[at+hz/200] = -0.35f;
    expected.push_back(at);
  }
  Input device;
  unsigned take = device.start(s);
  for (int i = 0; i < int(a.size()); i += block) {
    float* channels[]{a.data()+i, b.data()+i};
    device.process(hz, channels, 2, std::min(block, int(a.size())-i));
  }
  CHECK(!device.lost(take) && device.readLevel() == 4001);
  int index = 0;
  device.drain(take, [&](Hit hit) {
    CHECK(index < 7 && hit.sample == expected[index]);
    CHECK(hit.reference == (index == 0));
    CHECK(hit.step == steps[index]);
    CHECK(std::abs(hit.deltaMs - ms[index]) <= 1000./hz);
    ++index;
  });
  CHECK(index == 7);
}

void checkDetector() {
  Analyzer analyzer;
  analyzer.reset(48000, {240, 4});
  std::vector<double> data(48000);
  for (int i = 0; i < 16; ++i) data[i*3000] = -0.25;
  double* in[]{data.data()};
  int n = 0;
  analyzer.process(in, 1, data.size(), [&](Hit hit) {
    CHECK(hit.sample == 3000*n && hit.deltaMs == 0);
    ++n;
  });
  CHECK(n == 16);
  analyzer.reset(48000, {});
  std::fill(data.begin(), data.end(), 0.002);
  data[42] = std::numeric_limits<double>::quiet_NaN();
  analyzer.process(in, 1, data.size(), [](Hit) { CHECK(false); });
  // A rising edge across two buffers, followed by a long held level.
  std::fill(data.begin(), data.end(), 0.23);
  data[0] = 0.01;
  analyzer.process(in, 1, 1, [](Hit) { CHECK(false); });
  ++in[0];
  n = 0;
  analyzer.process(in, 1, data.size()-1, [&](Hit h) {
    CHECK(h.sample == 48000 && h.reference);
    ++n;
  });
  CHECK(n == 1);
}

void checkNoiseMeter() {
  for (int hz : {44100,48000,96000,44101}) {
    Input input;
    Settings mic;
    mic.selectMic(true);
    // The louder channel sets the gate. A 50 ms click, a non-finite sample
    // and the partial final block must not bias the result.
    auto take = input.start(mic,true);
    std::vector<float> l(hz*3+128,.002f), r(l.size(),.023f);
    std::fill_n(l.begin(),hz/20,.95f);
    l[hz] = std::numeric_limits<float>::quiet_NaN();
    const int last = 3*hz-1;
    for (int i=0; i<last; i+=127) {
      float* in[]{l.data()+i,r.data()+i};
      input.process(hz,in,2,std::min(last-i,127));
    }
    CHECK(input.display(take).state == State::Running);
    float* final[]{l.data()+last,r.data()+last};
    input.process(hz,final,2,128);
    const auto result = input.display(take);
    CHECK(result.state == State::Measured && result.phase == 5 && result.value == 32);
    input.drain(take,[](Hit) { CHECK(false); });
    mic.gateDb = NoiseMeter::gateDb(-result.value);
    CHECK(mic.gateDb == -23);
    take = input.start(mic);
    // Ten seconds of the measured noise, then eight isolated peaks.
    std::vector<float> x(hz*14);
    unsigned rnd = 4;
    for (float& v : x) {
      rnd = 1664525u*rnd + 1013904223u;
      v = (int(rnd>>16)-32768)*.023f/32768;
    }
    for (int j=0; j<8; ++j) x[10*hz+j*hz/2] = .3f;
    float* in[]{x.data()};
    input.process(hz,in,1,int(x.size()));
    int hits = 0;
    input.drain(take,[&](Hit h){ CHECK(h.sample==10*hz+hits*hz/2); ++hits; });
    CHECK(hits==8);
  }
}

void checkSessions() {
  Input device;
  std::array<float, 4800> data{};
  float* in[]{data.data()};
  data[0] = 0.1f;
  auto send = [&](int hz) { device.process(hz, in, 1, data.size()); };
  auto take = device.start({});
  for (int i = 0; i < 257; ++i) send(48000);
  CHECK(device.lost(take));
  device.stop();
  take = device.start({120, 1, -6});
  send(48000);
  device.drain(take, [](Hit) { CHECK(false); });
  take = device.start({});
  send(48000);
  send(44100);
  device.resetAudio();
  send(44100);
  device.stop();
  send(44100);
  int count = 0;
  device.drain(take, [&](Hit h) {
    CHECK(h.reference && h.sample == 0);
    ++count;
  });
  CHECK(count == 3 && !device.lost(take));
}

int main() {
  checkGrid();
  for (int hz : {44100, 48000, 96000})
    for (int block : {1, 32, 64, 127, 128, 256, 512, 1024}) checkInput(hz, block);
  checkDetector();
  checkSessions();
  checkNoiseMeter();
}
