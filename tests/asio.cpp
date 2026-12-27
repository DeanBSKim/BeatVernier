#include "windows/AudioChoice.h"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); std::exit(1); } } while(0)
using namespace win::asio;

struct Fake final : Driver {
  ULONG refs=1;
  double hz;
  Callbacks* cb=nullptr;
  bool running=false, allocated=false, fixed=false;
  int readyCount=0;
  std::int32_t audio[4][2][256]{};
  explicit Fake(double rate) : hz(rate) {}
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID,void**) override { return E_NOINTERFACE; }
  ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
  ULONG STDMETHODCALLTYPE Release() override {
    auto left=--refs;
    if (!left) delete this;
    return left;
  }
  long init(void*) override { return 1; }
  void name(char*) override {}
  long version() override { return 2; }
  void errorText(char*) override {}
  long start() override { CHECK(allocated); running=true; return 0; }
  long stop() override { running=false; return 0; }
  long channels(long* i,long* o) override { *i=*o=2; return 0; }
  long latencies(long* i,long* o) override { *i=73; *o=86; return 0; }
  long sizes(long* lo,long* hi,long* def,long* step) override {
    *lo=32; *hi=256; *def=128; *step=-1; return 0;
  }
  long supports(double) override { return -1; }
  long rate(double* r) override { *r=hz; return 0; }
  long setRate(double) override { return -1; }
  long clocks(void*,long*) override { return -1; }
  long clock(long) override { return -1; }
  long position(void*,void*) override { return -1; }
  long port(Port* p) override { p->type=18; return 0; }
  long allocate(Buffers* b,long n,long frames,Callbacks* callbacks) override {
    if (fixed && frames!=128) return -1;
    CHECK(n==4 || n==2);
    for (int j=0;j<n;++j) {
      CHECK(b[j].channel==j%2 && b[j].input==(j<2));
      for (int h=0;h<2;++h) b[j].half[h]=audio[j][h];
    }
    cb=callbacks;
    allocated=true;
    return 0;
  }
  long dispose() override { CHECK(!running); allocated=false; return 0; }
  long panel() override { return -1; }
  long extension(long,void*) override { return -1; }
  long ready() override { ++readyCount; return 0; }
};

void run(unsigned rate,unsigned request,unsigned mask,bool fixed) {
  Instance instance;
  auto* device=new Fake(rate);
  instance.Attach(device);
  device->fixed=fixed;
  bv::Input input;
  bv::Mixer mixer;
  std::atomic<unsigned long long> cursor{0};
  Stream stream(input,mixer,cursor);
  const char* stage=nullptr;
  input.start({});
  CHECK(stream.open(instance,{mask,0,120},request,stage)==S_OK);
  const unsigned n=fixed || !request ? 128 : request;
  CHECK(stream.frames==n && stream.hz==rate && stream.inputDelay==73 && stream.outputDelay==86);
  auto& a=device->audio;
  for (unsigned pos=0;pos<n;++pos) {
    int h=pos%2;
    for (unsigned j=0;j<n;++j) {
      a[0][h][j]=j==pos?0x40000000:0;
      a[1][h][j]=j==pos?-0x20000000:0;
    }
    if (h) device->cb->swap(h,1);
    else device->cb->timedSwap(nullptr,h,0);
    for (unsigned j=0;j<n;++j) {
      const double value=mask==1?.4:mask==2?-.2:mask==3?.2:0;
      CHECK(a[2][h][j]==a[3][h][j]);
      CHECK(std::abs(a[2][h][j]/2147483648.0-(j==pos?value:0))<1e-6);
    }
    CHECK(cursor==(pos+1)*n);
  }
  CHECK(device->readyCount==(mask?int(n)+1:0));
  CHECK(stream.xruns()==0 && stream.resetReason()==0);
  device->cb->message(15,0,nullptr,nullptr);
  device->cb->rateChanged(rate+1);
  CHECK(stream.xruns()==1 && stream.resetReason()==2);
  stream.close();
  CHECK(!device->running && !device->allocated);
}

void testAudioChoice() {
  wchar_t directory[MAX_PATH]{}, file[MAX_PATH]{};
  const auto length=GetTempPathW(MAX_PATH,directory);
  CHECK(length && length<MAX_PATH && GetTempFileNameW(directory,L"bva",0,file));
  std::vector<Device> devices{{L"A",{1}},{L"B",{2}},{L"C",{3}}};
  using win::AudioChoice;
  CHECK(AudioChoice::load(file,devices).device==0);
  for (unsigned i=0;i<std::size(AudioChoice::buffers);++i) {
    AudioChoice saved{2,i};
    CHECK(saved.save(file,devices));
    CHECK(AudioChoice::load(file,devices).buffer==i);
  }
  std::swap(devices[0],devices[1]);
  CHECK(AudioChoice::load(file,devices).device==1);
  CHECK(WritePrivateProfileStringW(L"Audio",L"Frames",L"2048",file));
  CHECK(AudioChoice::load(file,devices).buffer==2);
  devices.erase(devices.begin());
  CHECK(AudioChoice::load(file,devices).device==0);
  CHECK(AudioChoice{}.save(file,devices));
  CHECK(AudioChoice::load(file,{{L"B",{2}}}).device==0);
  CHECK(DeleteFileW(file));
  std::puts("PASS settings: restore by class, reorder, missing driver, invalid size, reset");
}

void checkPracticeClock() {
  Instance instance;
  auto* driver=new Fake(48000);
  instance.Attach(driver);
  bv::Input input;
  bv::Mixer mixer;
  std::atomic<unsigned long long> cursor{0};
  std::atomic<int> div{2};
  Stream stream(input,mixer,cursor);
  const char* stage=nullptr;
  bv::Settings settings{120,2,-36,bv::Mode::Internal};
  input.preparePractice(true);
  auto take=input.start(settings);
  CHECK(stream.open(instance,{1,.1f,120,true,2,true,&div},64,stage)==S_OK);
  int hits=0;
  for (int pos=0;pos<192000;pos+=64) {
    if (pos==144000) {
      div=4;
      settings.division=4;
      take=input.start(settings);
    }
    const int h=pos/64%2;
    auto& a=driver->audio;
    for (int j=0;j<64;++j) {
      const int f=pos+j;
      a[0][h][j]=(f==48000 || f==96000 || f==150000) ? 0x40000000 : 0;
    }
    driver->cb->swap(h,1);
    for (int j=0;j<64;++j) {
      const int f=pos+j;
      const int interval=f<96000?24000:f<144000?12000:6000;
      if (f%interval==1) CHECK(a[2][h][j]!=0 && a[2][h][j]==a[3][h][j]);
      if (f%interval>=576) CHECK(a[2][h][j]==0);
      if (a[0][h][j]) CHECK(a[2][h][j]>800000000); // monitor stays on during count-in
    }
    input.drain(take,[&](bv::Hit hit){
      CHECK(hit.sample==(hits?150000:96000));
      CHECK(hit.step==(hits?9:0) && hit.deltaMs==0);
      ++hits;
    });
  }
  CHECK(hits==2 && mixer.clicks()==16 && cursor==192000);
  std::puts("PASS ASIO count-in, monitor, 1/8 to 1/16 live switch, scoring phase");
}

int main() {
  checkPracticeClock();
  testAudioChoice();
  for (int type:{16,17,18,19,20,24,25,26,27}) {
    Codec c;
    CHECK(c.setup(type));
    unsigned char buf[24]{};
    for (float x:{-.999f,-.5f,0.f,.25f,.99f}) {
      c.write(buf,1,x);
      CHECK(std::abs(c.read(buf,1)-x)<.00004f && c.read(buf,0)==0 && c.read(buf,2)==0);
    }
  }
  for (unsigned rate:{44100,48000,96000})
    for (unsigned n:{0,32,64,128,256})
      for (unsigned mask:{0,1,2,3}) run(rate,n,mask,false);
  run(48000,64,1,true);
  std::puts("PASS ASIO: 61 cases, same callback and sample index, fallback and reset");
}
