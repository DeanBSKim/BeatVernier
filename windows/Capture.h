#pragma once
#include "Timing.h"
#include <windows.h>
#include <audioclient.h>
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

inline HRESULT devices(std::vector<Endpoint>& list) {
  list.clear();
  ComPtr<IMMDeviceEnumerator> enumerator;
  HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                IID_PPV_ARGS(enumerator.GetAddressOf()));
  if (FAILED(hr)) return hr;
  ComPtr<IMMDeviceCollection> collection;
  hr = enumerator->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE, &collection);
  if (FAILED(hr)) return hr;
  UINT count = 0;
  if (FAILED(hr = collection->GetCount(&count))) return hr;
  constexpr PROPERTYKEY nameKey{{0xa45c254e,0xdf1c,0x4efd,{0x80,0x20,0x67,0xd1,0x46,0xa8,0x50,0xe0}},14};
  for (UINT i=0; i<count && i<256; ++i) {
    ComPtr<IMMDevice> device;
    ComPtr<IPropertyStore> props;
    wchar_t* id = nullptr;
    if (FAILED(collection->Item(i, &device)) || FAILED(device->GetId(&id))) continue;
    Endpoint entry{id,L"Input " + std::to_wstring(i+1)};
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

// Only the capture thread touches the WASAPI objects. All disk I/O and
// diagnostics formatting happen on the UI thread after consuming events.
class Capture {
  HANDLE quit = CreateEventW(nullptr,TRUE,FALSE,nullptr);
  std::thread worker;
  std::wstring id;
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
    }
  }

  HRESULT stream() {
    Event ready;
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
    stage = "activate";
    hr = device->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,
                          reinterpret_cast<void**>(audio.GetAddressOf()));
    if (FAILED(hr)) return hr;
    WAVEFORMATEX* f = nullptr;
    stage = "format";
    if (FAILED(hr = audio->GetMixFormat(&f))) return hr;
    std::unique_ptr<WAVEFORMATEX,decltype(&CoTaskMemFree)> mix(f,&CoTaskMemFree);
    if (!format.read(f)) return AUDCLNT_E_UNSUPPORTED_FORMAT;
    stage = "initialize";
    hr = audio->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_EVENTCALLBACK,
                           0,0,f,nullptr);
    if (FAILED(hr)) return hr;
    audio->GetBufferSize(&format.buffer);
    audio->GetDevicePeriod(&format.period,nullptr);
    audio->GetStreamLatency(&format.latency);
    if (FAILED(hr = audio->SetEventHandle(ready.handle))) return hr;
    if (FAILED(hr = audio->GetService(IID_PPV_ARGS(capture.GetAddressOf())))) return hr;
    stage = "start";
    if (FAILED(hr = audio->Start())) return hr;
    stage = "capture";
    online.store(true);
    HANDLE events[]{quit,ready.handle};
    for (;;) {
      DWORD event = WaitForMultipleObjects(2,events,FALSE,2000);
      if (event == WAIT_OBJECT_0) return audio->Stop();
      if (event == WAIT_TIMEOUT) return HRESULT_FROM_WIN32(ERROR_TIMEOUT);
      if (event != WAIT_OBJECT_0+1) return E_FAIL;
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
        ++packets;
        frames += n;
        latestFrame.store(frames,std::memory_order_relaxed);
        if (silent) silentFrames += n;
        maxPacket = std::max(maxPacket,n);
      }
    }
  }

public:
  // format becomes immutable when online is published. Other fields are
  // consumed after joining the worker or observing finished.
  Format format;
  const char* stage = "init";
  std::atomic<unsigned long long> latestFrame{0};
  std::atomic<bool> online{false}, finished{false};
  HRESULT result = S_OK;
  unsigned long long packets = 0, frames = 0, silentFrames = 0;
  UINT32 maxPacket = 0;

  explicit Capture(bv::Input& stream) : input(stream) {}
  ~Capture() {
    stop();
    if (quit) CloseHandle(quit);
  }
  void start(const std::wstring& selected) {
    id = selected;
    stage = "init";
    format = {};
    online = finished = false;
    latestFrame = 0;
    packets = frames = silentFrames = maxPacket = 0;
    result = S_OK;
    if (!quit || !ResetEvent(quit)) {
      result = E_FAIL;
      finished = true;
      return;
    }
    try {
      worker = std::thread([this] {
        result = CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        if (SUCCEEDED(result)) {
          result = stream();
          CoUninitialize();
        }
        finished = true;
      });
    } catch (const std::system_error&) {
      result = E_OUTOFMEMORY;
      finished = true;
    }
  }
  void stop() {
    if (worker.joinable()) {
      SetEvent(quit);
      worker.join();
    }
  }
};
} // namespace win
