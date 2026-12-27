#pragma once
#include "Playback.h"
#include "Asio.h"
#include <windows.h>
#include <audioclient.h>
#include <avrt.h>
#include <mmdeviceapi.h>
#include <ks.h>
#include <ksmedia.h>
#include <wrl/client.h>
#include <atomic>
#include <memory>
#include <string>
#include <thread>
#include <vector>
#include <cstring>

namespace win {
using Microsoft::WRL::ComPtr;

struct Endpoint {
  std::wstring id, label;
};

inline HRESULT devices(std::vector<Endpoint>& list, EDataFlow flow) {
  list.clear();
  ComPtr<IMMDeviceEnumerator> enumerator;
  HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                IID_PPV_ARGS(enumerator.GetAddressOf()));
  if (FAILED(hr)) return hr;
  ComPtr<IMMDeviceCollection> collection;
  hr = enumerator->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, &collection);
  if (FAILED(hr)) return hr;
  UINT count = 0;
  if (FAILED(hr = collection->GetCount(&count))) return hr;
  constexpr PROPERTYKEY nameKey{{0xa45c254e,0xdf1c,0x4efd,{0x80,0x20,0x67,0xd1,0x46,0xa8,0x50,0xe0}},14};
  for (UINT i=0; i<count && i<256; ++i) {
    ComPtr<IMMDevice> device;
    ComPtr<IPropertyStore> props;
    wchar_t* id = nullptr;
    if (FAILED(collection->Item(i, &device)) || FAILED(device->GetId(&id))) continue;
    Endpoint entry{id,(flow==eCapture ? L"Input " : L"Output ") + std::to_wstring(i+1)};
    CoTaskMemFree(id);
    PROPVARIANT v{};
    if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &props)) &&
        SUCCEEDED(props->GetValue(nameKey, &v)) && v.vt == VT_LPWSTR && v.pwszVal)
      entry.label = v.pwszVal;
    PropVariantClear(&v);
    list.push_back(std::move(entry));
  }
  return S_OK;
}

struct Format {
  unsigned hz = 0, channels = 0, bits = 0, buffer = 0;
  bool floating = false;
  unsigned periodFrames = 0, target = 0;
  HRESULT shortPeriod = S_FALSE;
  REFERENCE_TIME period = 0, latency = 0;

  bool read(const WAVEFORMATEX* f) {
    hz = f->nSamplesPerSec;
    channels = f->nChannels;
    bits = f->wBitsPerSample;
    if (!channels || hz < 8000 || hz > 768000 || f->nBlockAlign != channels*(bits/8)) return false;
    bool pcm = f->wFormatTag == WAVE_FORMAT_PCM;
    floating = f->wFormatTag == WAVE_FORMAT_IEEE_FLOAT;
    if (f->wFormatTag == WAVE_FORMAT_EXTENSIBLE && f->cbSize >= 22) {
      auto& sub = reinterpret_cast<const WAVEFORMATEXTENSIBLE*>(f)->SubFormat;
      floating = IsEqualGUID(sub,KSDATAFORMAT_SUBTYPE_IEEE_FLOAT);
      pcm = IsEqualGUID(sub,KSDATAFORMAT_SUBTYPE_PCM);
    }
    return (floating && bits == 32) || (pcm && (bits == 16 || bits == 24 || bits == 32));
  }

  void encode(BYTE* data, float sample) const {
    if (floating) std::memcpy(data,&sample,4);
    else {
      const auto v = std::int32_t(sample * 2147483648.f); // Mixer limits peaks to 0.98.
      std::memcpy(data,reinterpret_cast<const BYTE*>(&v)+4-bits/8,bits/8);
    }
  }

  float decode(const BYTE* data) const {
    if (floating) {
      float v;
      std::memcpy(&v,data,4);
      return v;
    }
    // Integer PCM in WASAPI containers is little-endian and left aligned.
    std::int32_t v = 0;
    std::memcpy(reinterpret_cast<BYTE*>(&v)+4-bits/8,data,bits/8);
    return v / 2147483648.f;
  }
};

// Ask for a short shared engine period without taking exclusive control.
// Some drivers expose IAudioClient3 but reject a period change while another
// application is using the device. In that case retry on a fresh client.
inline HRESULT initialize(IMMDevice* device, ComPtr<IAudioClient>& audio,
                          Format& format, bool lowLatency) {
  constexpr DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK;
  for (int attempt=0; attempt<2; ++attempt) {
    audio.Reset();
    HRESULT hr = device->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,
                                  reinterpret_cast<void**>(audio.GetAddressOf()));
    if (FAILED(hr)) return hr;
    WAVEFORMATEX* f = nullptr;
    if (FAILED(hr = audio->GetMixFormat(&f))) return hr;
    std::unique_ptr<WAVEFORMATEX,decltype(&CoTaskMemFree)> mix(f,&CoTaskMemFree);
    if (!format.read(f)) return AUDCLNT_E_UNSUPPORTED_FORMAT;
    ComPtr<IAudioClient3> client;
    if (lowLatency && attempt==0) {
      format.shortPeriod = audio.As(&client);
      if (SUCCEEDED(format.shortPeriod)) {
        UINT32 normal=0, step=0, minimum=0, maximum=0;
        format.shortPeriod = client->GetSharedModeEnginePeriod(f,&normal,&step,&minimum,&maximum);
        if (SUCCEEDED(format.shortPeriod)) {
          const unsigned requested = bv::shortPeriodFrames(format.hz,normal,step,minimum,maximum);
          if (requested) {
            format.shortPeriod = client->InitializeSharedAudioStream(flags,requested,f,nullptr);
            if (FAILED(format.shortPeriod)) continue;
            format.periodFrames = requested;
          } else format.shortPeriod = S_FALSE;
        }
      }
    }
    if (!format.periodFrames) {
      hr = audio->Initialize(AUDCLNT_SHAREMODE_SHARED,flags,0,0,f,nullptr);
      if (FAILED(hr)) return hr;
    }
    if (FAILED(hr = audio->GetBufferSize(&format.buffer))) return hr;
    if (!format.buffer) return E_FAIL;
    if (!format.periodFrames) {
      REFERENCE_TIME period = 0;
      if (FAILED(audio->GetDevicePeriod(&period,nullptr)) || period<=0) period=100000;
      format.periodFrames = unsigned((period*format.hz+5000000)/10000000);
    }
    format.period = (10000000LL*format.periodFrames + format.hz/2)/format.hz;
    audio->GetStreamLatency(&format.latency);
    return S_OK;
  }
  return E_FAIL;
}

struct AudioPriority {
  DWORD task = 0;
  HANDLE handle = AvSetMmThreadCharacteristicsW(L"Pro Audio",&task);
  ~AudioPriority() { if (handle) AvRevertMmThreadCharacteristics(handle); }
};

// WASAPI playback shares the capture worker and its COM apartment.
class Output {
  ComPtr<IAudioClient> audio;
  ComPtr<IAudioRenderClient> render;
  Format format;
  bool started = false;
public:
  HRESULT open(IMMDeviceEnumerator* devices, const std::wstring& id, HANDLE event,
               bv::Playback options, const Format& input, bv::Mixer& mixer, Format& info) {
    ComPtr<IMMDevice> device;
    HRESULT hr = id.empty() ? devices->GetDefaultAudioEndpoint(eRender,eConsole,&device)
                            : devices->GetDevice(id.c_str(),&device);
    if (FAILED(hr)) return hr;
    const bool fast = options.monitor && options.lowLatency;
    if (FAILED(hr = initialize(device.Get(),audio,format,fast))) return hr;
    format.target = fast ? bv::renderTarget(format.buffer,format.periodFrames) : format.buffer;
    if (FAILED(hr = audio->SetEventHandle(event))) return hr;
    if (FAILED(hr = audio->GetService(IID_PPV_ARGS(render.GetAddressOf())))) return hr;
    info = format;
    mixer.prepare(options,input.hz,format.hz,input.periodFrames,format.periodFrames);
    return S_OK;
  }

  HRESULT start(bv::Mixer& mixer,std::atomic<long long>& played) {
    HRESULT hr = fill(mixer,played);
    if (FAILED(hr)) return hr;
    hr = audio->Start();
    started = SUCCEEDED(hr);
    return hr;
  }
  ~Output() { if (started) audio->Stop(); }

  HRESULT fill(bv::Mixer& mixer,std::atomic<long long>& played) {
    UINT32 padding = 0;
    HRESULT hr = audio->GetCurrentPadding(&padding);
    if (FAILED(hr)) return hr;
    played.store(mixer.rendered()-padding,std::memory_order_relaxed);
    if (padding >= format.target) return hr;
    const UINT32 n = format.target-padding;
    BYTE* data = nullptr;
    if (FAILED(hr = render->GetBuffer(n,&data))) return hr;
    mixer.beginBlock(n,padding);
    const unsigned bytes = format.bits/8;
    for (UINT32 i=0; i<n; ++i) {
      const float sample = mixer.sample();
      for (unsigned ch=0; ch<format.channels; ++ch) {
        format.encode(data,ch<2 ? sample : 0.f);
        data += bytes;
      }
    }
    return render->ReleaseBuffer(n,0);
  }
};

// Only the capture thread touches the WASAPI objects. All disk I/O and
// diagnostics formatting happen on the UI thread after consuming events.
class Capture {
  HANDLE quit = CreateEventW(nullptr,TRUE,FALSE,nullptr);
  std::thread worker;
  std::wstring id, outputId;
  bv::Playback playback;
  bv::Input& input;
  struct Event {
    HANDLE handle = CreateEventW(nullptr,FALSE,FALSE,nullptr);
    ~Event() { if (handle) CloseHandle(handle); }
  };

  void feed(const BYTE* data, UINT32 frames, bool silent) {
    const unsigned count = std::min(2u, format.channels);
    std::array<float,512> a{}, b{};
    float* out[]{a.data(), b.data()};
    for (unsigned i=0; i<frames; i+=512) {
      const unsigned n = std::min(512u,frames-i);
      if (!silent) {
        for (unsigned j=0; j<n; ++j)
          for (unsigned ch=0; ch<count; ++ch)
            out[ch][j] = format.decode(data+((i+j)*format.channels+ch)*(format.bits/8));
      }
      input.process(int(format.hz),out,int(count),int(n));
      if (playback.monitor) mixer.push(out,count,n);
    }
  }

  HRESULT stream() {
    Event ready, writable;
    Output output;
    if (!ready.handle) return HRESULT_FROM_WIN32(GetLastError());
    ComPtr<IMMDeviceEnumerator> enumerator;
    ComPtr<IMMDevice> device;
    ComPtr<IAudioClient> audio;
    ComPtr<IAudioCaptureClient> capture;
    HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,
                                  IID_PPV_ARGS(enumerator.GetAddressOf()));
    if (FAILED(hr)) return hr;
    stage = "open_device";
    hr = id.empty() ? enumerator->GetDefaultAudioEndpoint(eCapture,eConsole,&device)
                    : enumerator->GetDevice(id.c_str(),&device);
    if (FAILED(hr)) return hr;
    stage = "initialize";
    if (FAILED(hr = initialize(device.Get(),audio,format,playback.monitor && playback.lowLatency))) return hr;
    if (FAILED(hr = audio->SetEventHandle(ready.handle))) return hr;
    if (FAILED(hr = audio->GetService(IID_PPV_ARGS(capture.GetAddressOf())))) return hr;
    const bool sound = playback.enabled();
    if (sound) {
      stage = "output_open";
      if (!writable.handle) return E_FAIL;
      if (playback.monitor == 2 && format.channels < 2) {
        stage = "input_2_missing";
        return E_INVALIDARG;
      }
      hr = output.open(enumerator.Get(),outputId,writable.handle,playback,format,mixer,outputFormat);
      if (FAILED(hr)) return hr;
    }
    AudioPriority priority;
    mmcss = priority.handle != nullptr;
    stage = "start";
    if (FAILED(hr = audio->Start())) return hr;
    stage = "capture";
    online.store(true);
    HANDLE events[]{quit,ready.handle,writable.handle};
    auto lastCapture = GetTickCount64(), lastOutput = lastCapture;
    for (;;) {
      DWORD event = WaitForMultipleObjects(sound && packets ? 3 : 2,events,FALSE,2000);
      if (event == WAIT_OBJECT_0) return audio->Stop();
      if (event == WAIT_TIMEOUT) return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
      const auto now = GetTickCount64();
      if (now-lastCapture > 2000) return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
      if (sound && now-lastOutput > 2000) {
        stage = "output_timeout";
        return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
      }
      if (event!=WAIT_OBJECT_0+1 && event!=WAIT_OBJECT_0+2) return E_FAIL;
      // A render notification can race the capture event. Drain packets
      // already available before deciding that the monitor needs silence.
      while (WaitForSingleObject(quit,0) == WAIT_TIMEOUT) {
        BYTE* data = nullptr;
        UINT32 n = 0;
        DWORD flags = 0;
        hr = capture->GetBuffer(&data,&n,&flags,nullptr,nullptr);
        if (hr == AUDCLNT_S_BUFFER_EMPTY) break;
        if (FAILED(hr)) return hr;
        // Never silently shorten the time axis after an input dropout.
        if (packets && (flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY)) {
          capture->ReleaseBuffer(n);
          stage = "discontinuity";
          return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
        }
        const bool silent = flags & AUDCLNT_BUFFERFLAGS_SILENT;
        if (!silent && !data) return E_POINTER;
        feed(data,n,silent);
        if (FAILED(hr = capture->ReleaseBuffer(n))) return hr;
        // The internal grid begins at the first input sample. Device startup
        // can take hundreds of ms. Start and fill playback once
        // capture is delivering audio, even when the input is silent.
        if (sound && !packets) {
          stage = "output_start";
          if (FAILED(hr = output.start(mixer,played))) return hr;
          stage = "capture";
          lastOutput = now;
        }
        lastCapture = now;
        ++packets;
        frames += n;
        latestFrame.store(frames,std::memory_order_relaxed);
        if (silent) silentFrames += n;
        maxPacket = std::max(maxPacket,n);
      }
      if (event == WAIT_OBJECT_0+2) {
        if (FAILED(hr = output.fill(mixer,played))) {
          stage = "output_write";
          return hr;
        }
        lastOutput = now;
      }
    }
  }

public:
  // format becomes immutable when online is published. Other fields are
  // consumed after joining the worker or observing finished.
  Format format, outputFormat;
  bool mmcss = false;
  bv::Mixer mixer; // read only after stop()
  const char* stage = "init";
  std::atomic<unsigned> rhythm{0};
  std::atomic<int> division{1};
  std::atomic<long long> played{-1};
  std::atomic<unsigned long long> latestFrame{0};
  std::atomic<bool> online{false}, finished{false};
  HRESULT result = S_OK;
  unsigned long long packets = 0, frames = 0, silentFrames = 0;
  UINT32 maxPacket = 0;

  bool usingAsio = false;
  asio::Stream direct;
  ULONGLONG lastChange=0;
  unsigned long long lastCursor=0;

  explicit Capture(bv::Input& stream) : input(stream), direct(stream,mixer,latestFrame) {}
  ~Capture() {
    stop();
    if (quit) CloseHandle(quit);
  }
  void start(const std::wstring& selected, const std::wstring& sink, bv::Playback options,
             HWND owner, const asio::Device* device, unsigned requested) {
    usingAsio = device!=nullptr;
    rhythm=options.rhythm;
    options.liveRhythm=&rhythm;
    division=options.division;
    options.liveDivision=&division;
    playback = options;
    outputId = sink;
    outputFormat = {};
    mmcss = false;
    mixer = {};
    id = selected;
    stage = "init";
    format = {};
    online = finished = false;
    latestFrame = 0;
    played=-1;
    input.preparePractice(options.countIn);
    packets = frames = silentFrames = maxPacket = 0;
    result = S_OK;
    if (device) {
      stage = "asio_connect";
      direct.clearStatus();
      asio::Instance instance;
      result=asio::connect(*device,owner,instance);
      if (SUCCEEDED(result)) {
        try { result=direct.open(std::move(instance),options,requested,stage); }
        catch (const std::bad_alloc&) { result=E_OUTOFMEMORY; }
      }
      if (FAILED(result)) {
        direct.close();
        finished=true;
        return;
      }
      auto describe=[&](Format& f,unsigned ch,unsigned index,long latency) {
        f.hz=direct.hz;
        f.channels=ch;
        f.floating=direct.codec(index).floating;
        f.bits=direct.codec(index).bits;
        f.buffer=f.periodFrames=direct.frames;
        f.period=10000000LL*f.buffer/f.hz;
        f.latency=latency<0?-10000:10000000LL*latency/f.hz;
      };
      describe(format,direct.ins,0,direct.inputDelay);
      if (direct.outs) describe(outputFormat,direct.outs,direct.ins,direct.outputDelay);
      lastChange=GetTickCount64();
      lastCursor=0;
      online=true;
      return;
    }
    if (!quit || !ResetEvent(quit)) {
      result = E_FAIL;
      finished = true;
      return;
    }
    try {
      worker = std::thread([this] {
        result = CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        if (SUCCEEDED(result)) {
          try { result = stream(); }
          catch (const std::bad_alloc&) { result = E_OUTOFMEMORY; }
          CoUninitialize();
        }
        finished = true;
      });
    } catch (const std::system_error&) {
      result = E_OUTOFMEMORY;
      finished = true;
    }
  }
  void poll() {
    if (!usingAsio || !online || finished) return;
    const auto pos=latestFrame.load();
    if (pos!=lastCursor) {
      lastCursor=pos;
      lastChange=GetTickCount64();
    }
    if (direct.resetReason() || GetTickCount64()-lastChange>2500) {
      stage=direct.resetReason()?"asio_changed":"asio_timeout";
      result=E_ABORT;
      finished=true;
    }
  }
  void stop() {
    if (usingAsio) {
      direct.close();
      frames=latestFrame.load();
      maxPacket=format.buffer;
      packets=maxPacket ? frames/maxPacket : 0;
    }
    if (worker.joinable()) {
      SetEvent(quit);
      worker.join();
    }
  }
};
} // namespace win
