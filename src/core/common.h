#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <windows.h>

namespace fp {

inline constexpr const char* kAppName = "Forepaw-2";
inline constexpr const char* kAppVersion = "1.0.0";
inline constexpr const wchar_t* kAppNameW = L"Forepaw-2";
inline constexpr const wchar_t* kAppVersionW = L"1.0.0";
inline constexpr int kDefaultPort = 27601;
inline constexpr int kMaxPort = 27621;

// ---------- strings ----------
std::wstring Widen(const std::string& s);
std::string Narrow(const std::wstring& s);
std::string Trim(const std::string& s);
std::string ToLower(std::string s);
bool StartsWith(const std::string& s, const std::string& prefix);
bool EndsWith(const std::string& s, const std::string& suffix);
std::vector<std::string> Split(const std::string& s, char sep);
std::string Join(const std::vector<std::string>& parts, const std::string& sep);
std::string ReplaceAll(std::string s, const std::string& from, const std::string& to);
std::string Format(const char* fmt, ...);

// ---------- paths & files (all paths are UTF-8) ----------
std::string ExePath();
std::string ExeDir();
void SetDataDirOverride(const std::string& dir);
std::string DataDir();  // FOREPAW2_DATA_DIR > override > %LOCALAPPDATA%\\Forepaw-2
std::string JoinPath(const std::string& a, const std::string& b);
std::string ParentDir(const std::string& path);
bool EnsureDir(const std::string& dir);
bool FileExists(const std::string& path);
bool DirExists(const std::string& path);
bool ReadFileBytes(const std::string& path, std::string& out);
bool WriteFileBytes(const std::string& path, const std::string& data);
bool ReadTextFile(const std::string& path, std::string& out);
bool WriteTextFile(const std::string& path, const std::string& data);
bool RemoveTree(const std::string& path);
std::vector<std::string> ListDirs(const std::string& dir);
std::vector<std::string> ListFiles(const std::string& dir);
bool IsSafeId(const std::string& s);  // [A-Za-z0-9_-]{1,48}
bool IsPathInside(const std::string& root, const std::string& child);

// ---------- time / misc ----------
uint64_t NowMs();   // monotonic milliseconds
int64_t UnixMs();
std::vector<std::string> CommandLineArgsUtf8();
bool OpenFolder(const std::string& path);

}  // namespace fp