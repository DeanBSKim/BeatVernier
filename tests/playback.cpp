#include "Playback.h"
#include <cstdio>
#include <cstdlib>
#include <limits>

#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #cond); std::exit(1); } } while (0)

// Reproduce the user's 48 kHz / 480-frame packets and 1056-frame
// endpoint buffer. This measures sample placement, not physical latency.
void checkLatency(unsigned period) {
  bv::Mixer m;
  m.prepare({1,0,120},48000,48000,period,period);
  const unsigned target = bv::renderTarget(1056,period);
  std::array<float,480> buf{};
  float* ch[]{buf.data()};
  unsigned matches=0;
  for (unsigned k=0;k<100;++k) {
    buf[10] = k==40 ? .3f : 0.f;
    m.push(ch,1,period);
    const unsigned n = k ? period : target;
    m.beginBlock(n,target-n);
    for (unsigned i=0;i<n;++i) {
      const auto frame = m.rendered();
      if (m.sample()>.1f) {
        CHECK(frame==40*period+10+period/2);
        ++matches;
      }
    }
  }
  CHECK(matches==1 && !m.dropped && !m.trimmed && !m.starved);
  // After a burst never play the entire backlog. Preserve recent audio.
  for (int i=0;i<6;++i) m.push(ch,1,period);
  m.beginBlock(period,target-period);
  CHECK(m.trimmed==4*period && m.maxQueue==period);
  for (unsigned i=0;i<period;++i) m.sample();
  m.beginBlock(period,target-period);
  for (unsigned i=0;i<period;++i) m.sample();
  m.beginBlock(period,target-period);
  CHECK(m.starved==1);
  for (unsigned i=0;i<period;++i) CHECK(m.sample()==0);
  buf[0]=.3f;
  m.push(ch,1,period);
  m.beginBlock(period,target-period);
  CHECK(m.sample()>.1f);
}

int main() {
  CHECK(bv::shortPeriodFrames(48000,480,48,96,480)==144);
  CHECK(bv::shortPeriodFrames(44100,441,1,220,441)==220);
  CHECK(bv::shortPeriodFrames(48000,480,0,96,480)==0);
  CHECK(bv::shortPeriodFrames(48000,480,48,480,480)==0);
  CHECK(bv::renderTarget(480,480)==480);
  checkLatency(480);
  checkLatency(144);
  bv::Mixer mix;
  for (int hz : {44100,48000,96000}) {
    for (int bpm : {40,120,137,240}) {
      mix.prepare({0,.2f,bpm},48000,hz);
      for (int beat=0; beat<24; ++beat) {
        const auto end = std::llround((beat+1)*60.*hz/bpm);
        float peak = 0;
        for (int age=0; mix.rendered()<end; ++age) {
          const float x = std::abs(mix.sample());
          CHECK(mix.clicks() == beat+1);
          if (age==1) CHECK(x>0);
          if (age>=hz*12/1000) CHECK(x==0);
          peak = std::max(peak,x);
        }
        CHECK(beat%4 ? peak>.10f && peak<=.15f : peak>.17f && peak<=.20f);
      }
    }
  }

  std::array<float,960> a{}, b{};
  float* in[]{a.data(),b.data()};
  a.fill(.25f);
  b.fill(-.125f);
  for (unsigned mask : {0,1,2,3}) {
    mix.prepare({mask,0,120},48000,48000);
    mix.push(in,2,960);
    for (int i=0;i<960;++i) {
      const float expected = (mask&1 ? .2f : 0.f) - (mask&2 ? .1f : 0.f);
      CHECK(std::abs(mix.sample()-expected) < 1e-6f);
    }
    CHECK(mix.sample()==0 && mix.clicks()==0);
    CHECK(mix.starved==(mask ? 1u : 0u));
  }

  // Continuous offline duplex with different device rates.
  for (unsigned hz : {44100,48000,96000}) {
    mix.prepare({1,0,120},48000,hz);
    mix.push(in,1,480);
    for (int block=0;block<500;++block) {
      mix.push(in,1,480);
      mix.beginBlock(hz/100,0);
      for (unsigned i=0;i<hz/100;++i) CHECK(std::abs(mix.sample()-.2f)<1e-6f);
    }
    CHECK(!mix.starved && !mix.dropped);
  }
  mix.prepare({3,.2f,120},48000,48000);
  a.fill(1.f);
  b.fill(1.f);
  a[0] = std::numeric_limits<float>::quiet_NaN();
  for (int i=0;i<6;++i) mix.push(in,2,960);
  CHECK(mix.dropped>0);
  for (int i=0;i<48000;++i) CHECK(std::abs(mix.sample())<=.98f);
  CHECK(mix.clicks()==2);
  mix.prepare({},48000,48000);
  CHECK(mix.sample()==0 && mix.clicks()==0 && !mix.dropped && !mix.starved);
}
