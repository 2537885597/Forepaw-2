// Forepaw-2 uninstaller: stops the app, restores the default cursors, removes shortcuts,
// registry entries and program files. User data (%LOCALAPPDATA%\Forepaw-2: config, skins,
// plugins, sounds) is preserved unless --purge is passed.
//
// Usage: Uninstall.exe [--silent] [--purge]

#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <shellapi.h>
#include <tlhelp32.h>

#include <algorithm>
#include <string>
#include <vector>

#include "core/common.h"

using namespace fp;

namespace {

std::wstring KnownFolder(REFKNOWNFOLDERID id) {
  PWSTR p = nullptr;
  if (FAILED(SHGetKnownFolderPath(id, 0, nullptr, &p)) || !p) return std::wstring();
  std::wstring s = p;
  CoTaskMemFree(p);
  return s;
}

std::wstring Lower(std::wstring s) {
  for (auto& c : s) c = static_cast<wchar_t>(towlower(c));
  return s;
}

std::wstring NormalizeDir(std::wstring d) {
  for (auto& c : d) {
    if (c == L'/') c = L'\\';
  }
  while (d.size() > 3 && d.back() == L'\\') d.pop_back();
  return Lower(d);
}

bool ReadLinkTarget(const std::wstring& linkPath, std::wstring& target) {
  IShellLinkW* link = nullptr;
  if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, reinterpret_cast<void**>(&link)))) {
    return false;
  }
  IPersistFile* file = nullptr;
  bool ok = false;
  if (SUCCEEDED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&file))) && file) {
    if (SUCCEEDED(file->Load(linkPath.c_str(), STGM_READ))) {
      wchar_t buf[MAX_PATH * 2] = {0};
      if (SUCCEEDED(link->GetPath(buf, MAX_PATH * 2, nullptr, 0))) {
        target = buf;
        ok = true;
      }
    }
    file->Release();
  }
  link->Release();
  return ok;
}

// Deletes a .lnk only when it points at the given exe (so we never remove unrelated shortcuts).
void RemoveOwnedShortcut(const std::wstring& linkPath, const std::wstring& expectedTarget) {
  if (!FileExists(Narrow(linkPath))) return;
  std::wstring target;
  if (ReadLinkTarget(linkPath, target) && NormalizeDir(target) == NormalizeDir(expectedTarget)) {
    SetFileAttributesW(linkPath.c_str(), FILE_ATTRIBUTE_NORMAL);
    DeleteFileW(linkPath.c_str());
  }
}

bool RunAndWait(const std::wstring& exe, const std::wstring& args, DWORD timeoutMs) {
  if (exe.empty() || !FileExists(Narrow(exe))) return false;
  std::wstring cmd = L"\"" + exe + L"\"";
  if (!args.empty()) cmd += L" " + args;
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  std::vector<wchar_t> buf(cmd.begin(), cmd.end());
  buf.push_back(0);
  if (!CreateProcessW(exe.c_str(), buf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
    return false;
  }
  const DWORD w = WaitForSingleObject(pi.hProcess, timeoutMs);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return w == WAIT_OBJECT_0;
}

// Fallback for instances that cannot be reached through --quit (for example ones started
// with a custom --data-dir): terminate Forepaw-2.exe processes launched from this install dir.
void KillProcessesInDir(const std::wstring& dir, const std::wstring& exeName) {
  const std::wstring prefix = NormalizeDir(dir) + L"\\";
  const std::wstring wanted = Lower(exeName);
  HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snap == INVALID_HANDLE_VALUE) return;
  PROCESSENTRY32W pe{};
  pe.dwSize = sizeof(pe);
  if (Process32FirstW(snap, &pe)) {
    do {
      if (Lower(pe.szExeFile) != wanted) continue;
      HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pe.th32ProcessID);
      if (!h) continue;
      wchar_t path[MAX_PATH * 2] = {0};
      DWORD len = MAX_PATH * 2;
      if (QueryFullProcessImageNameW(h, 0, path, &len)) {
        const std::wstring full = NormalizeDir(path);
        if (full.rfind(prefix, 0) == 0) {
          TerminateProcess(h, 0);
          WaitForSingleObject(h, 2000);
        }
      }
      CloseHandle(h);
    } while (Process32NextW(snap, &pe));
  }
  CloseHandle(snap);
}

// Moves a file out of the way or schedules deletion at reboot when it cannot be removed now.
void RemoveFileForce(const std::wstring& path) {
  SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
  if (DeleteFileW(path.c_str())) return;
  MoveFileExW(path.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
}

void RemoveDirContents(HWND progress, const std::wstring& dir, const std::wstring& selfName) {
  WIN32_FIND_DATAW fd{};
  HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
  if (h == INVALID_HANDLE_VALUE) return;
  do {
    const std::wstring name = fd.cFileName;
    if (name == L"." || name == L"..") continue;
    if (Lower(name) == Lower(selfName)) continue;  // running uninstaller removes itself via cmd
    const std::wstring full = dir + L"\\" + name;
    if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
      RemoveDirContents(progress, full, selfName);
      SetFileAttributesW(full.c_str(), FILE_ATTRIBUTE_NORMAL);
      if (!RemoveDirectoryW(full.c_str())) MoveFileExW(full.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
    } else {
      RemoveFileForce(full);
    }
  } while (FindNextFileW(h, &fd));
  FindClose(h);
}

void ScheduleFolderCleanup(const std::wstring& dir) {
  // cmd /s /c strips the outer quotes and runs: ping ... & rmdir /s /q "<dir>"
  std::wstring cmd = L"cmd.exe /d /s /c \"ping -n 2 127.0.0.1 >nul & rmdir /s /q \"" + dir + L"\"\"";
  const std::wstring temp = KnownFolder(FOLDERID_LocalAppData);
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  std::vector<wchar_t> buf(cmd.begin(), cmd.end());
  buf.push_back(0);
  if (CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, temp.c_str(), &si, &pi)) {
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
  } else {
    MoveFileExW(dir.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
  }
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
  int argc = 0;
  LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  bool silent = false, purge = false;
  for (int i = 1; i < argc; ++i) {
    std::wstring a = argv[i];
    for (auto& c : a) c = static_cast<wchar_t>(towlower(c));
    if (a == L"--silent" || a == L"/s") silent = true;
    else if (a == L"--purge") purge = true;
  }
  if (argv) LocalFree(argv);

  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

  const std::wstring dir = Widen(ExeDir());
  const std::wstring exe = dir + L"\\Forepaw-2.exe";
  const std::wstring self = Widen(ExePath());
  std::wstring selfName = self;
  const size_t slash = selfName.find_last_of(L"\\/");
  if (slash != std::wstring::npos) selfName = selfName.substr(slash + 1);

  if (!silent) {
    std::wstring content = L"将移除 Forepaw-2 的程序文件、开始菜单与桌面快捷方式，并恢复 Windows 默认系统光标。\n\n";
    content += L"安装位置：" + dir + L"\n\n";
    content += L"你的个人设置、插件和音效保存在 %LOCALAPPDATA%\\Forepaw-2，卸载后仍然保留";
    content += purge ? L"（已指定 --purge，将一并清除）。\n\n" : L"；如需彻底清除，可用参数 --purge 再次运行本卸载程序。\n\n";
    content += L"确定要卸载 Forepaw-2 吗？";
    if (MessageBoxW(nullptr, content.c_str(), L"卸载 Forepaw-2", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) {
      CoUninitialize();
      return 0;
    }
  }

  // 1) Ask a running instance to quit; if one is still alive (e.g. started with a custom
  //    --data-dir), terminate processes that live in this install dir. Then restore cursors.
  RunAndWait(exe, L"--quit --no-dialog", 4000);
  KillProcessesInDir(dir, L"Forepaw-2.exe");
  RunAndWait(exe, L"--restore --no-dialog", 3000);

  // 2) Shortcuts (only those pointing at this install).
  {
    const std::wstring programs = KnownFolder(FOLDERID_Programs);
    if (!programs.empty()) {
      const std::wstring smFolder = programs + L"\\Forepaw-2";
      RemoveOwnedShortcut(smFolder + L"\\Forepaw-2.lnk", exe);
      RemoveDirectoryW(smFolder.c_str());
    }
    const std::wstring desktop = KnownFolder(FOLDERID_Desktop);
    if (!desktop.empty()) RemoveOwnedShortcut(desktop + L"\\Forepaw-2.lnk", exe);
  }

  // 3) Registry: uninstall entry + autostart value.
  RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Forepaw-2");
  HKEY runKey = nullptr;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_SET_VALUE, &runKey) ==
      ERROR_SUCCESS) {
    RegDeleteValueW(runKey, L"Forepaw-2");
    RegCloseKey(runKey);
  }

  // 4) Files.
  RemoveDirContents(nullptr, dir, selfName);
  if (purge) {
    const std::wstring local = KnownFolder(FOLDERID_LocalAppData);
    if (!local.empty()) RemoveTree(Narrow(local + L"\\Forepaw-2"));
  }

  if (!silent) {
    MessageBoxW(nullptr,
                L"Forepaw-2 已卸载，系统光标已恢复为 Windows 默认样式。\n\n谢谢你用过 Forepaw-2，前前会想你的。",
                L"卸载 Forepaw-2", MB_OK | MB_ICONINFORMATION);
  }

  // 5) Remove the uninstaller itself and the (now empty) install folder shortly after exit.
  ScheduleFolderCleanup(dir);
  CoUninitialize();
  return 0;
}