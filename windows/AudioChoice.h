#pragma once
#include "Asio.h"
#include <cwchar>

namespace win {
// Keep the last working ASIO route across launches, never the monitor switch.
// Look up the driver class in the current list. Enumeration order can change.
struct AudioChoice {
  static constexpr unsigned buffers[]{0,32,64,128,256};
  unsigned device=0; // 0 means Windows shared, 1..N are ASIO menu positions
  unsigned buffer=2;

  static AudioChoice load(const std::wstring& path,const std::vector<asio::Device>& list) {
    wchar_t cls[40]{};
    if (GetPrivateProfileStringW(L"Audio",L"ASIO",L"",cls,40,path.c_str())!=38) return {};
    for (unsigned i=0;i<list.size();++i) {
      wchar_t id[40]{};
      if (!StringFromGUID2(list[i].cls,id,40) || std::wcscmp(id,cls)) continue;
      const auto frames=GetPrivateProfileIntW(L"Audio",L"Frames",64,path.c_str());
      for (unsigned j=0;j<std::size(buffers);++j)
        if (frames==buffers[j]) return {i+1,j};
      return {i+1,2};
    }
    return {};
  }

  bool save(const std::wstring& path,const std::vector<asio::Device>& list) const {
    if (!device) return WritePrivateProfileStringW(L"Audio",nullptr,nullptr,path.c_str());
    if (device>list.size() || buffer>=std::size(buffers)) return false;
    wchar_t id[40]{};
    return StringFromGUID2(list[device-1].cls,id,40) &&
      WritePrivateProfileStringW(L"Audio",L"Frames",std::to_wstring(buffers[buffer]).c_str(),path.c_str()) &&
      WritePrivateProfileStringW(L"Audio",L"ASIO",id,path.c_str());
  }
};

// Optional persisted UI language (-1 = auto from Windows locale, 0 = En, 1 = Ko).
inline int loadLang(const std::wstring& path) {
  wchar_t buf[8]{};
  const auto n = GetPrivateProfileStringW(L"UI",L"Lang",L"",buf,8,path.c_str());
  if (!n) return -1;
  if (!std::wcscmp(buf,L"ko")) return 1;
  if (!std::wcscmp(buf,L"en")) return 0;
  return -1;
}

inline void saveLang(const std::wstring& path, bool korean) {
  WritePrivateProfileStringW(L"UI",L"Lang",korean?L"ko":L"en",path.c_str());
}

// Persisted pocket tolerance preset (0 = Tight ±10, 1 = Normal ±15, 2 = Easy ±20).
inline int loadTolerance(const std::wstring& path) {
  const int v = int(GetPrivateProfileIntW(L"UI",L"Tolerance",1,path.c_str()));
  return (v >= 0 && v <= 2) ? v : 1;
}

inline void saveTolerance(const std::wstring& path, int tol) {
  WritePrivateProfileStringW(L"UI",L"Tolerance",std::to_wstring(std::clamp(tol,0,2)).c_str(),path.c_str());
}
}
