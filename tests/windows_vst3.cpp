#include <pluginterfaces/base/ipluginbase.h>
#include <pluginterfaces/gui/iplugview.h>
#include <pluginterfaces/vst/ivstaudioprocessor.h>
#include <pluginterfaces/vst/ivsteditcontroller.h>
#include <pluginterfaces/vst/ivstprocesscontext.h>
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); std::exit(1); } } while(0)
using namespace Steinberg;
using namespace Steinberg::Vst;

template<class T> void run(IComponent* component,IAudioProcessor* p,int channels) {
  constexpr int size=sizeof(T)==4?kSample32:kSample64;
  SpeakerArrangement layout=channels==1?SpeakerArr::kMono:SpeakerArr::kStereo;
  CHECK(p->setBusArrangements(&layout,1,&layout,1)==kResultOk);
  BusInfo info{};
  CHECK(component->getBusInfo(kAudio,kInput,0,info)==kResultOk && info.channelCount==channels);
  ProcessSetup setup{kRealtime,size,512,48000};
  CHECK(p->setupProcessing(setup)==kResultOk);
  CHECK(component->setActive(true)==kResultOk && p->setProcessing(true)==kResultOk);
  CHECK(p->getLatencySamples()==0);
  T source[2][512]{},result[2][512]{},expected[2][512]{};
  T* src[]{source[0],source[1]};
  T* dst[]{result[0],result[1]};
  AudioBusBuffers in,out;
  in.numChannels=out.numChannels=channels;
  ProcessData data;
  data.symbolicSampleSize=size;
  data.numInputs=data.numOutputs=1;
  data.inputs=&in;
  data.outputs=&out;
  ProcessContext ctx{};
  ctx.sampleRate=48000;
  ctx.tempo=120;
  ctx.state=ProcessContext::kPlaying | ProcessContext::kTempoValid | ProcessContext::kProjectTimeMusicValid;
  data.processContext=&ctx;
  for (bool inplace:{false,true}) {
    if constexpr (sizeof(T)==4) { in.channelBuffers32=src; out.channelBuffers32=inplace?src:dst; }
    else { in.channelBuffers64=src; out.channelBuffers64=inplace?src:dst; }
    for (int n:{0,1,32,64,127,128,256,512}) {
      data.numSamples=n;
      ctx.projectTimeMusic=ctx.projectTimeSamples/24000.;
      for (int ch=0;ch<channels;++ch) for (int j=0;j<n;++j) {
        result[ch][j]=0;
        expected[ch][j]=source[ch][j]=T((j+7*ch+n)%67-33)/T(36);
      }
      CHECK(p->process(data)==kResultOk);
      for (int ch=0;ch<channels;++ch)
        CHECK(std::memcmp(expected[ch],inplace?src[ch]:dst[ch],n*sizeof(T))==0);
      ctx.projectTimeSamples+=n;
    }
  }
  CHECK(p->setProcessing(false)==kResultOk && component->setActive(false)==kResultOk);
}

int main(int argc,char** argv) {
  CHECK(argc==2);
  HMODULE lib=LoadLibraryA(argv[1]);
  CHECK(lib);
  auto init=reinterpret_cast<bool(*)()>(GetProcAddress(lib,"InitDll"));
  auto factory=reinterpret_cast<IPluginFactory*(*)()>(GetProcAddress(lib,"GetPluginFactory"));
  auto leave=reinterpret_cast<bool(*)()>(GetProcAddress(lib,"ExitDll"));
  CHECK(init && factory && leave && init());
  auto* f=factory();
  PClassInfo info{};
  CHECK(f && f->getClassInfo(0,&info)==kResultOk && !std::strcmp(info.name,"BeatVernier"));
  IComponent* component=nullptr;
  CHECK(f->createInstance(info.cid,IComponent_iid,(void**)&component)==kResultOk);
  CHECK(component->initialize(nullptr)==kResultOk);
  IAudioProcessor* p=nullptr;
  IEditController* controller=nullptr;
  CHECK(component->queryInterface(IAudioProcessor_iid,(void**)&p)==kResultOk);
  CHECK(component->queryInterface(IEditController_iid,(void**)&controller)==kResultOk);
  auto* view=controller->createView(ViewType::kEditor);
  ViewRect rect{};
  CHECK(view && view->getSize(&rect)==kResultOk && rect.getWidth()==640 && rect.getHeight()==360);
  auto parent=CreateWindowW(L"STATIC",L"Test",WS_POPUP|WS_VISIBLE,0,0,640,360,nullptr,nullptr,nullptr,nullptr);
  CHECK(parent);
  for (int ch:{1,2}) {
    CHECK(view->attached(parent,kPlatformTypeHWND)==kResultOk);
    auto child=GetWindow(parent,GW_CHILD);
    CHECK(child);
    UpdateWindow(child);
    SendMessageW(child,WM_LBUTTONDOWN,0,MAKELPARAM(560,236));
    run<float>(component,p,ch);
    run<double>(component,p,ch);
    SendMessageW(child,WM_TIMER,1,0);
    UpdateWindow(child);
    CHECK(view->removed()==kResultOk && !IsWindow(child));
  }
  DestroyWindow(parent);
  view->release();
  controller->release();
  p->release();
  component->terminate();
  CHECK(component->release()==0);
  f->release();
  CHECK(leave() && FreeLibrary(lib));
  std::puts("PASS Win64 VST3: 0 samples, bit-exact mono/stereo float/double incl. in-place, editor reopened");
}
