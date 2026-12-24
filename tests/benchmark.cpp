#include <chrono>
#include <cstdio>
#include "Timing.h"
int main() {
  for (int rate : {48000,96000}) {
    bv::Input input;
    unsigned take=input.start({120,4,-36,bv::Mode::Host,100});
    std::array<float,128> x{}, y{};
    unsigned state = 17;
    for(int i=0;i<128;i++){
      state=state*1664525u+1013904223u;
      x[i]=float(int(state>>16)-32768)*0.0000001f;
      y[i]=-x[i];
    }
    float* in[]{x.data(),y.data()};
    int n=0;
    auto start=std::chrono::steady_clock::now();
    for(int i=0;i<rate*120;i+=128){
      x[0] = i%16384 ? 0.001f : 0.25f;
      input.process(rate,in,2,128,{i*2./rate,120,0,true});
      input.drain(take,[&](bv::Hit){++n;});
    }
    double seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    printf("%d Hz %d events, %.4fs/120s %.3f%% of a core\n",rate,n,seconds,seconds/1.2);
  }
}
