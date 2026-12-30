// Forepaw-2 installer stub. The zip payload (Forepaw-2.exe, Uninstall.exe, docs, examples)
// is embedded as RCDATA resource IDR_PAYLOAD and extracted to a per-user directory.
//
// Usage: Forepaw-2-Setup.exe [--silent] [--no-shortcuts] [--no-launch] [--dir=<path>]

#include <windows.h>
#include <commctrl.h>
#include <objbase.h>
#include <shlobj.h>
#include <shellapi.h>

#include <algorithm>
#include <string>
#include <vector>

#include "resource.h"
#include "core/common.h"
#include "core/zip.h"

using namespace fp;

namespace {

struct Options {
  bool silent = false;
  bool noShortcuts = false;
  bool noLaunch = false;
  bool help = false;
  std::wstring dir;
};

std::wstring KnownFolder(REFKNOWNFOLDERID id) {
  PWSTR p = nullptr;
  if (FAILED(SHGetKnownFolderPath(id, 0, nullptr, &p)) || !p) return std::wstring();
  std::wstring s = p;
  CoTaskMemFree(p);
  return s;
}

std::wstring DefaultInstallDir() {
  const std::wstring base = KnownFolder(FOLDERID_LocalAppData);
  if (base.empty()) return Widen(JoinPath(ExeDir(), "Forepaw-2"));
  return base + L"\\Programs\\Forepaw-2";
}

int AskYesNo(const wchar_t* title, const std::wstring& mainText, const std::wstring& content, const wchar_t* yesText,
             const wchar_t* noText) {
  TASKDIALOGCONFIG cfg{};
  cfg.cbSize = sizeof(cfg);
  cfg.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION;
  cfg.pszWindowTitle = title;
  cfg.pszMainIcon = TD_INFORMATION_ICON;
  cfg.pszMainInstruction = mainText.c_str();
  cfg.pszContent = content.c_str();
  TASKDIALOG_BUTTON btns[2] = {{IDYES, yesText}, {IDNO, noText}};
  cfg.pButtons = btns;
  cfg.cButtons = 2;
  int btn = IDNO;
  if (FAILED(TaskDialogIndirect(&cfg, &btn, nullptr, nullptr))) {
    return MessageBoxW(nullptr, content.c_str(), title, MB_YESNO | MB_ICONQUESTION) == IDYES ? IDYES : IDNO;
  }
  return btn;
}

bool CreateShortcut(const std::wstring& linkPath, const std::wstring& target, const std::wstring& workDir,
                    const std::wstring& desc, const std::wstring& iconPath) {
  EnsureDir(ParentDir(Narrow(linkPath)));
  IShellLinkW* link = nullptr;
  if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, reinterpret_cast<void**>(&link)))) {
    return false;
  }
  link->SetPath(target.c_str());
  link->SetWorkingDirectory(workDir.c_str());
  link->SetDescription(desc.c_str());
  link->SetIconLocation(iconPath.c_str(), 0);
  IPersistFile* file = nullptr;
  HRESULT hr = link->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&file));
  bool ok = false;
  if (SUCCEEDED(hr) && file) {
    ok = SUCCEEDED(file->Save(linkPath.c_str(), TRUE));
    file->Release();
  }
  link->Release();
  return ok;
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

bool LaunchDetached(const std::wstring& exe, const std::wstring& args, const std::wstring& workDir) {
  std::wstring cmd = L"\"" + exe + L"\"";
  if (!args.empty()) cmd += L" " + args;
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  std::vector<wchar_t> buf(cmd.begin(), cmd.end());
  buf.push_back(0);
  const std::wstring wd = workDir.empty() ? Widen(ParentDir(Narrow(exe))) : workDir;
  if (!CreateProcessW(exe.c_str(), buf.data(), nullptr, nullptr, FALSE, 0, nullptr, wd.c_str(), &si, &pi)) return false;
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return true;
}

bool SetRegString(HKEY key, const wchar_t* name, const std::wstring& value) {
  return RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                        static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
}

void SetRegDword(HKEY key, const wchar_t* name, DWORD value) {
  RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
}

uint64_t DirSizeBytes(const std::wstring& dir) {
  uint64_t total = 0;
  WIN32_FIND_DATAW fd{};
  HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
  if (h == INVALID_HANDLE_VALUE) return 0;
  do {
    const std::wstring name = fd.cFileName;
    if (name == L"." || name == L"..") continue;
    const std::wstring full = dir + L"\\" + name;
    if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
      total += DirSizeBytes(full);
    } else {
      total += (static_cast<uint64_t>(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow;
    }
  } while (FindNextFileW(h, &fd));
  FindClose(h);
  return total;
}

bool Install(const Options& opts, const std::wstring& dir, std::wstring& err, bool& launched) {
  launched = false;
  const std::wstring exeInDir = dir + L"\\Forepaw-2.exe";
  // Ask a running copy in the target directory to exit so files can be replaced.
  if (FileExists(Narrow(exeInDir))) RunAndWait(exeInDir, L"--quit --no-dialog", 3500);

  HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(IDR_PAYLOAD), MAKEINTRESOURCEW(10));
  if (!res) {
    err = L"安装包损坏：找不到内嵌的程序载荷。";
    return false;
  }
  const DWORD size = SizeofResource(nullptr, res);
  HGLOBAL h = LoadResource(nullptr, res);
  const void* data = h ? LockResource(h) : nullptr;
  if (!data || size == 0) {
    err = L"安装包损坏：无法读取内嵌的程序载荷。";
    return false;
  }
  std::string zip(static_cast<const char*>(data), size);
  std::string zerr;
  if (!ZipExtract(zip, Narrow(dir), zerr, 128u * 1024 * 1024)) {
    err = L"解压失败（可能有旧版本正在运行，或目录没有写入权限）：" + Widen(zerr);
    return false;
  }
  if (!FileExists(Narrow(exeInDir))) {
    err = L"安装失败：解压后没有找到 Forepaw-2.exe。";
    return false;
  }

  const std::wstring uninstallExe = dir + L"\\Uninstall.exe";
  const std::wstring icon = exeInDir + L",0";

  if (!opts.noShortcuts) {
    const std::wstring programs = KnownFolder(FOLDERID_Programs);
    if (!programs.empty()) {
      CreateShortcut(programs + L"\\Forepaw-2\\Forepaw-2.lnk", exeInDir, dir, L"Forepaw-2 · 开源猫猫鼠标（前前）", icon);
    }
    const std::wstring desktop = KnownFolder(FOLDERID_Desktop);
    if (!desktop.empty()) {
      CreateShortcut(desktop + L"\\Forepaw-2.lnk", exeInDir, dir, L"Forepaw-2 · 开源猫猫鼠标（前前）", icon);
    }
  }

  HKEY key = nullptr;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Forepaw-2", 0, nullptr, 0,
                      KEY_WRITE, nullptr, &key, nullptr) == ERROR_SUCCESS) {
    const uint64_t bytes = DirSizeBytes(dir);
    SetRegString(key, L"DisplayName", L"Forepaw-2");
    SetRegString(key, L"DisplayVersion", Widen(kAppVersion));
    SetRegString(key, L"Publisher", L"Forepaw-2 contributors");
    SetRegString(key, L"InstallLocation", dir);
    SetRegString(key, L"DisplayIcon", icon);
    SetRegString(key, L"UninstallString", L"\"" + uninstallExe + L"\"");
    SetRegString(key, L"QuietUninstallString", L"\"" + uninstallExe + L"\" --silent");
    SetRegString(key, L"URLInfoAbout", L"https://github.com/2537885597/Forepaw-2");
    SYSTEMTIME nowSt{};
    GetLocalTime(&nowSt);
    SetRegString(key, L"InstallDate", Widen(Format("%04d%02d%02d", nowSt.wYear, nowSt.wMonth, nowSt.wDay)));
    SetRegDword(key, L"NoModify", 1);
    SetRegDword(key, L"NoRepair", 1);
    SetRegDword(key, L"EstimatedSize", static_cast<DWORD>(std::max<uint64_t>(1, (bytes + 1023) / 1024)));
    RegCloseKey(key);
  }

  if (!opts.silent && !opts.noLaunch) {
    launched = LaunchDetached(exeInDir, L"", dir);
  }
  return true;
}

Options ParseArgs(int argc, wchar_t** argv) {
  Options o;
  for (int i = 1; i < argc; ++i) {
    const std::wstring orig = argv[i];
    std::wstring a = orig;
    for (auto& c : a) c = static_cast<wchar_t>(towlower(c));
    if (a == L"--silent" || a == L"/s" || a == L"/silent" || a == L"-silent") o.silent = true;
    else if (a == L"--no-shortcuts") o.noShortcuts = true;
    else if (a == L"--no-launch") o.noLaunch = true;
    else if (a == L"--help" || a == L"-h" || a == L"/?") o.help = true;
    else if (a == L"--dir" && i + 1 < argc) o.dir = argv[++i];
    else if (a.rfind(L"--dir=", 0) == 0) o.dir = orig.substr(6);
  }
  return o;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
  int argc = 0;
  LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  Options opts = ParseArgs(argc, argv);
  if (argv) LocalFree(argv);

  if (opts.help) {
    std::wstring msg = L"Forepaw-2 安装程序\n\nForepaw-2-Setup.exe [选项]\n  --silent         静默安装（不显示界面，不自动运行）\n  --no-shortcuts   不创建开始菜单/桌面快捷方式\n  --no-launch      安装完成后不自动运行 Forepaw-2\n  --dir=<路径>     指定安装目录（默认 %LOCALAPPDATA%\\Programs\\Forepaw-2）\n\n卸载：运行安装目录下的 Uninstall.exe，或在“设置 → 应用”中卸载 Forepaw-2。";
    MessageBoxW(nullptr, msg.c_str(), L"Forepaw-2 安装程序", MB_OK | MB_ICONINFORMATION);
    return 0;
  }

  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
  std::wstring dir = opts.dir.empty() ? DefaultInstallDir() : opts.dir;
  while (dir.size() > 3 && (dir.back() == L'\\' || dir.back() == L'/')) dir.pop_back();
  if (dir.empty()) {
    if (!opts.silent) MessageBoxW(nullptr, L"无法确定安装目录。", L"Forepaw-2 安装", MB_OK | MB_ICONERROR);
    CoUninitialize();
    return 1;
  }

  if (!opts.silent) {
    const bool existing = FileExists(Narrow(dir + L"\\Forepaw-2.exe"));
    std::wstring content;
    content += existing ? L"检测到已安装的 Forepaw-2，将更新为版本 " : L"将安装 Forepaw-2 版本 ";
    content += Widen(kAppVersion);
    content += L" 到：\n\n" + dir + L"\n\n";
    content += L"· 安装到当前用户目录，不需要管理员权限\n";
    content += L"· 创建开始菜单与桌面快捷方式（可在菜单中关闭）\n";
    content += L"· 可通过“设置 → 应用”或 Uninstall.exe 卸载\n\n";
    content += L"Forepaw-2 会把系统光标换成猫猫光点来标出真实点击位置（黑猫配黑色光点，换成橘猫后光点也变成橘色），小猫会追着光点跑；随时可在托盘菜单关闭，退出时自动恢复系统光标。";
    if (AskYesNo(L"Forepaw-2 安装", existing ? L"更新 Forepaw-2？" : L"安装 Forepaw-2？", content, existing ? L"更新" : L"安装",
                 L"取消") != IDYES) {
      CoUninitialize();
      return 0;
    }
  }

  std::wstring err;
  bool launched = false;
  if (!Install(opts, dir, err, launched)) {
    if (!opts.silent) MessageBoxW(nullptr, err.c_str(), L"Forepaw-2 安装失败", MB_OK | MB_ICONERROR);
    CoUninitialize();
    return 1;
  }

  if (!opts.silent) {
    std::wstring content = L"Forepaw-2 已安装到：\n\n" + dir + L"\n\n";
    content += L"猫猫“前前”会在屏幕右下角的托盘里等你（右键图标打开菜单）。\n";
    content += L"热键：Ctrl+Alt+F 摸头，Ctrl+Alt+P 暂停/恢复。\n\n";
    content += L"是否现在运行 Forepaw-2？";
    if (!launched && AskYesNo(L"Forepaw-2 安装完成", L"安装完成！", content, L"立即运行", L"完成") == IDYES) {
      LaunchDetached(dir + L"\\Forepaw-2.exe", L"", dir);
    }
  }
  CoUninitialize();
  return 0;
}

