#pragma once

#include "Export.h"
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <cstdio>
#include <cstring>
#include <string>

namespace win {

inline bool makeDir(const std::wstring& path) {
  return CreateDirectoryW(path.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS;
}

inline std::wstring exportsFolder() {
  wchar_t base[MAX_PATH]{};
  if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA | CSIDL_FLAG_CREATE,
                              nullptr, SHGFP_TYPE_CURRENT, base)))
    return {};
  std::wstring root = std::wstring(base) + L"\\BeatVernier";
  if (!makeDir(root)) return {};
  root += L"\\Exports";
  if (!makeDir(root)) return {};
  return root;
}

inline void exportTimestamps(std::string& display, std::string& fileStamp) {
  SYSTEMTIME t{};
  GetLocalTime(&t);
  char d[32]{}, f[32]{};
  std::snprintf(d, sizeof d, "%04u-%02u-%02u %02u:%02u:%02u",
                t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
  std::snprintf(f, sizeof f, "%04u%02u%02u-%02u%02u%02u-%03u",
                t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
  display = d;
  fileStamp = f;
}

inline std::wstring utf8ToWide(const std::string& utf8) {
  if (utf8.empty()) return {};
  const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), nullptr, 0);
  if (n <= 0) return {};
  std::wstring out(static_cast<std::size_t>(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), out.data(), n);
  return out;
}

inline bool writeUtf8File(const std::wstring& path, const std::string& data) {
  FILE* f = _wfopen(path.c_str(), L"wb");
  if (!f) return false;
  const bool ok = (data.empty() || std::fwrite(data.data(), 1, data.size(), f) == data.size()) &&
                  std::fflush(f) == 0;
  std::fclose(f);
  return ok;
}

inline bool copyUtf8Clipboard(HWND owner, const std::string& utf8) {
  const std::wstring wide = utf8ToWide(utf8);
  if (wide.empty()) return false;
  const std::size_t bytes = (wide.size() + 1) * sizeof(wchar_t);
  HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
  if (!mem) return false;
  void* dst = GlobalLock(mem);
  if (!dst) {
    GlobalFree(mem);
    return false;
  }
  std::memcpy(dst, wide.c_str(), bytes);
  GlobalUnlock(mem);
  if (!OpenClipboard(owner)) {
    GlobalFree(mem);
    return false;
  }
  EmptyClipboard();
  if (!SetClipboardData(CF_UNICODETEXT, mem)) {
    CloseClipboard();
    GlobalFree(mem);
    return false;
  }
  CloseClipboard();
  return true;
}

inline bool exportSession(HWND owner, const bv::ExportSession& session, bv::ExportFormat fmt,
                          const std::string& fileStamp, std::wstring& lastFile) {
  const std::string body = bv::formatExport(session, fmt);
  if (body.empty()) return false;
  if (fmt == bv::ExportFormat::AiClipboard)
    return copyUtf8Clipboard(owner, body);
  const std::wstring folder = exportsFolder();
  if (folder.empty()) return false;
  const std::wstring name = utf8ToWide(bv::makeFilename(fileStamp, session, fmt));
  if (name.empty()) return false;
  const std::wstring full = folder + L"\\" + name;
  if (!writeUtf8File(full, body)) return false;
  lastFile = full;
  return true;
}

inline void openExportFolder(HWND owner, const std::wstring& lastFile) {
  if (!lastFile.empty() && GetFileAttributesW(lastFile.c_str()) != INVALID_FILE_ATTRIBUTES) {
    const std::wstring arg = L"/select,\"" + lastFile + L"\"";
    if (reinterpret_cast<INT_PTR>(ShellExecuteW(owner, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOW)) > 32)
      return;
  }
  const std::wstring folder = exportsFolder();
  if (!folder.empty())
    ShellExecuteW(owner, L"open", folder.c_str(), nullptr, nullptr, SW_SHOW);
}

} // namespace win
