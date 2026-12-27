#include "Timing.h"
#include "HostTime.h"
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <vector>

#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #cond); std::exit(1); } } while (0)
using namespace bv;

void checkDelay(int hz, int block) {
  Input device;
  const auto take = device.start({120, 1, -36, Mode::Measure});
  std::vector<float> a(2*hz), b(2*hz);
  for (int n = 0; n < 5; ++n) {
    int at = 127 + n*hz/3;
    a[at] = 0.8f;
    b[at + int(std::lround((n == 3 ? 95.0 : 12.3)*hz/1000))] = -0.32f;
  }
  for (int i = 0; i < int(a.size()); i += block) {
    float* channels[]{a.data()+i, b.data()+i};
    device.process(hz, channels, 2, std::min(block, int(a.size())-i));
  }
  auto display = device.display(take);
  CHECK(display.state == State::Measured && display.value == 123 && display.phase == 5);
  CHECK(device.display(take+1).state == State::Waiting);
  auto retry = device.start({120, 1, -36, Mode::Measure});
  float* channels[]{a.data(), b.data()};
  device.process(hz, channels, 1, hz);
  CHECK(device.display(retry).state == State::Stereo);
  std::fill(b.begin(), b.end(), 0.f);
  for (int n = 0; n < 5; ++n) b[127 + n*hz/3 + n*hz/100] = 0.5f;
  device.process(hz, channels, 2, hz*2);
  CHECK(device.display(retry).state == State::Unstable);
}

void checkInternal() {
  Input device;
  float data[12000]{};
  float* in[]{data};
  for (int offset : {-250, 0, 250}) {
    std::fill_n(data, 12000, 0.f);
    // Cross a nearest-grid boundary when applying the correction.
    data[6000 + 960 + offset*48/10] = 1;
    auto take = device.start({120, 4, -36, Mode::Internal, offset});
    device.process(48000, in, 1, 12000);
    int n = 0;
    device.drain(take, [&](Hit hit) {
      CHECK(!hit.reference && hit.step == 1 && hit.deltaMs == 20);
      ++n;
    });
    CHECK(n == 1 && device.display(take).phase == 3);
  }
  CHECK(Grid(48000, {240,4}).match(4800,0).step == -2);
}

void checkTransport() {
  Input device;
  auto take = device.start({120, 2, -36, Mode::Host, 100});
  std::array<float, 4800> data{};
  data[672] = 1.f;
  float* input[]{data.data()};
  auto send = [&](Transport t, State state, bool segment) {
    device.process(48000, input, 1, data.size(), t);
    auto display = device.display(take);
    CHECK(display.state == state);
    CHECK(device.readLevel()==10001); // live peak even when transport is paused or missing
    int n = 0;
    device.drain(take, [&](Hit h) {
      CHECK(h.newSegment == segment && !h.reference);
      CHECK(std::abs(h.deltaMs-4.) < 1e-7);
      ++n;
    });
    CHECK(n == int(state == State::Running));
  };
  send({}, State::Missing, false);
  send({0, 100, 0, false}, State::Paused, false);
  send({-1, 100, 0, true}, State::Running, true);
  send({0, 120, 0, true}, State::Running, true);
  send({0, 120, 0, true}, State::Running, true); // loop
  send({}, State::Missing, false);
  send({0, 120, 0, true}, State::Running, true);
  CHECK(device.display(take).value == 1200);
  CHECK((Transport{0, std::numeric_limits<double>::infinity(), 0, true}.state(32) == State::Missing));

  // A new tempo on the next block with continuous PPQ keeps the same segment.
  take = device.start({120, 1, -36, Mode::Host});
  data.fill(0.f);
  data[0] = 1;
  device.process(48000, input, 1, 4800, {0,120,0,true});
  device.process(48000, input, 1, 4800, {0.2,100,0,true});
  int n = 0;
  device.drain(take, [&](Hit h) {
    CHECK(h.newSegment == (n == 0));
    // 100 ms have elapsed at 120 BPM before the new tempo takes effect.
    CHECK(std::abs(h.deltaMs - (n ? 100 : 0)) < 1e-7);
    ++n;
  });
  CHECK(n == 2);
}

void checkTempoBoundaries() {
  constexpr int hz = 48000;
  // Beat zero occurs 10 ms before the 120 -> 60 BPM change. The input
  // arrives 10 ms after it, so a 20 ms latency correction must land on zero.
  for (int block : {1, 32, 127, 1024, 4800}) {
    Analyzer analyzer;
    analyzer.reset(hz, {120,1,-36,Mode::Host,200});
    std::array<float,9600> data{};
    data[5280] = 1;
    int hits = 0;
    for (int i=0; i<9600;) {
      const bool slow = i >= 4800;
      const int n = std::min(block,(slow ? 9600 : 4800)-i);
      const double bpm = slow ? 60 : 120;
      const double ppq = 0.02 + (i-4800)*bpm/(hz*60.);
      float* in[]{data.data()+i};
      analyzer.process(in,1,n,[&](Hit h) {
        CHECK(h.sample == 5280 && h.step == 0 && std::abs(h.deltaMs) < 1e-7);
        ++hits;
      },{ppq,bpm,0,true});
      i += n;
    }
    CHECK(hits == 1);
  }

  // A candidate begins just before the tempo change. Its high gate
  // crosses in the next block. Score the leading edge with its own tempo.
  Analyzer analyzer;
  analyzer.reset(hz,{120,1,-36,Mode::Host});
  std::array<float,4800> x{};
  x.back() = 0.01f;
  float* input[]{x.data()};
  analyzer.process(input,1,4800,[](Hit) { CHECK(false); },{-4799./24000,120,0,true});
  x[0] = 0.2f;
  int hits = 0;
  analyzer.process(input,1,1,[&](Hit h) {
    CHECK(h.sample == 4799 && h.step == 0 && std::abs(h.deltaMs) < 1e-7);
    ++hits;
  },{1./24000,60,0,true});
  CHECK(hits == 1);

  Settings s{120,1,-36,Mode::Host};
  for (double inc : {-0.001, 0.001}) {
    Transport ramp{0,120,inc,true};
    ramp.ppq = -ramp.position(30000,hz);
    HostTimeline track;
    for (int i=0; i<hz; i+=128)
      track.append(i,128,hz,{ramp.position(i,hz),120+i*inc,inc,true});
    for (int delta : {-1200,0,720}) {
      auto h = track.match(30000+delta,hz,s);
      CHECK(h.step == 0 && std::abs(h.deltaMs-delta/48.) < 1e-7);
    }
  }
  // In 0.7 s the first 0.4 beats pass at 240 BPM and the remaining
  // 0.6 beats at 60 BPM. Temporal midpoint is 350 ms, not PPQ 0.5.
  HostTimeline change;
  change.append(0,4800,hz,{0,240,0,true});
  change.append(4800,28800,hz,{0.4,60,0,true});
  CHECK(change.match(12000,hz,s).step == 0);
  CHECK(change.match(19200,hz,s).step == 1);

  HostTimeline busy;
  double ppq = 0;
  for (int i=0; i<100; ++i) {
    const double bpm = i%2 ? 110 : 140;
    busy.append(i*48,48,hz,{ppq,bpm,0,true});
    ppq += bpm/60000;
  }
  s.offset = 1500;
  CHECK(std::isfinite(busy.match(4799,hz,s).deltaMs));
  s.offset = -1500;
  CHECK(std::isfinite(busy.match(4799,hz,s).deltaMs));
}

int main() {
  HostTimeline map;
  map.append(0,96000,48000,{-1,120,0,true});
  Settings s;
  s.setGrid(Settings::swingCode);
  CHECK(map.match(16000,48000,s).step==-1);
  CHECK(map.match(40000,48000,s).step==1);
  CHECK(std::abs(map.match(40000,48000,s).deltaMs)<1e-8);
  CHECK(map.match(33000,48000,s).step==1);
  s.setGrid(3);
  CHECK(map.match(32000,48000,s).step==1);
  CHECK(std::abs(map.match(32000,48000,s).deltaMs)<1e-8);
  for (int hz : {44100, 48000, 96000})
    for (int block : {32, 127, 512, 1024}) checkDelay(hz, block);
  checkInternal();
  checkTransport();
  checkTempoBoundaries();
#ifdef BV_TEST_HOST
  clap_process data{};
  clap_event_transport t{};
  data.transport = &t;
  t.flags = CLAP_TRANSPORT_HAS_TEMPO | CLAP_TRANSPORT_IS_PLAYING;
  t.tempo = 120;
  CHECK(readClap(data).state(512) == State::Missing);
  t.flags |= CLAP_TRANSPORT_HAS_BEATS_TIMELINE;
  t.song_pos_beats = -CLAP_BEATTIME_FACTOR;
  t.tempo_inc = 0.001;
  auto host = readClap(data);
  CHECK(host.ppq == -1 && host.playing && host.bpm == 120);
  CHECK(std::abs(host.position(1000,48000) + 1 - 120499.5/2880000.) < 1e-12);
  clap_input_events_t events{&t, [](const clap_input_events_t*) { return 1u; },
    [](const clap_input_events_t* e, uint32_t) { return static_cast<const clap_event_header_t*>(e->ctx); }};
  data.in_events = &events;
  t.header = {sizeof(t), 42, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_TRANSPORT, 0};
  CHECK(readClap(data).state(512) == State::Missing);
  using Context = Steinberg::Vst::ProcessContext;
  Context ctx{};
  ctx.tempo = 112.5;
  ctx.projectTimeMusic = 23.25;
  ctx.state = Context::kTempoValid | Context::kPlaying;
  CHECK(readVst(&ctx).state(32) == State::Missing);
  ctx.state |= Context::kProjectTimeMusicValid;
  host = readVst(&ctx);
  CHECK(host.playing && host.ppq == 23.25 && host.bpm == 112.5);
  CHECK(readVst(nullptr).state(32) == State::Missing);
#endif
}
