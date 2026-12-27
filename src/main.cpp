// Forepaw-2 entry point (Windows GUI subsystem).
//
// --guard <ppid> <event>   internal: cursor-restore watchdog child process
// --mcp                    run as an MCP stdio bridge to the running instance
// --restore                restore the Windows cursor scheme immediately
// --quit                   ask the running instance to quit (and restore cursors)

#ifndef _WINSOCK2API_
#include <winsock2.h>
#endif
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <shellapi.h>

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "app/app.h"
#include "cat/pointer.h"
#include "core/common.h"
#include "core/http_client.h"
#include "ext/mcp.h"

using namespace fp;

namespace {

void PrintToConsole(const std::wstring& text) {
  HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
  if (h && h != INVALID_HANDLE_VALUE) {
    DWORD mode = 0;
    if (GetConsoleMode(h, &mode)) {
      DWORD written = 0;
      WriteConsoleW(h, text.c_str(), static_cast<DWORD>(text.size()), &written, nullptr);
      return;
    }
  }
  if (text.empty()) return;
  int len = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), int(text.size()), nullptr, 0, nullptr, nullptr);
  if (len <= 0) return;
  std::string utf8(static_cast<size_t>(len), '\0');
  WideCharToMultiByte(CP_UTF8, 0, text.c_str(), int(text.size()), &utf8[0], len, nullptr, nullptr);
  fwrite(utf8.data(), 1, utf8.size(), stdout);
  fflush(stdout);
}

void Alert(const std::wstring& text, bool silent) {
  if (!silent) MessageBoxW(nullptr, text.c_str(), kAppNameW, MB_OK | MB_ICONINFORMATION);
}

std::wstring HelpText() {
  return std::wstring(kAppNameW) + L" " + kAppVersionW +
         L" — 开源猫猫鼠标（Windows）\n\n"
         L"用法: Forepaw-2.exe [选项]\n"
         L"  --version         显示版本\n"
         L"  --help            显示本帮助\n"
         L"  --mcp             作为 MCP stdio 服务器运行（供 Claude Desktop / Cursor 等接入）\n"
         L"  --no-pointer      不替换系统光标（不显示黑色光点）\n"
         L"  --headless        无界面 / 无托盘 / 不替换光标（测试用，仅保留本地 API）\n"
         L"  --silent          不弹提示框（--no-dialog 同义）\n"
         L"  --data-dir <dir>  使用自定义数据目录（默认 %LOCALAPPDATA%\\Forepaw-2）\n"
         L"  --autostart       开机自启动标记（等同正常启动）\n"
         L"  --restore         立即恢复系统光标\n"
         L"  --quit            让正在运行的实例退出（并恢复系统光标）\n";
}

std::string SingleInstanceName(const std::string& dataDir) {
  uint64_t h = 1469598103934665603ULL;
  for (unsigned char c : dataDir) {
    h ^= c;
    h *= 1099511628211ULL;
  }
  return "Local\\Forepaw-2.Instance." + std::to_string(h);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR rawArgs, int) {
  // Internal cursor-restore watchdog: must run before anything else.
  if (rawArgs && wcsncmp(rawArgs, L"--guard ", 8) == 0) return GuardMain(rawArgs);

  const std::vector<std::string> argv = CommandLineArgsUtf8();
  AppOptions opts;
  bool showHelp = false, showVersion = false, doRestore = false, doQuit = false, doMcp = false;
  for (size_t i = 1; i < argv.size(); ++i) {
    const std::string& a = argv[i];
    if (a == "--version" || a == "-v") showVersion = true;
    else if (a == "--help" || a == "-h" || a == "/?") showHelp = true;
    else if (a == "--mcp") doMcp = true;
    else if (a == "--no-pointer") opts.noPointer = true;
    else if (a == "--headless") opts.headless = true;
    else if (a == "--silent" || a == "--no-dialog") opts.silent = true;
    else if (a == "--autostart") { /* normal launch */ }
    else if (a == "--restore") doRestore = true;
    else if (a == "--quit") doQuit = true;
    else if (a == "--data-dir" && i + 1 < argv.size()) opts.dataDir = argv[++i];
    else if (StartsWith(a, "--data-dir=")) opts.dataDir = a.substr(11);
  }

  if (showVersion) {
    PrintToConsole(std::wstring(kAppNameW) + L" " + kAppVersionW + L"\n");
    return 0;
  }
  if (showHelp) {
    PrintToConsole(HelpText());
    return 0;
  }
  if (!opts.dataDir.empty()) SetDataDirOverride(opts.dataDir);

  if (doMcp) return RunMcpStdioBridge();

  if (doRestore) {
    const bool ok = RestoreCursorScheme();
    PrintToConsole(ok ? L"Forepaw-2: system cursors restored.\n" : L"Forepaw-2: failed to restore system cursors.\n");
    return ok ? 0 : 1;
  }

  if (doQuit) {
    const int port = DiscoverServerPort();
    if (port <= 0) {
      PrintToConsole(L"Forepaw-2 is not running.\n");
      return 0;
    }
    HttpResult r = HttpLocalRequest(port, "POST", "/v1/action", "{\"action\":\"quit\"}");
    if (!r.Ok()) {
      PrintToConsole(L"Forepaw-2 did not accept the quit request.\n");
      return 1;
    }
    PrintToConsole(L"Forepaw-2 is quitting.\n");
    return 0;
  }

  // One instance per data directory (so tests / custom data dirs can run side by side).
  const std::string dataDir = DataDir();
  const std::string mutexName = SingleInstanceName(dataDir);
  HANDLE mutex = CreateMutexA(nullptr, FALSE, mutexName.c_str());
  if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
    Alert(L"Forepaw-2 已经在运行啦～\n\n右键任务栏托盘里的猫猫图标打开菜单，\n双击图标查看 API / MCP 接入信息。",
          opts.silent);
    CloseHandle(mutex);
    return 0;
  }

  const HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
  if (FAILED(co)) {
    Alert(L"Forepaw-2 启动失败：COM 初始化失败。", opts.silent);
    if (mutex) CloseHandle(mutex);
    return 1;
  }

  Gdiplus::GdiplusStartupInput gdipInput;
  ULONG_PTR gdipToken = 0;
  if (Gdiplus::GdiplusStartup(&gdipToken, &gdipInput, nullptr) != Gdiplus::Ok) {
    Alert(L"Forepaw-2 启动失败：GDI+ 初始化失败。", opts.silent);
    CoUninitialize();
    if (mutex) CloseHandle(mutex);
    return 1;
  }

  int rc = 1;
  {
    App app;
    rc = app.Run(inst, opts);
  }

  Gdiplus::GdiplusShutdown(gdipToken);
  CoUninitialize();
  if (mutex) CloseHandle(mutex);
  return rc;
}