#pragma once
#include "Playback.h"

namespace mac {
// CoreAudio's HAL presents Float32 buffers. Both interleaved streams and
// separate mono streams occur on USB interfaces. Keep scratch space bounded.
struct Duplex {
  bv::Input& input;
  bv::Mixer mixer;
  std::atomic<int> division{1};
  std::atomic<unsigned> rhythm{0};
  std::atomic<long long> cursor{0};
  unsigned hz=0, monitor=0;

  explicit Duplex(bv::Input& stream):input(stream){}
  void prepare(bv::Playback sound,unsigned rate,int delay) {
    hz=rate;
    cursor=0;
    division=sound.division;
    rhythm=sound.rhythm;
    sound.liveDivision=&division;
    sound.liveRhythm=&rhythm;
    monitor=sound.monitor;
    sound.monitor=0;
    mixer.prepare(sound,hz,hz);
    input.preparePractice(sound.countIn);
    input.reportDelay(delay);
  }

  template<class List>
  void render(const List* in,List* out) {
    // HAL output can be longer than the input, or have unused channels.
    if (out) for (unsigned b=0;b<out->mNumberBuffers;++b) {
      const auto& block=out->mBuffers[b];
      if (block.mData) std::fill_n(static_cast<float*>(block.mData),block.mDataByteSize/sizeof(float),0.f);
    }
    if (!in) return;
    struct Channel { float* data; unsigned stride, length; };
    Channel src[2]{}, dst[2]{};
    unsigned frames=~0u;
    auto map=[&](const List* list,Channel* pair) {
      unsigned n=0;
      if (list) for (unsigned b=0;b<list->mNumberBuffers && n<2;++b) {
        const auto& block=list->mBuffers[b];
        unsigned stride=block.mNumberChannels;
        if (!stride || !block.mData) continue;
        if (list==in) frames=std::min(frames,unsigned(block.mDataByteSize/sizeof(float)/stride));
        for (unsigned i=0;i<stride && n<2;++i)
          pair[n++]={static_cast<float*>(block.mData)+i,stride,unsigned(block.mDataByteSize/sizeof(float)/stride)};
      }
      return n;
    };
    unsigned ni=map(in,src), no=map(out,dst);
    if (!ni) return;
    mixer.beginBlock(frames,0);
    float data[2][256];
    float* channels[]{data[0],data[1]};
    for (unsigned start=0;start<frames;) {
      unsigned size=std::min(256u,frames-start);
      for (unsigned i=0;i<size;++i) {
        float mon=0;
        for (unsigned j=0;j<ni;++j) {
          float x=src[j].data[(start+i)*src[j].stride];
          data[j][i]=std::isfinite(x)?x:0;
          if (monitor&(1u<<j)) mon+=data[j][i];
        }
        float y=std::clamp(.8f*mon+mixer.sample(),-.98f,.98f);
        for (unsigned j=0;j<no;++j)
          if (start+i<dst[j].length) dst[j].data[(start+i)*dst[j].stride]=y;
      }
      input.process(int(hz),channels,int(ni),int(size));
      start+=size;
    }
    cursor.fetch_add(frames,std::memory_order_relaxed);
  }
};
}
