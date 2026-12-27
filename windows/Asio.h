#pragma once
#include "Playback.h"
#include <windows.h>
#include <audioclient.h>
#include <wrl/client.h>
#include <cstring>
#include <string>
#include <vector>

namespace win::asio {
// Win64 ASIO 2 driver ABI. ASIO drivers are in-process COM servers using
// their class ID as the interface ID. No SDK loader or driver is bundled.
static_assert(sizeof(void*) == 8);
#pragma pack(push,4)
struct Port { long index, input, active, group, type; char name[32]; };
struct Buffers { long input, channel; void* half[2]; };
struct Callbacks {
  void (*swap)(long,long);
  void (*rateChanged)(double);
  long (*message)(long,long,void*,double*);
  void* (*timedSwap)(void*,long,long);
};
#pragma pack(pop)
static_assert(sizeof(Port)==52 && sizeof(Buffers)==24 && sizeof(Callbacks)==32);
struct Driver : IUnknown {
  virtual long init(void*)=0;
  virtual void name(char*)=0;
  virtual long version()=0;
  virtual void errorText(char*)=0;
  virtual long start()=0;
  virtual long stop()=0;
  virtual long channels(long*,long*)=0;
  virtual long latencies(long*,long*)=0;
  virtual long sizes(long*,long*,long*,long*)=0;
  virtual long supports(double)=0;
  virtual long rate(double*)=0;
  virtual long setRate(double)=0;
  virtual long clocks(void*,long*)=0;
  virtual long clock(long)=0;
  virtual long position(void*,void*)=0;
  virtual long port(Port*)=0;
  virtual long allocate(Buffers*,long,long,Callbacks*)=0;
  virtual long dispose()=0;
  virtual long panel()=0;
  virtual long extension(long,void*)=0;
  virtual long ready()=0;
};

struct Device { std::wstring name; CLSID cls; };

inline std::vector<Device> devices() {
  std::vector<Device> list;
  HKEY key;
  if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,L"SOFTWARE\\ASIO",0,KEY_READ,&key)!=ERROR_SUCCESS) return list;
  for (DWORD i=0; i<256; ++i) {
    wchar_t label[256]{}, id[64]{};
    DWORD length=256, bytes=sizeof(id);
    if (RegEnumKeyExW(key,i,label,&length,nullptr,nullptr,nullptr,nullptr)!=ERROR_SUCCESS) break;
    CLSID cls{};
    if (RegGetValueW(key,label,L"CLSID",RRF_RT_REG_SZ,nullptr,id,&bytes)==ERROR_SUCCESS &&
        id[0]==L'{' && SUCCEEDED(CLSIDFromString(id,&cls)))
      list.push_back({label,cls});
  }
  RegCloseKey(key);
  return list;
}

using Instance = Microsoft::WRL::ComPtr<Driver>;
inline HRESULT connect(const Device& device, HWND window, Instance& driver) {
  HRESULT hr=CoCreateInstance(device.cls,nullptr,CLSCTX_INPROC_SERVER,device.cls,
                              reinterpret_cast<void**>(driver.GetAddressOf()));
  if (FAILED(hr)) return hr;
  return driver->init(window) ? S_OK : E_FAIL;
}

// ASIO's little-endian PCM, packed/padded integer and floating-point formats.
struct Codec {
  int bytes=0, bits=0;
  bool floating=false;
  bool setup(long type) {
    floating=type==19 || type==20;
    if (type>=16 && type<=20) {
      constexpr int width[]{2,3,4,4,8};
      bytes=width[type-16];
      bits=bytes*8;
    } else if (type>=24 && type<=27) {
      constexpr int valid[]{16,18,20,24};
      bytes=4;
      bits=valid[type-24];
    } else return false;
    return true;
  }
  float read(const void* src, unsigned i) const {
    auto p=static_cast<const unsigned char*>(src)+i*bytes;
    if (floating) {
      float x;
      if (bytes==4) std::memcpy(&x,p,4);
      else { double d; std::memcpy(&d,p,8); x=float(d); }
      return std::isfinite(x) ? x : 0.f;
    }
    unsigned v=0;
    std::memcpy(&v,p,bytes);
    return static_cast<std::int32_t>(v<<(32-bits))/2147483648.f;
  }
  void write(void* dst, unsigned i, float x) const {
    auto p=static_cast<unsigned char*>(dst)+i*bytes;
    if (floating) {
      if (bytes==4) std::memcpy(p,&x,4);
      else { double d=x; std::memcpy(p,&d,8); }
    } else {
      auto v=std::int32_t(std::clamp(x,-1.f,.9999999f)*2147483648.f)>>(32-bits);
      std::memcpy(p,&v,bytes);
    }
  }
};

inline bool allowed(long n,long lo,long hi,long step) {
  if (n<lo || n>hi || n<=0) return false;
  if (step==-1) return (n&(n-1))==0;
  return step>0 && (n-lo)%step==0;
}

// One standalone stream. ASIO has no callback context parameter. The UI
// thread owns start/stop and COM. Only the driver thread processes samples.
class Stream {
  inline static std::atomic<Stream*> current{nullptr};
  Instance driver;
  bv::Input& input;
  bv::Mixer& mixer;
  std::atomic<unsigned long long>& cursor;
  bv::Playback options{};
  Buffers ports[4]{};
  Codec codecs[4]{};
  bool allocated=false, started=false;
  std::atomic<bool> enabled{false};
  std::atomic<long> reset{0};
  std::atomic<unsigned> overloads{0};
  std::array<std::vector<float>,2> block;
  static void swap(long half,long) {
    auto* s=current.load();
    if (s && s->enabled.load() && (half==0 || half==1)) s->process(half);
  }
  static void* timedSwap(void*,long half,long direct) { swap(half,direct); return nullptr; }
  static void rateChanged(double rate) {
    auto* s=current.load();
    if (s && rate!=s->hz) s->reset=2;
  }
  static long message(long op,long value,void*,double*) {
    if (op==1) return value==2 || (value>=3 && value<=6) || value==15;
    if (op==2) return 2;
    auto* s=current.load();
    if (!s) return 0;
    if (op>=3 && op<=6) { s->reset=op; return 1; }
    if (op==15) { ++s->overloads; return 1; }
    return 0;
  }
  Callbacks callbacks{swap,rateChanged,message,timedSwap};

  void process(long half) {
    float* channels[]{block[0].data(),block[1].data()};
    for (unsigned ch=0; ch<ins; ++ch)
      for (unsigned i=0; i<frames; ++i)
        channels[ch][i]=codecs[ch].read(ports[ch].half[half],i);
    // Same callback, same sample index. No monitor queue, resampler or
    // asynchronous renderer. Deliver audio before running the detector.
    if (outs) {
      mixer.updateGrid();
      for (unsigned i=0; i<frames; ++i) {
        float x=0;
        for (unsigned ch=0; ch<ins; ++ch)
          if (options.monitor & (1u<<ch)) x+=channels[ch][i];
        const float y=std::clamp(.8f*std::clamp(x,-1.f,1.f)+mixer.sample(),-.98f,.98f);
        for (unsigned ch=ins; ch<ins+outs; ++ch)
          codecs[ch].write(ports[ch].half[half],i,y);
      }
      if (early) driver->ready();
    }
    input.process(int(hz),channels,int(ins),int(frames));
    cursor.fetch_add(frames,std::memory_order_relaxed);
  }
public:
  unsigned ins=0, outs=0, hz=0, frames=0;
  long preferred=0, inputDelay=-1, outputDelay=-1, error=0;
  bool early=false;
  Stream(bv::Input& in,bv::Mixer& mix,std::atomic<unsigned long long>& pos)
      : input(in), mixer(mix), cursor(pos) {}
  ~Stream() { close(); }
  unsigned xruns() const { return overloads.load(); }
  long resetReason() const { return reset.load(); }
  const Codec& codec(unsigned i) const { return codecs[i]; }
  void clearStatus() {
    overloads=0;
    reset=0;
    error=0;
    inputDelay=outputDelay=-1;
  }
  void close() {
    if (!driver) return;
    if (started) driver->stop();
    enabled=false;
    if (allocated) driver->dispose();
    current=nullptr;
    started=allocated=false;
    driver.Reset();
  }

  HRESULT open(Instance instance,bv::Playback sound,unsigned request,const char*& stage) {
    driver=std::move(instance);
    options=sound;
    clearStatus();
    stage="asio_format";
    double rate=0;
    long ni=0,no=0,lo=0,hi=0,step=0;
    if ((error=driver->rate(&rate)) || !(rate>=8000 && rate<=768000) ||
        (error=driver->channels(&ni,&no)) || ni<1 || (sound.enabled() && no<1) ||
        (error=driver->sizes(&lo,&hi,&preferred,&step))) return E_FAIL;
    if (ni<2 && sound.monitor==2) { stage="input_2_missing"; return E_INVALIDARG; }
    hz=unsigned(std::lround(rate));
    ins=unsigned(std::min(ni,2L));
    outs=sound.enabled()?unsigned(std::min(no,2L)):0;
    frames=unsigned(allowed(long(request),lo,hi,step)?long(request):preferred);
    if (!frames || frames>65536 || preferred<1 || preferred>65536) return E_INVALIDARG;
    for (unsigned i=0;i<ins+outs;++i) {
      Port info{};
      info.input=i<ins;
      info.index=long(i<ins?i:i-ins);
      if ((error=driver->port(&info)) || !codecs[i].setup(info.type))
        return AUDCLNT_E_UNSUPPORTED_FORMAT;
      ports[i]={info.input,info.index,{}};
    }
    stage="asio_buffers";
    early=outs && driver->ready()==0;
    current=this;
    error=driver->allocate(ports,long(ins+outs),long(frames),&callbacks);
    if (error && long(frames)!=preferred) {
      frames=unsigned(preferred);
      error=driver->allocate(ports,long(ins+outs),preferred,&callbacks);
    }
    if (error) return E_FAIL;
    allocated=true;
    for (unsigned i=0;i<ins+outs;++i) {
      for (void* p:ports[i].half) {
        if (!p) return E_POINTER;
        if (i>=ins) std::memset(p,0,frames*codecs[i].bytes);
      }
    }
    if (driver->latencies(&inputDelay,&outputDelay)!=0) inputDelay=outputDelay=-1;
    if (outs && inputDelay>=0 && outputDelay>=0)
      input.reportDelay(int(std::llround((double(inputDelay)+outputDelay)*10000/hz)));
    for (auto& b:block) b.resize(frames);
    // The mixer supplies only the metronome on this path.
    sound.monitor=0;
    mixer.prepare(sound,hz,hz);
    stage="asio_start";
    enabled=true;
    if ((error=driver->start())) { enabled=false; return E_FAIL; }
    started=true;
    stage="asio_capture";
    return S_OK;
  }
};
} // namespace win::asio
