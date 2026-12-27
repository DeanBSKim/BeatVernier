// Offline comparison against optional hand-labelled onsets, in milliseconds.
// Usage: di_check input.wav [channel 0/1/2] [labels.txt] > detected.csv
#include "Timing.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <bit>
#include <vector>

static unsigned little(const unsigned char* b,int n) {
  unsigned v=0;
  while(n) v=v*256+b[--n];
  return v;
}

int main(int argc,char** argv) {
  if(argc<2 || argc>4 || (argc>=3 && (std::strlen(argv[2])!=1 || !std::strchr("012",argv[2][0])))) {
    std::fputs("di_check file.wav [0|1|2] [labels_ms.txt]\n",stderr);
    return 2;
  }
  FILE* f=std::fopen(argv[1],"rb");
  unsigned char b[16];
  if (!f || fread(b,1,12,f)!=12 || memcmp(b,"RIFF",4) || memcmp(b+8,"WAVE",4)) return 2;
  unsigned hz=0,ch=0,fmt=0,bytes=0,size=0;
  while(fread(b,1,8,f)==8) {
    unsigned n=little(b+4,4);
    if (!memcmp(b,"data",4)) { size=n; break; }
    if (n>0x7ffffffe) return 2;
    if (!memcmp(b,"fmt ",4)) {
      if (n<16 || fread(b,1,16,f)!=16) return 2;
      fmt=little(b,2); ch=little(b+2,2); hz=little(b+4,4);
      unsigned bits=little(b+14,2);
      if (bits%8 || little(b+12,2)!=ch*(bits/8)) return 2;
      bytes=bits/8;
      n-=16;
    }
    if (fseek(f,long(n+(n&1)),SEEK_CUR)) return 2;
  }
  bv::Settings settings;
  settings.analysis=argc>=3 ? argv[2][0]-'0' : 0;
  if (!size || hz<8000 || hz>768000 || !ch || ch>2 || ch<settings.analysis ||
      !((fmt==1 && bytes>=2 && bytes<=4) || (fmt==3 && bytes==4)) || size%(bytes*ch)) {
    std::fputs("Expected mono/stereo PCM16/24/32 or float32 WAV and a valid channel.\n",stderr);
    return 2;
  }
  bv::Input in;
  auto take=in.start(settings);
  std::vector<double> detected;
  puts("sample,time_ms");
  for (unsigned remaining=size/(ch*bytes);remaining;) {
    unsigned frames=std::min(remaining,512u);
    float a[2][512];
    float* pair[]{a[0],a[1]};
    for (unsigned i=0;i<frames;++i) for(unsigned j=0;j<ch;++j) {
      if (fread(b,1,bytes,f)!=bytes) return 2;
      unsigned u=little(b,bytes);
      float x=fmt==3 ? std::bit_cast<float>(u) : std::bit_cast<int>(u<<(32-bytes*8))/2147483648.f;
      a[j][i]=std::isfinite(x)?x:0;
    }
    in.process(hz,pair,ch,frames);
    in.drain(take,[&](bv::Hit h){
      detected.push_back(h.sample*1000./hz);
      printf("%lld,%.4f\n",(long long)h.sample,detected.back());
    });
    remaining-=frames;
  }
  fclose(f);
  fprintf(stderr,"detected=%zu\n",detected.size());
  if (argc<4) return 0;
  FILE* labels=fopen(argv[3],"r");
  if (!labels) return 2;
  double time,prev=-1,maxError=0;
  size_t i=0,matched=0,missing=0;
  while(fscanf(labels,"%lf",&time)==1) {
    if (!std::isfinite(time) || time<0 || time<=prev) return 2;
    prev=time;
    while (i<detected.size() && detected[i]<time-10.) ++i;
    if (i<detected.size() && detected[i]<=time+10.) {
      maxError=std::max(maxError,std::abs(time-detected[i++]));
      ++matched;
    } else ++missing;
  }
  if (!feof(labels) || prev<0) return 2;
  fclose(labels);
  fprintf(stderr,"matched=%zu missed=%zu extra=%zu max_error_ms=%.4f\n",
          matched,missing,detected.size()-matched,maxError);
  return missing || detected.size()!=matched;
}
