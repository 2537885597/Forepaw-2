#include "core/common.h"

#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <shellapi.h>

namespace fs = std::filesystem;

namespace fp {

namespace {
std::string g_data_dir_override;
}

std::wstring Widen(const std::string& s) {
  if (s.empty()) return std::wstring();
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
  std::wstring w(static_cast<size_t>(n), L'\0');
  if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
  return w;
}

std::string Narrow(const std::wstring& s) {
  if (s.empty()) return std::string();
  int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
  std::string out(static_cast<size_t>(n), '\0');
  if (n > 0) WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n, nullptr, nullptr);
  return out;
}

std::string Trim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
  return s.substr(a, b - a);
}

std::string ToLower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

bool StartsWith(const std::string& s, const std::string& prefix) {
  return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

bool EndsWith(const std::string& s, const std::string& suffix) {
  return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

std::vector<std::string> Split(const std::string& s, char sep) {
  std::vector<std::string> out;
  size_t start = 0;
  while (true) {
    size_t pos = s.find(sep, start);
    if (pos == std::string::npos) {
      out.push_back(s.substr(start));
      break;
    }
    out.push_back(s.substr(start, pos - start));
    start = pos + 1;
  }
  return out;
}

std::string Join(const std::vector<std::string>& parts, const std::string& sep) {
  std::string out;
  for (size_t i = 0; i < parts.size(); ++i) {
    if (i) out += sep;
    out += parts[i];
  }
  return out;
}

std::string ReplaceAll(std::string s, const std::string& from, const std::string& to) {
  if (from.empty()) return s;
  size_t pos = 0;
  while ((pos = s.find(from, pos)) != std::string::npos) {
    s.replace(pos, from.size(), to);
    pos += to.size();
  }
  return s;
}

std::string Format(const char* fmt, ...) {
  char buf[2048];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  return std::string(buf);
}

std::string ExePath() {
  std::wstring buf(1024, L'\0');
  DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
  while (n >= buf.size()) {
    buf.resize(buf.size() * 2);
    n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
  }
  buf.resize(n);
  return Narrow(buf);
}

std::string ExeDir() { return ParentDir(ExePath()); }

void SetDataDirOverride(const std::string& dir) {
  if (!dir.empty()) g_data_dir_override = dir;
}

std::string DataDir() {
  if (!g_data_dir_override.empty()) return g_data_dir_override;
  wchar_t buf[1024];
  DWORD n = GetEnvironmentVariableW(L"FOREPAW2_DATA_DIR", buf, 1024);
  if (n > 0 && n < 1024) return Narrow(std::wstring(buf, n));
  n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, 1024);
  std::string base = (n > 0 && n < 1024) ? Narrow(std::wstring(buf, n)) : ExeDir();
  return JoinPath(base, "Forepaw-2");
}

std::string JoinPath(const std::string& a, const std::string& b) {
  if (a.empty()) return b;
  if (b.empty()) return a;
  char last = a.back();
  if (last == '\\' || last == '/') return a + b;
  return a + "\\" + b;
}

std::string ParentDir(const std::string& path) {
  size_t pos = path.find_last_of("\\/");
  if (pos == std::string::npos) return std::string();
  return path.substr(0, pos);
}

bool EnsureDir(const std::string& dir) {
  if (dir.empty()) return false;
  std::error_code ec;
  fs::create_directories(fs::u8path(dir), ec);
  return !ec || fs::is_directory(fs::u8path(dir));
}

bool FileExists(const std::string& path) {
  std::error_code ec;
  return fs::is_regular_file(fs::u8path(path), ec);
}

bool DirExists(const std::string& path) {
  std::error_code ec;
  return fs::is_directory(fs::u8path(path), ec);
}

bool ReadFileBytes(const std::string& path, std::string& out) {
  FILE* f = _wfopen(Widen(path).c_str(), L"rb");
  if (!f) return false;
  out.clear();
  char buf[65536];
  size_t n;
  while ((n = fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
  bool ok = ferror(f) == 0;
  fclose(f);
  return ok;
}

bool WriteFileBytes(const std::string& path, const std::string& data) {
  std::string parent = ParentDir(path);
  if (!parent.empty()) EnsureDir(parent);
  FILE* f = _wfopen(Widen(path).c_str(), L"wb");
  if (!f) return false;
  size_t written = data.empty() ? 0 : fwrite(data.data(), 1, data.size(), f);
  int rc = fclose(f);
  return written == data.size() && rc == 0;
}

bool ReadTextFile(const std::string& path, std::string& out) {
  if (!ReadFileBytes(path, out)) return false;
  // Strip a UTF-8 BOM if present.
  if (out.size() >= 3 && static_cast<unsigned char>(out[0]) == 0xEF &&
      static_cast<unsigned char>(out[1]) == 0xBB && static_cast<unsigned char>(out[2]) == 0xBF) {
    out.erase(0, 3);
  }
  return true;
}

bool WriteTextFile(const std::string& path, const std::string& data) { return WriteFileBytes(path, data); }

bool RemoveTree(const std::string& path) {
  std::error_code ec;
  fs::remove_all(fs::u8path(path), ec);
  return !ec;
}

std::vector<std::string> ListDirs(const std::string& dir) {
  std::vector<std::string> out;
  std::error_code ec;
  for (const auto& entry : fs::directory_iterator(fs::u8path(dir), ec)) {
    if (ec) break;
    if (entry.is_directory(ec)) out.push_back(Narrow(entry.path().filename().wstring()));
  }
  std::sort(out.begin(), out.end());
  return out;
}

std::vector<std::string> ListFiles(const std::string& dir) {
  std::vector<std::string> out;
  std::error_code ec;
  for (const auto& entry : fs::directory_iterator(fs::u8path(dir), ec)) {
    if (ec) break;
    if (entry.is_regular_file(ec)) out.push_back(Narrow(entry.path().filename().wstring()));
  }
  std::sort(out.begin(), out.end());
  return out;
}

bool IsSafeId(const std::string& s) {
  if (s.empty() || s.size() > 48) return false;
  if (s[0] == '.' || s[0] == '-') return false;
  for (char c : s) {
    bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
    if (!ok) return false;
  }
  return true;
}

bool IsPathInside(const std::string& root, const std::string& child) {
  std::error_code ec;
  fs::path r = fs::weakly_canonical(fs::u8path(root), ec);
  if (ec) return false;
  fs::path c = fs::weakly_canonical(fs::u8path(child), ec);
  if (ec) return false;
  std::string rs = ToLower(Narrow(r.wstring()));
  std::string cs = ToLower(Narrow(c.wstring()));
  if (cs.size() < rs.size()) return false;
  if (cs.compare(0, rs.size(), rs) != 0) return false;
  if (cs.size() == rs.size()) return true;
  char sep = cs[rs.size()];
  return sep == '\\' || sep == '/';
}

uint64_t NowMs() { return GetTickCount64(); }

int64_t UnixMs() {
  FILETIME ft;
  GetSystemTimeAsFileTime(&ft);
  ULARGE_INTEGER ui;
  ui.LowPart = ft.dwLowDateTime;
  ui.HighPart = ft.dwHighDateTime;
  return static_cast<int64_t>((ui.QuadPart - 116444736000000000ULL) / 10000ULL);
}

std::vector<std::string> CommandLineArgsUtf8() {
  std::vector<std::string> out;
  int argc = 0;
  LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  if (!argv) return out;
  for (int i = 0; i < argc; ++i) out.push_back(Narrow(argv[i]));
  LocalFree(argv);
  return out;
}

bool OpenFolder(const std::string& path) {
  std::wstring w = Widen(path);
  HINSTANCE r = ShellExecuteW(nullptr, L"open", w.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
  return reinterpret_cast<INT_PTR>(r) > 32;
}

}  // namespace fp