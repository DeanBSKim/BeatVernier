// Linux host for checking the release modules. Optional CLAP editor fixture.
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <pluginterfaces/gui/iplugview.h>
#include <pluginterfaces/vst/ivsteditcontroller.h>
#include <clap/clap.h>
#include <pluginterfaces/vst/ivstaudioprocessor.h>
#include <pluginterfaces/vst/ivstprocesscontext.h>
#include <dlfcn.h>
#include <unistd.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "Failed: %s\n", #expr); std::exit(1); } } while (0)

namespace {
constexpr int rate = 48000;
constexpr int capacity = 1024;
float left[capacity], right[capacity], a[capacity], b[capacity];
float* input[]{left, right};
float* output[]{a, b};

long rssKiB()
{
  long pages = 0, resident = 0;
  CHECK(std::ifstream("/proc/self/statm") >> pages >> resident);
  return resident * sysconf(_SC_PAGESIZE) / 1024;
}

template<typename Process>
void checkAudio(Process process)
{
  for (int i = 0; i < capacity; ++i) {
    left[i] = (i % 37 - 18) / 32.f;
    right[i] = (i % 29 - 14) / 32.f;
  }
  for (int frames : {32, 64, 128, 256, 512, 1024}) {
    std::fill_n(a, capacity, 2.f);
    std::fill_n(b, capacity, 2.f);
    process(frames);
    for (int c = 0; c < 2; ++c) {
      CHECK(std::memcmp(input[c], output[c], frames * sizeof(float)) == 0);
      if (frames < capacity) CHECK(output[c][frames] == 2.f);
    }
  }
  constexpr int blocks = 225000; // 600 seconds of 128-frame calls, no sleeps
  auto start = std::clock();
  for (int i = 0; i < blocks; ++i) process(128);
  const double cpu = double(std::clock() - start) / CLOCKS_PER_SEC;
  std::printf("stereo pass-through OK, CPU %.4fs / 600s (%.4f%%)\n", cpu, cpu / 6);
}

const clap_host_timer_support_t timers{
  [](const clap_host_t*, uint32_t, clap_id* id) { *id = 42; return true; },
  [](const clap_host_t*, clap_id) { return true; }
};

// Exercise the actual child window and the first paint, not just GUI return codes.
void checkPaint(Display* display, Window parent, int width, int height)
{
  for (int i=0; i<100; ++i) {
    usleep(10000);
    Window root, ancestor, *children = nullptr;
    unsigned count = 0;
    CHECK(XQueryTree(display, parent, &root, &ancestor, &children, &count));
    const Window child = count == 1 ? children[0] : 0;
    if (children) XFree(children);
    if (!child) continue;
    XWindowAttributes attr{};
    CHECK(XGetWindowAttributes(display, child, &attr));
    CHECK(attr.width == width && attr.height == height);
    if (attr.map_state != IsViewable) continue;
    auto image = XGetImage(display,child,0,0,1,1,AllPlanes,ZPixmap);
    CHECK(image);
    const bool painted = (XGetPixel(image,0,0) & 0xffffff) != 0;
    XDestroyImage(image);
    if (painted) {
      std::printf("Editor painted %dx%d\n",width,height);
      return;
    }
  }
  CHECK(false);
}

void showEditor(const clap_plugin_t* p, clap_process_t& data, const char* fixture)
{
  const bool sync = !std::strcmp(fixture, "--sync");
  const bool smoke = !std::strcmp(fixture, "--smoke");
  auto display = XOpenDisplay(nullptr);
  CHECK(display);
  auto gui = static_cast<const clap_plugin_gui_t*>(p->get_extension(p, CLAP_EXT_GUI));
  auto timer = static_cast<const clap_plugin_timer_support_t*>(p->get_extension(p, CLAP_EXT_TIMER_SUPPORT));
  CHECK(gui && gui->create(p, CLAP_WINDOW_API_X11, false));
  uint32_t width, height;
  CHECK(gui->get_size(p, &width, &height));
  auto window = XCreateSimpleWindow(display, DefaultRootWindow(display), 0, 0, width, height, 0, 0, 0);
  XStoreName(display, window, "BV input probe");
  XMapWindow(display, window);
  XSync(display, False);
  clap_window_t parent{CLAP_WINDOW_API_X11};
  parent.x11 = window;
  CHECK(gui->set_parent(p, &parent) && gui->show(p));

  if (smoke) {
    checkPaint(display,window,width,height);
    CHECK(gui->hide(p) && gui->show(p));
    checkPaint(display,window,width,height);
  }

  // Press Start within 5 seconds. No sound device is opened.
  constexpr int offsets[] = {0, -7, 12, -15, 6, 8, 20, -3, 4};
  clap_event_transport_t transport{};
  transport.header = {sizeof(transport), 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_TRANSPORT, 0};
  transport.flags = CLAP_TRANSPORT_HAS_TEMPO | CLAP_TRANSPORT_HAS_BEATS_TIMELINE | CLAP_TRANSPORT_IS_PLAYING;
  transport.tempo = 100;
  if (sync) data.transport = &transport;
  data.frames_count = 480;
  for (int i = 0; !smoke && i < (sync ? 1600 : 1200); ++i) {
    std::fill_n(left, 480, 0.f);
    std::fill_n(right, 480, 0.f);
    if (sync) {
      transport.song_pos_beats = int64_t(i) * CLAP_BEATTIME_FACTOR / 60;
      // Five L/R reference pairs before playback, with a 10 ms delay.
      if (i >= 150 && i <= 310 && (i-150)%40 == 0) left[0] = 0.8f;
      if (i >= 151 && i <= 311 && (i-151)%40 == 0) right[0] = 0.8f;
    }
    for (int n = 0; n < 9; ++n) {
      const int target = sync ? 6*rate + n*28800 + 480 : 5*rate + n*rate/2;
      const int j = target + offsets[n]*48 - i*480;
      if (j >= 0 && j < 480) right[j] = 0.8f;
    }
    CHECK(p->process(p, &data) != CLAP_PROCESS_ERROR);
    CHECK(!std::memcmp(right, b, 480*sizeof(float)));
    if (timer && i % 2 == 0) timer->on_timer(p, 42);
    usleep(10000);
  }
  data.transport = nullptr;
  gui->hide(p);
  gui->destroy(p);
  XDestroyWindow(display, window);
  XCloseDisplay(display);
}

void probeClap(void* lib, const char* path, const char* editor)
{
  auto entry = static_cast<const clap_plugin_entry_t*>(dlsym(lib, "clap_entry"));
  CHECK(entry && entry->init(path));
  auto factory = static_cast<const clap_plugin_factory_t*>(entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
  CHECK(factory && factory->get_plugin_count(factory) == 1);
  const auto desc = factory->get_plugin_descriptor(factory, 0);
  CHECK(desc && !std::strcmp(desc->name, "BeatVernier"));
  auto noop = +[](const clap_host_t*) {};
  const clap_host_t host{CLAP_VERSION, nullptr, "Probe", "BeatVernier", "", "1",
    [](const clap_host_t*, const char* id) -> const void* {
      return !std::strcmp(id, CLAP_EXT_TIMER_SUPPORT) ? &timers : nullptr;
    }, noop, noop, noop};
  auto p = factory->create_plugin(factory, &host, desc->id);
  CHECK(p && p->init(p) && p->activate(p, rate, 32, capacity) && p->start_processing(p));
  clap_input_events_t events{nullptr, [](const clap_input_events_t*) { return 0u; },
    [](const clap_input_events_t*, uint32_t) -> const clap_event_header_t* { return nullptr; }};
  clap_output_events_t sink{nullptr, [](const clap_output_events_t*, const clap_event_header_t*) { return true; }};
  clap_audio_buffer_t in{input, nullptr, 2}, out{output, nullptr, 2};
  clap_process_t data{-1, 0, nullptr, &in, &out, 1, 1, &events, &sink};
  checkAudio([&](int n) {
    data.frames_count = n;
    CHECK(p->process(p, &data) != CLAP_PROCESS_ERROR);
  });
  std::printf("Host + plugin RSS %ld KiB\n", rssKiB());
  if (editor) showEditor(p, data, editor);
  p->stop_processing(p);
  p->deactivate(p);
  p->destroy(p);
  entry->deinit();
}

void probeVst(void* lib, bool smoke)
{
  using namespace Steinberg;
  using namespace Steinberg::Vst;
  auto enter = reinterpret_cast<bool(*)(void*)>(dlsym(lib, "ModuleEntry"));
  auto leave = reinterpret_cast<bool(*)()>(dlsym(lib, "ModuleExit"));
  auto factory = reinterpret_cast<IPluginFactory*(*)()>(dlsym(lib, "GetPluginFactory"));
  CHECK(enter && leave && factory && enter(lib));
  auto f = factory();
  PClassInfo info{};
  CHECK(f && f->getClassInfo(0, &info) == kResultOk && !std::strcmp(info.name, "BeatVernier"));
  IComponent* component = nullptr;
  CHECK(f->createInstance(info.cid, IComponent_iid, (void**)&component) == kResultOk);
  CHECK(component->initialize(nullptr) == kResultOk);
  IAudioProcessor* p = nullptr;
  CHECK(component->queryInterface(IAudioProcessor_iid, (void**)&p) == kResultOk);
  CHECK(p->getLatencySamples() == 0);
  IProcessContextRequirements* requirements = nullptr;
  CHECK(component->queryInterface(IProcessContextRequirements_iid, (void**)&requirements) == kResultOk);
  constexpr auto want = IProcessContextRequirements::kNeedProjectTimeMusic |
    IProcessContextRequirements::kNeedTempo | IProcessContextRequirements::kNeedTransportState;
  CHECK((requirements->getProcessContextRequirements() & want) == want);
  requirements->release();
  SpeakerArrangement stereo = SpeakerArr::kStereo;
  CHECK(p->setBusArrangements(&stereo, 1, &stereo, 1) == kResultOk);
  CHECK(component->activateBus(kAudio, kInput, 0, true) == kResultOk);
  CHECK(component->activateBus(kAudio, kOutput, 0, true) == kResultOk);
  ProcessSetup setup{kRealtime, kSample32, capacity, rate};
  CHECK(p->setupProcessing(setup) == kResultOk);
  CHECK(component->setActive(true) == kResultOk && p->setProcessing(true) == kResultOk);
  AudioBusBuffers in, out;
  in.numChannels = out.numChannels = 2;
  in.channelBuffers32 = input;
  out.channelBuffers32 = output;
  ProcessData data;
  data.numInputs = data.numOutputs = 1;
  data.inputs = &in;
  data.outputs = &out;
  ProcessContext context{};
  context.sampleRate = rate;
  context.tempo = 137;
  context.state = ProcessContext::kPlaying | ProcessContext::kTempoValid | ProcessContext::kProjectTimeMusicValid;
  data.processContext = &context;
  checkAudio([&](int n) {
    context.projectTimeMusic = context.projectTimeSamples * context.tempo / (rate * 60.);
    data.numSamples = n;
    CHECK(p->process(data) == kResultOk);
    context.projectTimeSamples += n;
  });
  std::printf("Host + plugin RSS %ld KiB\n", rssKiB());
  if (smoke) {
    auto display = XOpenDisplay(nullptr);
    CHECK(display);
    IEditController* ctrl = nullptr;
    CHECK(component->queryInterface(IEditController_iid,(void**)&ctrl) == kResultOk);
    auto view = ctrl->createView(ViewType::kEditor);
    ViewRect rect{};
    CHECK(view && view->getSize(&rect) == kResultOk);
    auto window = XCreateSimpleWindow(display,DefaultRootWindow(display),0,0,rect.getWidth(),rect.getHeight(),0,0,0);
    XMapWindow(display,window);
    XSync(display,False);
    for (int i=0; i<2; ++i) {
      CHECK(view->attached(reinterpret_cast<void*>(window),kPlatformTypeX11EmbedWindowID) == kResultOk);
      checkPaint(display,window,rect.getWidth(),rect.getHeight());
      CHECK(view->removed() == kResultOk);
    }
    view->release();
    ctrl->release();
    XDestroyWindow(display,window);
    XCloseDisplay(display);
  }
  p->setProcessing(false);
  component->setActive(false);
  p->release();
  component->terminate();
  component->release();
  f->release();
  CHECK(leave());
}
}

int main(int argc, char** argv)
{
  CHECK(argc == 3 || (argc == 4 && (!std::strcmp(argv[3], "--smoke") ||
      ((!std::strcmp(argv[3], "--editor") || !std::strcmp(argv[3], "--sync")) && !std::strcmp(argv[1], "clap")))));
  CHECK(!std::strcmp(argv[1], "clap") || !std::strcmp(argv[1], "vst3"));
  std::printf("Host baseline RSS %ld KiB\n", rssKiB());
  auto lib = dlopen(argv[2], RTLD_NOW | RTLD_LOCAL);
  if (!lib) { std::fprintf(stderr, "%s\n", dlerror()); return 1; }
  if (!std::strcmp(argv[1], "clap")) probeClap(lib, argv[2], argc == 4 ? argv[3] : nullptr);
  else probeVst(lib, argc == 4);
  dlclose(lib);
}
