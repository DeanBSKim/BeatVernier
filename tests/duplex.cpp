#include "macos/Duplex.h"
#include <cstdio>
struct Buffer {unsigned mNumberChannels,mDataByteSize;void* mData;};
struct List {unsigned mNumberBuffers;Buffer mBuffers[2];};
int main() {
  bv::Input input;
  mac::Duplex io(input);
  bv::Settings settings;
  settings.analysis=2;
  settings.mode=bv::Mode::Internal;
  settings.autoDelay=true;
  auto take=input.start(settings);
  io.prepare({1,0,120},48000,80);
  float stereo[1024]{},a[512]{},b[512]{};
  stereo[50]=.5f;
  stereo[769]=.75f;
  List in{1,{{2,sizeof stereo,stereo}}},out{2,{{1,sizeof a,a},{1,sizeof b,b}}};
  io.render(&in,&out);
  int hits=0;
  input.drain(take,[&](bv::Hit h){if(h.sample==384 && h.deltaMs==0) ++hits;});
  if (hits!=1 || io.cursor!=512 || a[25]!=.4f || a[384] || b[25]!=a[25]) return 1;
  io.render(&out,&in);
  if (stereo[50]!=a[25]*.8f || stereo[51]!=stereo[50] || stereo[769]!=0) return 2;
  // Short and absent output buffers must not shorten the input clock.
  out.mBuffers[0].mDataByteSize=8;
  out.mBuffers[1].mDataByteSize=0;
  io.render(&in,&out);
  if (io.cursor!=1536) return 3;
  a[0]=a[1]=1.f;
  io.render<List>(nullptr,&out);
  if (a[0] || a[1]) return 4;
  puts("PASS duplex routing");
}
