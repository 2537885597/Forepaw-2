#pragma once

#ifndef _WINSOCK2API_
#include <winsock2.h>
#endif
#include <windows.h>
#include <shellapi.h>
#include <objidl.h>
#include <gdiplus.h>

#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <string>
#include <vector>

#include "audio/sound.h"
#include "cat/atlas.h"
#include "cat/pointer.h"
#include "core/config.h"
#include "core/json.h"
#include "ext/http_server.h"
#include "ext/plugins.h"
#include "platform/layered.h"

namespace fp {

struct AppOptions {
  bool noPointer = false;
  bool headless = false;
  bool silent = false;
  std::string dataDir;
};

enum class Companion { Idle = 0, Thinking, Working, Done, Error };
const char* CompanionName(Companion c);
bool CompanionFromName(const std::string& s, Companion& out);

// What RenderFrame feeds into the Pet state machine each tick.
struct RenderParams {
  int sizePx = 78;
  bool orange = false;
  int sleepAfterSec = 4;
  bool draw = true;       // false in headless mode / when hidden
  int companion = 0;      // Companion as int
  double companionSince = 0.0;
  std::string overrideAction;
  double overrideSince = 0.0;
  double overrideUntil = 0.0;  // 0 = hold until cleared
  std::string animOut;
  bool spinTriggered = false;
};

// Cat animation state machine, ported from SpaceX-Vision/CatCursor main.cpp
// (MIT License, Copyright (c) 2026 CatCursor contributors): chase pointer ->
// walk/run, idle -> sit -> lie -> sleep, paw on click, roll on wheel/shake,
// push the yarn ball on drag. Forepaw-2 adds coat/size config, API actions and
// AI companion states.
struct Pet {
  Atlas atlas;
  Layer cat, yarn;
  HMONITOR screen = nullptr;
  RECT area{};
  double dpi = 1, x = 0, y = 0, angle = -3.141592653589793 / 4, phase = 0;
  double lastMove = 0, actionTime = -10;
  double ballX = 0, ballY = 0, vx = 0, vy = 0, spin = 0, released = -10, wake = -10;
  double lastTurn = -10;
  int direction = 0, turns = 0;
  bool drag = false;
  POINT last{};
  Clip action{};
  double duration = 0;
  std::string actionName;

  void play(Clip clip, double seconds, double t, const char* name) {
    action = clip;
    duration = seconds;
    actionTime = t;
    actionName = name ? name : "idle";
    lastMove = t;
    wake = -10;
  }
  void drop(double t) {
    if (!drag) return;
    drag = false;
    released = t;
    lastMove = t;
  }
  void clearAction() {
    actionTime = -10;
    duration = 0;
    actionName.clear();
  }
  static int frame(Clip c, double yaw, double progress) {
    if (c.dirs <= 0 || c.count <= 0) return 0;
    int d = (int(std::round(yaw * c.dirs / (2 * 3.141592653589793))) % c.dirs + c.dirs) % c.dirs;
    return c.first + d * c.count + std::clamp(int(progress * c.count), 0, c.count - 1);
  }
  double render(POINT p, double t, double dt, RenderParams& rp);
};

class App {
 public:
  App() = default;
  ~App();

  int Run(HINSTANCE inst, const AppOptions& opts);

 private:
  struct ApiTask {
    std::function<HttpResponse()> fn;
    std::promise<HttpResponse> promise;
  };

  static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
  LRESULT WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

  bool Init(HINSTANCE inst);
  void Shutdown();
  double RenderFrame(double t, double dt);
  void HandleRawInput(HRAWINPUT h);
  void EndDrag(double t);
  void DispatchEvents(const std::vector<std::string>& events);
  void PushEventLog(const std::string& event, const char* key = nullptr, const std::string& value = std::string());
  void ShowTrayMenu();
  void InstallTray();
  void RemoveTray();
  void ShowApiInfo();
  void HandleCommand(int id);
  void SetPaused(bool p);
  void SetCompanion(Companion c, const std::string& text);
  void SetBubble(const std::wstring& text, double seconds);
  void ClearOverride();
  bool TriggerAction(const std::string& action, double duration, std::string& err);
  void ApplyConfig(bool save);
  void ApplyAutostart();
  void ReloadPlugins();
  void UpdatePointerMode();
  bool IsForegroundFullscreen();
  std::wstring EffectiveBubbleText(double now, float* alpha = nullptr) const;
  void RenderBubble(double now, double t, double s, bool hidden);
  void HideBubble();
  int Dpi();
  double NowSec();

  // API (runs on the UI thread)
  HttpResponse HandleHttp(const HttpRequest& req);
  HttpResponse ExecOnUi(const HttpRequest& req);
  bool ExecOp(const std::string& op, const Json& args, Json& result, std::string& err);
  bool ApplyConfigJson(const Json& args, std::string& err);
  Json BuildStatus();
  Json CoatsJson();

  HINSTANCE inst_ = nullptr;
  AppOptions opts_;
  HWND hwnd_ = nullptr;
  UINT taskbarMsg_ = 0;
  NOTIFYICONDATAW nid_{};
  bool trayInstalled_ = false;
  DWORD uiThreadId_ = 0;
  bool running_ = false, shuttingDown_ = false, quit_ = false, paused_ = false;
  bool dirty_ = true;

  std::string dataDir_, configPath_, pluginsDir_, soundsDir_, serverJsonPath_;
  Config cfg_;
  PluginManager plugins_;
  SoundPlayer sound_;
  Pet pet_;
  PointerDot pointer_;
  HttpServer server_;
  LayeredWindow bubbleWin_;
  HANDLE timer_ = nullptr;

  // Timing
  LARGE_INTEGER qpcFreq_{};
  LARGE_INTEGER qpcStart_{};
  double fps_ = 0.0;
  double reportAt_ = 0.0;

  // Input state
  bool held_ = false;
  POINT down_{};
  bool dragActiveLast_ = false;

  // Companion / bubble / action override
  Companion companion_ = Companion::Idle;
  double companionSince_ = 0.0;
  std::string companionText_;
  std::wstring companionWText_;
  std::wstring timedBubble_;
  double timedBubbleStart_ = 0.0;
  double timedBubbleDur_ = 0.0;
  std::wstring bubbleShownText_;
  float bubbleShownAlpha_ = -1.0f;
  int bubbleShownW_ = 0, bubbleShownH_ = 0;
  std::string overrideAction_;
  double overrideSince_ = 0.0;
  double overrideUntil_ = 0.0;
  std::string lastAnim_ = "idle";
  bool sleptLast_ = false;
  bool wakeLast_ = false;

  // Fullscreen avoidance
  double fullscreenPollAt_ = 0.0;
  bool fullscreenNow_ = false;

  double pluginBudget_ = 8.0;
  std::deque<Json> eventLog_;
};

}  // namespace fp