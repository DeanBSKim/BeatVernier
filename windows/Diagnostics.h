#pragma once
#include "Timing.h"
#include <windows.h>
#include <shlobj.h>
#include <cstdio>
#include <cstdarg>
#include <string>
#include <cmath>
#include <bit>
#include <cwchar>

namespace win {
class Diagnostics {
  FILE* events = nullptr;
  FILE* hits = nullptr;
  const ULONGLONG start = GetTickCount64();

  static bool directory(const std::wstring& path) {
    return CreateDirectoryW(path.c_str(),nullptr) || GetLastError() == ERROR_ALREADY_EXISTS;
  }

public:
  std::wstring folder;
  bool failed = false;

  bool open() {
    wchar_t base[MAX_PATH]{};
    if (FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA | CSIDL_FLAG_CREATE,
                                nullptr,SHGFP_TYPE_CURRENT,base))) return false;
    folder = std::wstring(base) + L"\\BeatVernier";
    if (!directory(folder)) return false;
    folder += L"\\Logs";
    if (!directory(folder)) return false;
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t stamp[80];
    std::swprintf(stamp,80,L"\\%04u%02u%02u-%02u%02u%02u-%03u-%lu",t.wYear,t.wMonth,t.wDay,
                  t.wHour,t.wMinute,t.wSecond,t.wMilliseconds,GetCurrentProcessId());
    folder += stamp;
    if (!CreateDirectoryW(folder.c_str(),nullptr)) return false;
    events = _wfopen((folder+L"\\session.log").c_str(),L"wb");
    hits = _wfopen((folder+L"\\hits.csv").c_str(),L"wb");
    if (!events || !hits) return false;
    if (std::fprintf(hits,"take,hit_no,kind,sample,sample_rate_hz,time_ms,step,delta_ms,bpm,grid_denominator,gate_db,offset_ms\r\n") < 0 ||
        std::fflush(hits)) return false;
    using VersionFn = LONG (WINAPI*)(OSVERSIONINFOW*);
    auto version = std::bit_cast<VersionFn>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"RtlGetVersion"));
    OSVERSIONINFOW os{};
    os.dwOSVersionInfoSize = sizeof(os);
    if (version) version(&os);
    event("startup BeatVernier=%s arch=x64 os=%lu.%lu.%lu audio=WASAPI_shared raw_audio_saved=no",
          BV_VERSION,os.dwMajorVersion,os.dwMinorVersion,os.dwBuildNumber);
    return !failed;
  }

  void event(const char* fmt, ...) {
    if (!events) return;
    va_list args;
    va_start(args,fmt);
    if (std::fprintf(events,"[%llu ms] ",GetTickCount64()-start)<0 ||
        std::vfprintf(events,fmt,args)<0 || std::fputs("\r\n",events)==EOF || std::fflush(events))
      failed = true;
    va_end(args);
  }

  void hit(unsigned take, unsigned index, const bv::Hit& hit, unsigned hz, const bv::Settings& s) {
    if (!hits || !hz) return;
    if (std::fprintf(hits,"%u,%u,%s,%lld,%u,%.4f,%lld,",take,index,hit.reference?"reference":"scored",
                     static_cast<long long>(hit.sample),hz,hit.sample*1000./hz,static_cast<long long>(hit.step))<0 ||
        (!hit.reference && std::fprintf(hits,"%.4f",hit.deltaMs)<0) ||
        std::fprintf(hits,",%d,%d,%d,%.1f\r\n",s.bpm,4*s.division,s.gateDb,
                     s.mode==bv::Mode::First ? 0. : s.offset/10.)<0 || std::fflush(hits))
      failed = true;
  }

  ~Diagnostics() {
    if (events) std::fclose(events);
    if (hits) std::fclose(hits);
  }
};

// Deterministic timestamps only, no device or speaker access. This runs on
// a separate Input so the test never changes the player's settings or CSV.
inline bool selfTest(Diagnostics& log, bool checkOnly) {
  if (checkOnly) log.event("offline_check synthetic_csv=yes no_device=yes");
  unsigned testNumber = 0;
  bool ok = true;
  for (int hz : {44100,48000,96000}) {
    ++testNumber;
    bv::Input input;
    bv::Settings config{120,1,-36,bv::Mode::Internal,100};
    const auto take = input.start(config);
    const int positions[]{hz/100,hz/2 + hz/200,hz + hz*18/1000};
    int hits = 0;
    double maxError = 0;
    for (int base=0; base<hz*2; base+=127) {
      float v[127]{};
      float* in[]{v};
      for (int at : positions) if (at>=base && at<base+127) v[at-base] = 0.4f;
      input.process(hz,in,1,127);
    }
    input.drain(take,[&](bv::Hit hit) {
      constexpr double target[]{0,-5,8};
      if (hits >= 3 || hit.step != hits || hit.sample != positions[hits]) ok=false;
      if (hits < 3) maxError = std::max(maxError,std::abs(hit.deltaMs-target[hits]));
      ++hits;
      if (checkOnly) log.hit(testNumber,hits,hit,hz,config);
    });
    ok &= hits==3 && maxError<=1000./hz && !input.lost(take);
    log.event("selftest rate=%d frames=127 expected=3 detected=%d max_error_ms=%.4f",hz,hits,maxError);
  }
  log.event("SELFTEST %s",ok?"PASS":"FAIL");
  return ok && !log.failed;
}
} // namespace win
