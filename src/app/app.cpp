#include "app/app.h"

#include <shellapi.h>
#include <shellscalingapi.h>
#include <windowsx.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "cat/bubble.h"
#include "core/common.h"
#include "core/http_client.h"
#include "ext/mcp.h"
#include "resource.h"

namespace fp {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2 * kPi;
constexpr double kFrameInterval = 1.0 / 60.0;
// tools/bake/bake.cjs bakes frames at 1.5x design units (CatCursor upstream uses 2x),
// so the layer scale is s / kAtlasBakeScale to keep the on-screen cat the same size.
constexpr double kAtlasBakeScale = 1.5;

constexpr UINT kMsgTray = WM_APP + 1;
constexpr UINT kMsgApiTask = WM_APP + 2;
constexpr UINT kMsgQuit = WM_APP + 3;

constexpr int kCmdPause = 100;
constexpr int kCmdCoatBlack = 110;
constexpr int kCmdCoatOrange = 111;
constexpr int kCmdSizeS = 120;
constexpr int kCmdSizeM = 121;
constexpr int kCmdSizeL = 122;
constexpr int kCmdSizeXl = 123;
constexpr int kCmdSounds = 130;
constexpr int kCmdReplaceCursor = 131;
constexpr int kCmdFullscreen = 132;
constexpr int kCmdAutostart = 133;
constexpr int kCmdPluginsEnabled = 134;
constexpr int kCmdPluginScripts = 135;
constexpr int kCmdPluginsReload = 136;
constexpr int kCmdOpenPlugins = 137;
constexpr int kCmdOpenData = 138;
constexpr int kCmdApiInfo = 139;
constexpr int kCmdPet = 140;
constexpr int kCmdQuit = 141;

HttpResponse JsonResponse(int status, const Json& j) {
  HttpResponse res;
  res.status = status;
  res.body = j.Dump();
  return res;
}

HttpResponse ErrorResponse(int status, const std::string& message) {
  Json j = Json::MakeObject();
  j.Set("ok", false);
  j.Set("error", message);
  return JsonResponse(status, j);
}

std::string TruncateUtf8(const std::string& s, size_t maxBytes) {
  if (s.size() <= maxBytes) return s;
  size_t n = maxBytes;
  while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;
  return s.substr(0, n);
}

}  // namespace

const char* CompanionName(Companion c) {
  switch (c) {
    case Companion::Thinking: return "thinking";
    case Companion::Working: return "working";
    case Companion::Done: return "done";
    case Companion::Error: return "error";
    default: return "idle";
  }
}

bool CompanionFromName(const std::string& s, Companion& out) {
  if (s == "idle") { out = Companion::Idle; return true; }
  if (s == "thinking") { out = Companion::Thinking; return true; }
  if (s == "working") { out = Companion::Working; return true; }
  if (s == "done") { out = Companion::Done; return true; }
  if (s == "error") { out = Companion::Error; return true; }
  return false;
}

// ============================================================================
// Pet (animation state machine) — ported & extended from CatCursor.
// ============================================================================

double Pet::render(POINT p, double t, double dt, RenderParams& rp) {
  auto monitor = MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST);
  bool changed = monitor != screen;
  if (changed) {
    screen = monitor;
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    GetMonitorInfoW(screen, &info);
    area = info.rcMonitor;
    UINT a = 96, b = 96;
    if (SUCCEEDED(GetDpiForMonitor(screen, MDT_EFFECTIVE_DPI, &a, &b)) && a > 0) dpi = a / 96.0;
  }
  const double s = dpi * rp.sizePx / 100.0;
  if (changed) {
    x = p.x + 36 * s;
    y = p.y - 10 * s;
    last = p;
    lastMove = t;
    released = -10;
    vx = vy = 0;
  }
  double dx = p.x - last.x, dy = p.y - last.y;
  if (dx || dy) {
    if (t - lastMove > std::max(3, rp.sleepAfterSec)) wake = t;
    lastMove = t;
    if (!drag && std::abs(dx) > 6 * dpi) {
      int sign = dx > 0 ? 1 : -1;
      if (sign != direction) {
        turns = t - lastTurn < .19 ? turns + 1 : 1;
        direction = sign;
        lastTurn = t;
        if (turns >= 6 && t - actionTime > 2) {
          play(black_spinFall, 2.2, t, "spin");
          turns = 0;
          rp.spinTriggered = true;
        }
      }
    }
  }
  last = p;
  double quiet = t - lastMove;
  double ax = p.x - x, ay = p.y - y;
  double dist = std::hypot(ax, ay);
  double desired = angle;
  if (dist > 6 * s) desired = std::atan2(ax, ay / .55);
  if (quiet > .35 && !drag) desired = -kPi / 4;
  angle = std::remainder(angle + std::clamp(std::remainder(desired - angle, kTwoPi), -14 * dt, 14 * dt), kTwoPi);
  double gap = (drag ? 48 : 36) * s;
  double tx = p.x - gap * std::sin(angle), ty = p.y - gap * .42 * std::cos(angle);
  tx = std::clamp(tx, area.left + 32 * s, area.right - 32 * s);
  ty = std::clamp(ty, area.top + 80 * s, area.bottom - 12 * s);
  double speed = std::hypot(tx - x, ty - y) / s;
  double follow = 1 - std::exp(-dt * (drag ? 28 : 15));
  x += (tx - x) * follow;
  y += (ty - y) * follow;
  if (speed < .3) {
    x = tx;
    y = ty;
  }

  const double sleepAt = std::max(3, rp.sleepAfterSec);
  const double sitAt = sleepAt * (1.1 / 4.4);
  const double lieAt = sleepAt * (2.3 / 4.4);
  Clip clip = black_idle;
  double progress = std::fmod(t / 4, 1.), hz = 60;
  const char* anim = "idle";
  const bool holdActive = !rp.overrideAction.empty() && (rp.overrideUntil <= 0.0 || t < rp.overrideUntil);

  if (drag) {
    clip = black_stretch;
    progress = std::fmod(t / 2.8, 1.);
    anim = "drag";
  } else if (t - actionTime < duration) {
    clip = action;
    progress = (t - actionTime) / std::max(0.05, duration);
    anim = actionName.empty() ? "idle" : actionName.c_str();
  } else if (holdActive) {
    const std::string& a = rp.overrideAction;
    if (a == "sit") {
      clip = black_sit;
      progress = std::fmod((t - rp.overrideSince) / 4.0, 1.0);
      hz = 12;
      anim = "sit";
    } else if (a == "walk") {
      clip = black_walk;
      phase = std::fmod(phase + dt * 1.39, 1.0);
      progress = phase;
      anim = "walk";
    } else if (a == "run") {
      clip = black_run;
      phase = std::fmod(phase + dt * 2.27, 1.0);
      progress = phase;
      anim = "run";
    } else if (a == "sleep") {
      clip = black_sleep;
      progress = std::fmod((t - rp.overrideSince) / 3.6, 1.0);
      hz = 10;
      anim = "sleep";
    } else if (a == "drag" || a == "stretch") {
      clip = black_stretch;
      progress = std::fmod((t - rp.overrideSince) / 2.8, 1.0);
      anim = a.c_str();
    }
  } else if (rp.companion == static_cast<int>(Companion::Thinking)) {
    clip = black_sit;
    progress = std::fmod((t - rp.companionSince) / 4.0, 1.0);
    hz = 12;
    anim = "sit";
  } else if (rp.companion == static_cast<int>(Companion::Working)) {
    clip = black_walk;
    phase = std::fmod(phase + dt * 1.39, 1.0);
    progress = phase;
    anim = "walk";
  } else if (rp.companion == static_cast<int>(Companion::Error)) {
    clip = black_lieDown;
    progress = std::fmod((t - rp.companionSince) / 2.1, 1.0);
    hz = 20;
    anim = "lieDown";
  } else if (t - wake < .32 && speed < 45) {
    clip = black_wake;
    progress = (t - wake) / .32;
    anim = "wake";
  } else if (quiet >= sleepAt) {
    clip = black_sleep;
    progress = std::fmod((quiet - sleepAt) / 3.6, 1.);
    hz = 10;
    anim = "sleep";
  } else if (quiet >= lieAt) {
    clip = black_lieDown;
    progress = (quiet - lieAt) / std::max(0.05, sleepAt - lieAt);
    hz = 20;
    anim = "lieDown";
  } else if (quiet >= sitAt) {
    clip = black_sit;
    progress = (quiet - sitAt) / std::max(0.05, sleepAt - sitAt);
    hz = 12;
    anim = "sit";
  } else if (speed > 2.5) {
    clip = speed > 20 ? black_run : black_walk;
    phase = std::fmod(phase + dt * (speed > 20 ? 2.27 : 1.39), 1.);
    progress = phase;
    anim = speed > 20 ? "run" : "walk";
  } else if (quiet > .85) {
    hz = 15;
  }

  int id = frame(clip, angle, progress) + (rp.orange ? coatOffset : 0);
  const double layerScale = s / kAtlasBakeScale;
  if (rp.draw) cat.show(atlas, id, layerScale, x, y);

  if (drag || t - released < .9) {
    if (drag) {
      vx = std::clamp(.65 * vx + .35 * dx / dt, -1100 * s, 1100 * s);
      vy = std::clamp(.65 * vy + .35 * dy / dt, -1100 * s, 1100 * s);
      ballX = p.x;
      ballY = p.y + 16 * s;
    } else {
      vx *= std::exp(-5 * dt);
      vy *= std::exp(-5 * dt);
      ballX += vx * dt;
      ballY += vy * dt;
    }
    spin = std::fmod(spin + std::hypot(vx, vy) * dt / (kTwoPi * 17 * s), 1.);
    int alpha = drag ? 255 : int(255 * std::min(1., (.9 - t + released) * 2));
    if (rp.draw) yarn.show(atlas, frame(ball, 0, spin), layerScale, ballX, ballY, alpha);
    hz = 60;
  } else if (rp.draw) {
    yarn.hide();
  }

  rp.animOut = anim;
  return 1 / hz;
}

// ============================================================================
// App
// ============================================================================

App::~App() { Shutdown(); }

double App::NowSec() {
  LARGE_INTEGER now{};
  QueryPerformanceCounter(&now);
  return double(now.QuadPart - qpcStart_.QuadPart) / double(qpcFreq_.QuadPart);
}

int App::Dpi() {
  int d = 96;
  HMODULE user32 = GetModuleHandleW(L"user32.dll");
  if (user32) {
    using Fn = UINT(WINAPI*)();
    auto fn = reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(user32, "GetDpiForSystem")));
    if (fn) d = int(fn());
  }
  return d > 0 ? d : 96;
}

void App::PushEventLog(const std::string& event, const char* key, const std::string& value) {
  Json j = Json::MakeObject();
  j.Set("ts", static_cast<double>(UnixMs()));
  j.Set("event", event);
  if (key && *key && !value.empty()) j.Set(key, value);
  eventLog_.push_front(j);
  while (eventLog_.size() > 80) eventLog_.pop_back();
}

void App::DispatchEvents(const std::vector<std::string>& events) {
  for (const auto& ev : events) {
    PushEventLog(ev);
    if (!cfg_.pluginsEnabled) continue;
    Json payload = Json::MakeObject();
    payload.Set("event", ev);
    payload.Set("ts", static_cast<double>(UnixMs()));
    payload.Set("companion", CompanionName(companion_));
    if (plugins_.HasWebhooks()) plugins_.NotifyWebhooks(ev, payload);
    if (pluginBudget_ < 1.0) continue;
    const std::string state = CompanionName(companion_);
    std::vector<PluginManager::Effect> effects = plugins_.Dispatch(ev, state);
    for (const auto& e : effects) {
      if (pluginBudget_ < 1.0) break;
      pluginBudget_ -= 1.0;
      if (!e.say.empty()) SetBubble(Widen(e.say), e.saySec > 0.0f ? e.saySec : 3.0);
      if (!e.action.empty()) {
        std::string err;
        TriggerAction(e.action, e.actionSec, err);
      }
      if (!e.sound.empty()) {
        const std::string kind = ToLower(e.sound);
        if (kind == "meow") sound_.Play(SoundKind::Meow, cfg_.sounds);
        else if (kind == "purr") sound_.Play(SoundKind::Purr, cfg_.sounds);
        else if (kind == "bell") sound_.Play(SoundKind::Bell, cfg_.sounds);
      }
    }
  }
}

void App::ClearOverride() {
  overrideAction_.clear();
  overrideSince_ = 0.0;
  overrideUntil_ = 0.0;
}

void App::SetBubble(const std::wstring& text, double seconds) {
  if (text.empty()) {
    timedBubble_.clear();
    timedBubbleDur_ = 0.0;
    return;
  }
  timedBubble_ = text;
  timedBubbleStart_ = NowSec();
  timedBubbleDur_ = std::clamp(seconds, 0.3, 60.0);
  dirty_ = true;
}

void App::HideBubble() {
  if (bubbleWin_.valid()) bubbleWin_.Hide();
  bubbleShownText_.clear();
  bubbleShownAlpha_ = -1.0f;
  bubbleShownW_ = bubbleShownH_ = 0;
}

std::wstring App::EffectiveBubbleText(double now, float* alpha) const {
  std::wstring btext;
  float balpha = 0.0f;
  if (!timedBubble_.empty() && now >= timedBubbleStart_ && now < timedBubbleStart_ + timedBubbleDur_) {
    double age = now - timedBubbleStart_;
    double remain = timedBubbleStart_ + timedBubbleDur_ - now;
    btext = timedBubble_;
    balpha = float(std::clamp(age * 8.0, 0.0, 1.0) * std::clamp(remain * 5.0, 0.0, 1.0));
  } else if (companion_ != Companion::Idle) {
    if (!companionWText_.empty()) btext = companionWText_;
    else if (companion_ == Companion::Thinking) btext = L"思考中…";
    else if (companion_ == Companion::Done) btext = L"搞定啦！";
    else if (companion_ == Companion::Error) btext = L"呜…出错了";
    if (!btext.empty()) balpha = float(std::clamp((now - companionSince_) * 6.0, 0.0, 1.0));
  }
  if (alpha) *alpha = balpha;
  return btext;
}

void App::RenderBubble(double now, double t, double s, bool hidden) {
  (void)t;
  if (!timedBubble_.empty() && now >= timedBubbleStart_ + timedBubbleDur_) timedBubble_.clear();
  float balpha = 0.0f;
  std::wstring btext = EffectiveBubbleText(now, &balpha);
  const float qa = std::round(balpha * 32.f) / 32.f;
  if (btext.empty() || balpha <= 0.01f || paused_ || hidden) {
    if (bubbleShownAlpha_ > 0.0f) HideBubble();
    return;
  }
  if (!bubbleWin_.valid()) {  // headless: keep status fields in sync without a window
    bubbleShownText_ = btext;
    bubbleShownAlpha_ = qa;
    bubbleShownW_ = bubbleShownH_ = 0;
    return;
  }
  const double ds = Dpi() / 96.0;
  const int w = std::max(1, int(std::lround(300 * ds)));
  const int h = std::max(1, int(std::lround(140 * ds)));
  bool resized = bubbleWin_.Resize(w, h);
  if (resized || btext != bubbleShownText_ || qa != bubbleShownAlpha_ || w != bubbleShownW_ || h != bubbleShownH_) {
    bubbleWin_.Render([&](Gdiplus::Graphics& g, int cw, int ch) {
      g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
      g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
      g.ScaleTransform(float(cw) / 300.f, float(ch) / 140.f);
      DrawSpeechBubble(g, btext, qa);
    });
    bubbleShownText_ = btext;
    bubbleShownAlpha_ = qa;
    bubbleShownW_ = w;
    bubbleShownH_ = h;
  }
  const int bx = int(std::lround(pet_.x - w / 2.0));
  const int by = int(std::lround(pet_.y - 52.0 * s - h));
  bubbleWin_.Present(bx, by, 255);
}

void App::SetCompanion(Companion c, const std::string& text) {
  double now = NowSec();
  companion_ = c;
  companionSince_ = now;
  companionText_ = TruncateUtf8(Trim(text), 160);
  companionWText_ = Widen(companionText_);
  ClearOverride();
  if (c == Companion::Done) {
    pet_.play(black_purr360, 2.2, now, "pet");
  } else if (c != Companion::Idle) {
    pet_.clearAction();
  } else {
    companionText_.clear();
    companionWText_.clear();
  }
  dirty_ = true;
}

bool App::TriggerAction(const std::string& action, double duration, std::string& err) {
  const std::string a = ToLower(Trim(action));
  const double now = NowSec();
  if (duration < 0) duration = 0;
  if (duration > 600) duration = 600;

  if (a == "sit" || a == "walk" || a == "run" || a == "drag" || a == "sleep" || a == "stretch") {
    ClearOverride();
    overrideAction_ = a;
    overrideSince_ = now;
    overrideUntil_ = duration > 0 ? now + duration : 0.0;
    pet_.clearAction();
    pet_.lastMove = now;
    lastAnim_ = a;
    dirty_ = true;
    return true;
  }

  auto playTransient = [&](const char* name, Clip clip, double def) {
    ClearOverride();
    double sec = duration > 0 ? duration : def;
    pet_.play(clip, sec, now, name);
    lastAnim_ = name;
    dirty_ = true;
  };

  if (a == "swat") {
    playTransient("swat", black_pawLeft, .42);
    return true;
  }
  if (a == "roll") {
    playTransient("roll", black_roll, .64);
    return true;
  }
  if (a == "purr") {
    playTransient("purr", black_purr360, 2.4);
    return true;
  }
  if (a == "spin") {
    playTransient("spin", black_spinFall, 2.2);
    return true;
  }
  if (a == "pet") {
    playTransient("pet", black_purr360, 2.2);
    SetBubble(L"呼噜呼噜～", 2.0);
    sound_.Play(SoundKind::Purr, cfg_.sounds);
    return true;
  }
  if (a == "meow") {
    playTransient("meow", black_pawBoth, .52);
    SetBubble(L"喵～", 1.2);
    sound_.Play(SoundKind::Meow, cfg_.sounds);
    return true;
  }
  err = "unknown action: " + action +
        " (try sit, walk, run, swat, drag, roll, sleep, pet, meow, stretch, purr, spin)";
  return false;
}

void App::UpdatePointerMode() {
  if (!pointer_.initialized()) return;
  const int dotColor = NormalizeCoat(cfg_.coat) == "orange" ? kCursorDotOrange : kCursorDotBlack;
  int desired = 1;
  if (opts_.noPointer || opts_.headless || !cfg_.replaceCursor || paused_ ||
      (cfg_.fullscreenRestore && fullscreenNow_)) {
    desired = 0;
  } else if (pet_.drag) {
    desired = 2;
  }
  // Recolour immediately when the coat changes (black cat -> black dot, orange tabby -> orange dot).
  if (pointer_.mode() != desired || (desired == 1 && pointer_.color() != dotColor)) {
    pointer_.Set(desired, dotColor);
  }
}

void App::SetPaused(bool p) {
  if (paused_ == p) return;
  paused_ = p;
  if (p) {
    held_ = false;
    pet_.drag = false;
    pet_.cat.hide();
    pet_.yarn.hide();
    HideBubble();
  } else {
    pet_.screen = nullptr;
    dirty_ = true;
  }
  UpdatePointerMode();
  if (trayInstalled_) {
    swprintf_s(nid_.szTip, L"Forepaw-2 · %s", paused_ ? L"已暂停" : L"猫猫鼠标");
    Shell_NotifyIconW(NIM_MODIFY, &nid_);
  }
  PushEventLog(p ? "pause" : "resume");
}

void App::EndDrag(double t) {
  held_ = false;
  bool was = pet_.drag;
  pet_.drop(t);
  if (was) DispatchEvents({"drag.end"});
}

bool App::IsForegroundFullscreen() {
  HWND fg = GetForegroundWindow();
  if (!fg || fg == hwnd_ || fg == GetDesktopWindow() || fg == GetShellWindow()) return false;
  DWORD pid = 0;
  GetWindowThreadProcessId(fg, &pid);
  if (pid == GetCurrentProcessId()) return false;
  RECT wr{};
  if (!GetWindowRect(fg, &wr)) return false;
  MONITORINFO mi{};
  mi.cbSize = sizeof(mi);
  if (!GetMonitorInfoW(MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST), &mi)) return false;
  return wr.left <= mi.rcMonitor.left && wr.top <= mi.rcMonitor.top && wr.right >= mi.rcMonitor.right &&
         wr.bottom >= mi.rcMonitor.bottom;
}

void App::ApplyAutostart() {
  HKEY key = nullptr;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, nullptr, 0,
                      KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) {
    return;
  }
  if (cfg_.autostart) {
    const std::wstring cmd = L"\"" + Widen(ExePath()) + L"\" --autostart";
    RegSetValueExW(key, L"Forepaw-2", 0, REG_SZ, reinterpret_cast<const BYTE*>(cmd.c_str()),
                   DWORD((cmd.size() + 1) * sizeof(wchar_t)));
  } else {
    RegDeleteValueW(key, L"Forepaw-2");
  }
  RegCloseKey(key);
}

void App::ApplyConfig(bool save) {
  cfg_.coat = NormalizeCoat(cfg_.coat);
  cfg_.size = NormalizeSize(cfg_.size);
  if (cfg_.sleepAfterSec < 3) cfg_.sleepAfterSec = 3;
  if (cfg_.sleepAfterSec > 600) cfg_.sleepAfterSec = 600;
  if (save) {
    SaveConfig(configPath_, cfg_);
    ApplyAutostart();
  }
  dirty_ = true;
}

void App::ReloadPlugins() {
  plugins_.Load(pluginsDir_, cfg_.allowPluginScripts);
  dirty_ = true;
}

bool App::ApplyConfigJson(const Json& args, std::string& err) {
  if (!args.IsObject()) {
    err = "config patch must be a JSON object";
    return false;
  }
  Config next = cfg_;
  bool needPluginsReload = false;
  for (const auto& k : args.Keys()) {
    const Json& v = args.At(k);
    if (k == "coat") {
      std::string c = ToLower(Trim(v.AsString()));
      if (c != "black" && c != "orange") {
        err = "coat must be black or orange";
        return false;
      }
      next.coat = c;
    } else if (k == "size") {
      std::string s = ToLower(Trim(v.AsString()));
      if (s != "s" && s != "m" && s != "l" && s != "xl") {
        err = "size must be s, m, l or xl";
        return false;
      }
      next.size = s;
    } else if (k == "sounds") {
      if (!v.IsBool()) { err = "sounds must be boolean"; return false; }
      next.sounds = v.AsBool();
    } else if (k == "replaceCursor") {
      if (!v.IsBool()) { err = "replaceCursor must be boolean"; return false; }
      next.replaceCursor = v.AsBool();
    } else if (k == "fullscreenRestore") {
      if (!v.IsBool()) { err = "fullscreenRestore must be boolean"; return false; }
      next.fullscreenRestore = v.AsBool();
    } else if (k == "autostart") {
      if (!v.IsBool()) { err = "autostart must be boolean"; return false; }
      next.autostart = v.AsBool();
    } else if (k == "pluginsEnabled") {
      if (!v.IsBool()) { err = "pluginsEnabled must be boolean"; return false; }
      next.pluginsEnabled = v.AsBool();
      needPluginsReload = true;
    } else if (k == "allowPluginScripts") {
      if (!v.IsBool()) { err = "allowPluginScripts must be boolean"; return false; }
      next.allowPluginScripts = v.AsBool();
      needPluginsReload = true;
    } else if (k == "sleepAfterSec") {
      if (!v.IsNumber()) { err = "sleepAfterSec must be a number"; return false; }
      int sec = v.AsInt();
      if (sec < 3 || sec > 600) { err = "sleepAfterSec must be between 3 and 600"; return false; }
      next.sleepAfterSec = sec;
    } else {
      err = "unknown config key: " + k;
      return false;
    }
  }
  cfg_ = next;
  ApplyConfig(true);
  if (needPluginsReload) ReloadPlugins();
  return true;
}

Json App::CoatsJson() {
  Json root = Json::MakeObject();
  root.Set("ok", true);
  Json arr = Json::MakeArray();
  const std::string active = NormalizeCoat(cfg_.coat);
  struct CoatDef { const char* id; const char* name; const char* desc; };
  static const CoatDef kCoats[] = {
      {"black", "黑猫 · 黑英短（前前）", "默认毛色，黑英短风格的小黑猫"},
      {"orange", "橘猫", "CatCursor 原版橘色虎斑猫"},
  };
  for (const auto& c : kCoats) {
    Json j = Json::MakeObject();
    j.Set("id", c.id);
    j.Set("name", c.name);
    j.Set("description", c.desc);
    j.Set("active", active == c.id);
    arr.Push(j);
  }
  root.Set("coats", arr);
  root.Set("active", active);
  return root;
}

Json App::BuildStatus() {
  Json j = Json::MakeObject();
  j.Set("ok", true);
  j.Set("name", kAppName);
  j.Set("version", kAppVersion);
  j.Set("tagline", "开源猫猫鼠标 · 追着光点跑");
  j.Set("paused", paused_);
  j.Set("x", pet_.x);
  j.Set("y", pet_.y);
  j.Set("anim", lastAnim_);
  j.Set("companion", CompanionName(companion_));
  {
    const std::wstring btext = EffectiveBubbleText(NowSec());
    j.Set("bubble", btext.empty() ? std::string() : Narrow(btext));
  }
  const std::string coat = NormalizeCoat(cfg_.coat);
  j.Set("coat", coat);
  j.Set("coatName", coat == "orange" ? "橘猫" : "黑猫 · 黑英短（前前）");
  j.Set("size", NormalizeSize(cfg_.size));
  j.Set("sizePx", SizePxFor(cfg_.size));
  j.Set("dpi", pet_.dpi);
  j.Set("drag", pet_.drag);
  j.Set("sleepAfterSec", cfg_.sleepAfterSec);
  j.Set("cursorEnabled", !opts_.noPointer && !opts_.headless && cfg_.replaceCursor);
  j.Set("cursorReplaced", pointer_.replaced());
  j.Set("cursorMode", pointer_.mode());
  j.Set("cursorColor", coat == "orange" ? "orange" : "black");  // dot colour follows the coat
  j.Set("fullscreen", fullscreenNow_);
  j.Set("fps", fps_);
  j.Set("dataDir", dataDir_);
  j.Set("port", server_.port());
  j.Set("pluginsEnabled", cfg_.pluginsEnabled);
  j.Set("pluginsCount", static_cast<int>(plugins_.Count()));
  j.Set("config", cfg_.ToJson());
  j.Set("api", Format("http://127.0.0.1:%d", server_.port()));
  j.Set("mcp", Format("\"%s\" --mcp", ExePath().c_str()));
  return j;
}

bool App::ExecOp(const std::string& op, const Json& args, Json& result, std::string& err) {
  if (op == "status") {
    result = BuildStatus();
    return true;
  }
  if (op == "coats") {
    result = CoatsJson();
    return true;
  }
  if (op == "coat") {
    std::string raw = args.Has("id") ? args.At("id").AsString() : args.At("coat").AsString();
    std::string id = ToLower(Trim(raw));
    if (raw.empty()) {
      err = "missing argument: id";
      return false;
    }
    if (id != "black" && id != "orange") {
      err = "unknown coat: " + raw + " (try black or orange)";
      return false;
    }
    cfg_.coat = id;
    ApplyConfig(true);
    PushEventLog("coat.changed", "coat", cfg_.coat);
    result = BuildStatus();
    return true;
  }
  if (op == "config.get") {
    result = Json::MakeObject();
    result.Set("ok", true);
    result.Set("config", cfg_.ToJson());
    result.Set("dataDir", dataDir_);
    return true;
  }
  if (op == "config.set") {
    if (!ApplyConfigJson(args, err)) return false;
    result = Json::MakeObject();
    result.Set("ok", true);
    result.Set("config", cfg_.ToJson());
    return true;
  }
  if (op == "say") {
    std::string text = Trim(args.At("text").AsString());
    if (text.empty()) {
      err = "text is required";
      return false;
    }
    text = TruncateUtf8(text, 160);
    double dur = args.Has("duration") ? args.At("duration").AsDouble(3.0) : 3.0;
    dur = std::clamp(dur, 0.8, 14.0);
    SetBubble(Widen(text), dur);
    PushEventLog("say", "text", text);
    if (cfg_.pluginsEnabled) {
      // Reuse DispatchEvents for plugins, but keep the logged "say" entry with its text.
      Json payload = Json::MakeObject();
      payload.Set("event", "say");
      payload.Set("ts", static_cast<double>(UnixMs()));
      payload.Set("text", text);
      if (plugins_.HasWebhooks()) plugins_.NotifyWebhooks("say", payload);
      if (pluginBudget_ >= 1.0) {
        std::vector<PluginManager::Effect> effects = plugins_.Dispatch("say", CompanionName(companion_));
        for (const auto& e : effects) {
          if (pluginBudget_ < 1.0) break;
          pluginBudget_ -= 1.0;
          if (!e.action.empty()) {
            std::string actErr;
            TriggerAction(e.action, e.actionSec, actErr);
          }
          if (!e.sound.empty()) {
            const std::string kind = ToLower(e.sound);
            if (kind == "meow") sound_.Play(SoundKind::Meow, cfg_.sounds);
            else if (kind == "purr") sound_.Play(SoundKind::Purr, cfg_.sounds);
            else if (kind == "bell") sound_.Play(SoundKind::Bell, cfg_.sounds);
          }
        }
      }
    }
    result = BuildStatus();
    return true;
  }
  if (op == "companion") {
    std::string s = ToLower(Trim(args.At("state").AsString()));
    Companion c{};
    if (!CompanionFromName(s, c)) {
      err = "unknown companion state: " + s + " (try idle, thinking, working, done, error)";
      return false;
    }
    SetCompanion(c, args.At("text").AsString());
    switch (c) {
      case Companion::Thinking: lastAnim_ = "sit"; break;
      case Companion::Working: lastAnim_ = "walk"; break;
      case Companion::Done: lastAnim_ = "pet"; break;
      case Companion::Error: lastAnim_ = "lieDown"; break;
      default: lastAnim_ = "idle"; break;
    }
    DispatchEvents({"companion." + s});
    result = BuildStatus();
    return true;
  }
  if (op == "action") {
    const std::string raw = ToLower(Trim(args.At("action").AsString()));
    if (raw.empty()) {
      err = "action is required";
      return false;
    }
    double dur = args.Has("duration") ? args.At("duration").AsDouble(0.0) : 0.0;
    if (raw == "pause") { SetPaused(true); result = BuildStatus(); return true; }
    if (raw == "resume") { SetPaused(false); result = BuildStatus(); return true; }
    if (raw == "reload") { ReloadPlugins(); result = BuildStatus(); return true; }
    if (raw == "quit") {
      result = Json::MakeObject();
      result.Set("ok", true);
      result.Set("quitting", true);
      PostMessageW(hwnd_, kMsgQuit, 0, 0);
      return true;
    }
    if (!TriggerAction(raw, dur, err)) return false;
    if (raw == "pet") DispatchEvents({"pet"});
    else if (raw == "meow") DispatchEvents({"meow"});
    else if (raw == "swat" || raw == "roll") DispatchEvents({raw});
    else DispatchEvents({"action"});
    result = BuildStatus();
    return true;
  }
  if (op == "pause") { SetPaused(true); result = BuildStatus(); return true; }
  if (op == "resume") { SetPaused(false); result = BuildStatus(); return true; }
  if (op == "events") {
    result = Json::MakeObject();
    result.Set("ok", true);
    Json arr = Json::MakeArray();
    for (const auto& j : eventLog_) arr.Push(j);
    result.Set("events", arr);
    return true;
  }
  if (op == "plugins") {
    result = plugins_.ToJson();
    return true;
  }
  if (op == "reload.plugins") {
    ReloadPlugins();
    PushEventLog("plugins.reloaded");
    result = plugins_.ToJson();
    return true;
  }
  if (op == "reload") {
    ReloadPlugins();
    PushEventLog("plugins.reloaded");
    result = BuildStatus();
    return true;
  }
  if (op == "pet") {
    if (!TriggerAction("pet", 0, err)) return false;
    DispatchEvents({"pet"});
    result = BuildStatus();
    return true;
  }
  err = "unknown operation: " + op;
  return false;
}

HttpResponse App::ExecOnUi(const HttpRequest& req) {
  const std::string& p = req.path;
  const std::string& m = req.method;

  // MCP /v1 JSON-RPC is parsed here so that malformed bodies yield a JSON-RPC -32700 error.
  if (p == "/mcp") {
    if (m != "POST") return ErrorResponse(405, "use POST");
    Json rpc;
    if (!Json::Parse(req.body, rpc, nullptr)) {
      return JsonResponse(400, McpError(Json(), -32700, "Parse error"));
    }
    OpExecutor exec = [this](const std::string& op, const Json& args, Json& result, std::string& err) {
      return ExecOp(op, args, result, err);
    };
    if (rpc.IsArray()) {  // JSON-RPC batch: drop notifications, keep the rest in order
      Json out = Json::MakeArray();
      for (size_t i = 0; i < rpc.Size(); ++i) {
        Json resp = McpHandle(rpc.At(i), exec);
        if (!resp.IsNull()) out.Push(resp);
      }
      if (out.Size() == 0) return JsonResponse(202, Json::MakeObject());
      return JsonResponse(200, out);
    }
    Json resp = McpHandle(rpc, exec);
    if (resp.IsNull()) {
      HttpResponse res;
      res.status = 202;
      res.body = "{}";
      return res;
    }
    return JsonResponse(200, resp);
  }

  Json body = Json::MakeObject();
  if (m == "POST" && !Trim(req.body).empty()) {
    std::string perr;
    if (!Json::Parse(req.body, body, &perr) || !body.IsObject()) {
      return ErrorResponse(400, "request body must be a JSON object");
    }
  }

  struct Route { const char* method; const char* path; const char* op; };
  static const Route kRoutes[] = {
      {"GET", "/v1/status", "status"},
      {"GET", "/v1/coats", "coats"},
      {"POST", "/v1/coats/select", "coat"},
      {"GET", "/v1/config", "config.get"},
      {"POST", "/v1/config", "config.set"},
      {"GET", "/v1/plugins", "plugins"},
      {"POST", "/v1/plugins/reload", "reload.plugins"},
      {"POST", "/v1/reload", "reload"},
      {"GET", "/v1/events", "events"},
      {"POST", "/v1/action", "action"},
      {"POST", "/v1/say", "say"},
      {"POST", "/v1/companion", "companion"},
      {"POST", "/v1/pause", "pause"},
      {"POST", "/v1/resume", "resume"},
      {"POST", "/v1/pet", "pet"},
  };
  bool pathMatched = false;
  for (const auto& r : kRoutes) {
    if (p != r.path) continue;
    pathMatched = true;
    if (m != r.method) continue;
    Json result;
    std::string err;
    if (!ExecOp(r.op, body, result, err)) return ErrorResponse(400, err);
    return JsonResponse(200, result);
  }
  if (pathMatched) return ErrorResponse(405, "method not allowed for " + p);
  return ErrorResponse(404, "not found: " + p);
}

HttpResponse App::HandleHttp(const HttpRequest& req) {
  if (!running_ || shuttingDown_) {
    return ErrorResponse(503, "Forepaw-2 is shutting down");
  }
  if (GetCurrentThreadId() == uiThreadId_) return ExecOnUi(req);
  auto task = std::make_unique<ApiTask>();
  task->fn = [this, req]() { return ExecOnUi(req); };
  auto future = task->promise.get_future();
  if (!PostMessageW(hwnd_, kMsgApiTask, 0, reinterpret_cast<LPARAM>(task.get()))) {
    return ErrorResponse(500, "failed to dispatch request to UI thread");
  }
  task.release();
  if (future.wait_for(std::chrono::milliseconds(2800)) != std::future_status::ready) {
    return ErrorResponse(503, "Forepaw-2 is busy");
  }
  return future.get();
}

void App::HandleRawInput(HRAWINPUT h) {
  if (paused_ || !h) return;
  RAWINPUT ri{};
  UINT len = sizeof(ri);
  if (GetRawInputData(h, RID_INPUT, &ri, &len, sizeof(RAWINPUTHEADER)) == UINT(-1)) return;
  if (ri.header.dwType != RIM_TYPEMOUSE) return;
  auto& m = ri.data.mouse;
  auto f = m.usButtonFlags;
  if (!f && !m.lLastX && !m.lLastY) return;
  dirty_ = true;
  if (!overrideAction_.empty()) ClearOverride();
  if (!f) return;
  const double t = NowSec();
  pet_.lastMove = t;
  if (f & RI_MOUSE_LEFT_BUTTON_DOWN) {
    GetCursorPos(&down_);
    held_ = true;
    pet_.play(black_pawLeft, .42, t, "swat");
    lastAnim_ = "swat";
    sound_.Play(SoundKind::Bell, cfg_.sounds);
    DispatchEvents({"click", "swat"});
  }
  if (f & RI_MOUSE_LEFT_BUTTON_UP) {
    held_ = false;
    if (pet_.drag) {
      pet_.drop(t);
      DispatchEvents({"drag.end"});
    }
  }
  if (f & RI_MOUSE_RIGHT_BUTTON_DOWN) {
    pet_.play(black_pawRight, .42, t, "swat");
    lastAnim_ = "swat";
    sound_.Play(SoundKind::BellRight, cfg_.sounds);  // slightly deeper right-paw "puji"
    DispatchEvents({"click", "swat"});
  }
  if (f & RI_MOUSE_MIDDLE_BUTTON_DOWN) {
    pet_.play(black_pawBoth, .52, t, "meow");
    lastAnim_ = "meow";
    sound_.Play(SoundKind::Meow, cfg_.sounds);
    DispatchEvents({"click", "swat"});
  }
  if (f & (RI_MOUSE_WHEEL | RI_MOUSE_HWHEEL)) {
    if (pet_.actionName != "roll" || t - pet_.actionTime >= .64) {
      pet_.play(black_roll, .64, t, "roll");
      lastAnim_ = "roll";
      sound_.Play(SoundKind::Meow, cfg_.sounds);
      DispatchEvents({"roll"});
    }
  }
}

double App::RenderFrame(double t, double dt) {
  pluginBudget_ = std::min(8.0, pluginBudget_ + dt);
  if (!opts_.headless && t >= fullscreenPollAt_) {
    fullscreenPollAt_ = t + 0.25;
    bool fs = cfg_.fullscreenRestore && IsForegroundFullscreen();
    if (fs != fullscreenNow_) {
      fullscreenNow_ = fs;
      if (!fs) dirty_ = true;
    }
  }
  const bool hideOverlay = cfg_.fullscreenRestore && fullscreenNow_;
  RenderParams rp;
  rp.sizePx = SizePxFor(cfg_.size);
  rp.orange = NormalizeCoat(cfg_.coat) == "orange";
  rp.sleepAfterSec = cfg_.sleepAfterSec;
  rp.draw = !opts_.headless && !hideOverlay;
  rp.companion = static_cast<int>(companion_);
  rp.companionSince = companionSince_;
  rp.overrideAction = overrideAction_;
  rp.overrideSince = overrideSince_;
  rp.overrideUntil = overrideUntil_;

  POINT p{};
  GetCursorPos(&p);
  const double period = pet_.render(p, t, dt, rp);
  lastAnim_ = rp.animOut.empty() ? "idle" : rp.animOut;

  if (rp.spinTriggered) DispatchEvents({"roll"});
  const bool sleeping = (lastAnim_ == "sleep");
  if (sleeping && !sleptLast_) DispatchEvents({"sleep"});
  sleptLast_ = sleeping;
  const bool waking = (lastAnim_ == "wake");
  if (waking && !wakeLast_) DispatchEvents({"wake"});
  wakeLast_ = waking;

  const double s = pet_.dpi * rp.sizePx / 100.0;
  RenderBubble(t, t, s, hideOverlay);
  if (hideOverlay) {
    pet_.cat.hide();
    pet_.yarn.hide();
  }
  UpdatePointerMode();
  return period;
}

// ---------- tray / menu ----------

void App::InstallTray() {
  nid_ = {};
  nid_.cbSize = sizeof(nid_);
  nid_.hWnd = hwnd_;
  nid_.uID = 1;
  nid_.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
  nid_.uCallbackMessage = kMsgTray;
  nid_.hIcon = LoadIconW(inst_, MAKEINTRESOURCEW(IDI_APP));
  if (!nid_.hIcon) nid_.hIcon = LoadIconW(nullptr, MAKEINTRESOURCEW(32512));  // IDI_APPLICATION
  wcscpy_s(nid_.szTip, L"Forepaw-2 · 猫猫鼠标");
  trayInstalled_ = Shell_NotifyIconW(NIM_ADD, &nid_) != FALSE;
}

void App::RemoveTray() {
  if (trayInstalled_) {
    Shell_NotifyIconW(NIM_DELETE, &nid_);
    trayInstalled_ = false;
  }
}

void App::ShowTrayMenu() {
  HMENU m = CreatePopupMenu();
  if (!m) return;
  auto add = [&](UINT id, const wchar_t* name, bool on = false, bool enabled = true) {
    UINT flags = MF_STRING | (on ? MF_CHECKED : 0) | (enabled ? 0 : MF_GRAYED);
    AppendMenuW(m, flags, id, name);
  };
  add(kCmdPause, paused_ ? L"继续 Forepaw-2" : L"暂停（恢复系统光标）", paused_);
  add(kCmdPet, L"摸一摸  Ctrl+Alt+F");
  AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  const std::string coat = NormalizeCoat(cfg_.coat);
  add(kCmdCoatBlack, L"毛色：黑猫（黑英短 · 前前）", coat == "black");
  add(kCmdCoatOrange, L"毛色：橘猫", coat == "orange");
  const std::string size = NormalizeSize(cfg_.size);
  add(kCmdSizeS, L"大小：小（55）", size == "s");
  add(kCmdSizeM, L"大小：中（78）", size == "m");
  add(kCmdSizeL, L"大小：大（116）", size == "l");
  add(kCmdSizeXl, L"大小：超大（150）", size == "xl");
  AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  add(kCmdSounds, L"音效（喵叫 / 呼噜 / 噗叽）", cfg_.sounds);
  add(kCmdReplaceCursor, L"系统光标改为猫猫光点（随毛色黑/橘）", cfg_.replaceCursor);
  add(kCmdFullscreen, L"全屏应用时自动回避", cfg_.fullscreenRestore);
  add(kCmdAutostart, L"开机自启动", cfg_.autostart);
  AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  add(kCmdPluginsEnabled, L"启用插件", cfg_.pluginsEnabled);
  add(kCmdPluginScripts, L"允许插件脚本（预留）", cfg_.allowPluginScripts);
  add(kCmdPluginsReload, L"重新加载插件");
  add(kCmdOpenPlugins, L"打开插件目录");
  AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  add(kCmdOpenData, L"打开数据目录");
  add(kCmdApiInfo, L"查看 API / MCP 接入信息");
  add(kCmdQuit, L"退出（恢复系统光标）");

  POINT p{};
  GetCursorPos(&p);
  SetForegroundWindow(hwnd_);
  int id = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, p.x, p.y, 0, hwnd_, nullptr);
  DestroyMenu(m);
  PostMessageW(hwnd_, WM_NULL, 0, 0);
  if (id) HandleCommand(id);
}

void App::HandleCommand(int id) {
  switch (id) {
    case kCmdPause: SetPaused(!paused_); break;
    case kCmdPet: {
      std::string err;
      if (TriggerAction("pet", 0, err)) DispatchEvents({"pet"});
      break;
    }
    case kCmdCoatBlack: cfg_.coat = "black"; ApplyConfig(true); PushEventLog("coat.changed", "coat", cfg_.coat); break;
    case kCmdCoatOrange: cfg_.coat = "orange"; ApplyConfig(true); PushEventLog("coat.changed", "coat", cfg_.coat); break;
    case kCmdSizeS: cfg_.size = "s"; ApplyConfig(true); break;
    case kCmdSizeM: cfg_.size = "m"; ApplyConfig(true); break;
    case kCmdSizeL: cfg_.size = "l"; ApplyConfig(true); break;
    case kCmdSizeXl: cfg_.size = "xl"; ApplyConfig(true); break;
    case kCmdSounds: cfg_.sounds = !cfg_.sounds; ApplyConfig(true); break;
    case kCmdReplaceCursor: cfg_.replaceCursor = !cfg_.replaceCursor; ApplyConfig(true); break;
    case kCmdFullscreen: cfg_.fullscreenRestore = !cfg_.fullscreenRestore; ApplyConfig(true); break;
    case kCmdAutostart: cfg_.autostart = !cfg_.autostart; ApplyConfig(true); break;
    case kCmdPluginsEnabled:
      cfg_.pluginsEnabled = !cfg_.pluginsEnabled;
      ApplyConfig(true);
      ReloadPlugins();
      break;
    case kCmdPluginScripts:
      cfg_.allowPluginScripts = !cfg_.allowPluginScripts;
      ApplyConfig(true);
      ReloadPlugins();
      break;
    case kCmdPluginsReload:
      ReloadPlugins();
      PushEventLog("plugins.reloaded");
      break;
    case kCmdOpenPlugins:
      EnsureDir(pluginsDir_);
      OpenFolder(pluginsDir_);
      break;
    case kCmdOpenData: OpenFolder(dataDir_); break;
    case kCmdApiInfo: ShowApiInfo(); break;
    case kCmdQuit: quit_ = true; break;
    default: break;
  }
}

void App::ShowApiInfo() {
  const int port = server_.port();
  std::wstring msg = L"Forepaw-2 本地 HTTP API\n";
  msg += L"  http://127.0.0.1:" + std::to_wstring(port) + L"\n";
  msg += L"  请求头: X-Forepaw2-Client: 1\n";
  msg += L"  GET  /v1/status   POST /v1/action   POST /v1/say\n";
  msg += L"  GET  /v1/coats    POST /v1/coats/select\n";
  msg += L"  GET  /v1/config   POST /v1/config   POST /v1/companion\n";
  msg += L"  POST /v1/pause    POST /v1/resume   GET  /v1/events\n";
  msg += L"  POST /mcp (JSON-RPC 2.0, MCP Streamable HTTP)\n\n";
  msg += L"MCP stdio（Claude Desktop / Cursor 等）:\n  \"" + Widen(ExePath()) + L"\" --mcp\n\n";
  msg += L"Skill: 运行 install-skill.ps1，或把 skills\\forepaw-2 复制到助手的 skills 目录。\n";
  msg += L"完整文档见项目目录下 docs\\API_MCP.md。";
  MessageBoxW(hwnd_, msg.c_str(), L"Forepaw-2 · API / MCP", MB_OK | MB_ICONINFORMATION);
}

// ---------- window proc ----------

LRESULT CALLBACK App::StaticWndProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  auto self = reinterpret_cast<App*>(GetWindowLongPtrW(w, GWLP_USERDATA));
  if (self && w == self->hwnd_) {
    try {
      return self->WndProc(w, msg, wp, lp);
    } catch (...) {
      self->quit_ = true;
      return 0;
    }
  }
  return DefWindowProcW(w, msg, wp, lp);
}

LRESULT App::WndProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_INPUT) {
    HandleRawInput(reinterpret_cast<HRAWINPUT>(lp));
    return 0;
  }
  if (msg == kMsgApiTask) {
    std::unique_ptr<ApiTask> task(reinterpret_cast<ApiTask*>(lp));
    if (task) {
      HttpResponse res;
      try {
        res = task->fn();
      } catch (...) {
        res.status = 500;
        res.body = "{\"ok\":false,\"error\":\"internal error\"}";
      }
      task->promise.set_value(res);
    }
    return 0;
  }
  if (msg == kMsgTray) {
    if (lp == WM_RBUTTONUP || lp == WM_CONTEXTMENU) {
      ShowTrayMenu();
    } else if (lp == WM_LBUTTONUP) {
      std::string err;
      if (TriggerAction("pet", 0, err)) DispatchEvents({"pet"});
    } else if (lp == WM_LBUTTONDBLCLK) {
      ShowApiInfo();
    }
    return 0;
  }
  if (msg == WM_HOTKEY) {
    if (wp == 1) {
      std::string err;
      if (TriggerAction("pet", 0, err)) DispatchEvents({"pet"});
    } else if (wp == 2) {
      SetPaused(!paused_);
    }
    return 0;
  }
  if (msg == kMsgQuit) {
    quit_ = true;
    return 0;
  }
  if (taskbarMsg_ != 0 && msg == taskbarMsg_) {
    if (!opts_.headless) {
      trayInstalled_ = false;
      InstallTray();
    }
    return 0;
  }
  if (msg == WM_DISPLAYCHANGE || (msg == WM_DPICHANGED && w == hwnd_)) pet_.screen = nullptr;
  if (msg == WM_CLOSE || msg == WM_ENDSESSION) {
    quit_ = true;
    return 0;
  }
  return DefWindowProcW(w, msg, wp, lp);
}

// ---------- lifecycle ----------

bool App::Init(HINSTANCE inst) {
  inst_ = inst;
  uiThreadId_ = GetCurrentThreadId();
  QueryPerformanceFrequency(&qpcFreq_);
  QueryPerformanceCounter(&qpcStart_);

  if (!opts_.dataDir.empty()) SetDataDirOverride(opts_.dataDir);
  dataDir_ = DataDir();
  configPath_ = JoinPath(dataDir_, "config.json");
  pluginsDir_ = JoinPath(dataDir_, "plugins");
  soundsDir_ = JoinPath(dataDir_, "sounds");
  serverJsonPath_ = JoinPath(dataDir_, "server.json");
  EnsureDir(dataDir_);
  EnsureDir(pluginsDir_);
  EnsureDir(soundsDir_);

  cfg_ = LoadConfig(configPath_);
  cfg_.coat = NormalizeCoat(cfg_.coat);
  cfg_.size = NormalizeSize(cfg_.size);
  sound_.Init(soundsDir_);
  plugins_.Load(pluginsDir_, cfg_.allowPluginScripts);

  taskbarMsg_ = RegisterWindowMessageW(L"TaskbarCreated");

  WNDCLASSW wc{};
  wc.lpfnWndProc = StaticWndProc;
  wc.hInstance = inst;
  wc.lpszClassName = L"Forepaw2Control";
  if (!RegisterClassW(&wc)) return false;

  WNDCLASSW ow{};
  ow.lpfnWndProc = DefWindowProcW;
  ow.hInstance = inst;
  ow.lpszClassName = L"Forepaw2Overlay";
  RegisterClassW(&ow);  // already registered is fine

  hwnd_ = CreateWindowExW(0, L"Forepaw2Control", L"Forepaw-2", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, inst, nullptr);
  if (!hwnd_) return false;
  SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));

  if (!opts_.headless) {
    const DWORD overlay = WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT | WS_EX_LAYERED | WS_EX_TOPMOST;
    pet_.cat.hwnd = CreateWindowExW(overlay, L"Forepaw2Overlay", L"Forepaw-2 Cat", WS_POPUP, 0, 0, 1, 1, nullptr,
                                    nullptr, inst, nullptr);
    pet_.yarn.hwnd = CreateWindowExW(overlay, L"Forepaw2Overlay", L"Forepaw-2 Yarn", WS_POPUP, 0, 0, 1, 1, nullptr,
                                     nullptr, inst, nullptr);
    if (!pet_.cat.hwnd || !pet_.yarn.hwnd) return false;
    bubbleWin_.Create(inst, 300, 140, L"Forepaw-2 Bubble", true);
  }

  pet_.atlas.init();  // loads embedded frames.bin (resource 102) via WIC; may throw

  timer_ = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
  if (!timer_) timer_ = CreateWaitableTimerW(nullptr, FALSE, nullptr);
  if (!timer_) return false;

  if (!opts_.noPointer && !opts_.headless) pointer_.Init();

  if (server_.Start(kDefaultPort, kMaxPort, [this](const HttpRequest& req) { return HandleHttp(req); })) {
    const std::string info = Format("{\"port\":%d,\"pid\":%lu,\"name\":\"%s\",\"version\":\"%s\"}", server_.port(),
                                    static_cast<unsigned long>(GetCurrentProcessId()), kAppName, kAppVersion);
    WriteTextFile(serverJsonPath_, info);
  }

  if (!opts_.headless) {
    InstallTray();
    RAWINPUTDEVICE mouse{};
    mouse.usUsagePage = 0x01;  // HID_USAGE_PAGE_GENERIC
    mouse.usUsage = 0x02;      // HID_USAGE_GENERIC_MOUSE
    mouse.dwFlags = RIDEV_INPUTSINK;
    mouse.hwndTarget = hwnd_;
    RegisterRawInputDevices(&mouse, 1, sizeof(mouse));
    RegisterHotKey(hwnd_, 1, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'F');
    RegisterHotKey(hwnd_, 2, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'P');
  }

  running_ = true;
  dirty_ = true;
  return true;
}

void App::Shutdown() {
  if (shuttingDown_) return;
  shuttingDown_ = true;
  running_ = false;
  if (hwnd_) {
    UnregisterHotKey(hwnd_, 1);
    UnregisterHotKey(hwnd_, 2);
  }
  RemoveTray();
  pointer_.Shutdown();
  sound_.Stop();
  server_.Stop();
  if (!serverJsonPath_.empty()) std::remove(serverJsonPath_.c_str());
  if (timer_) {
    CloseHandle(timer_);
    timer_ = nullptr;
  }
  pet_.cat.hide();
  pet_.yarn.hide();
  HideBubble();
  bubbleWin_.Destroy();
  if (pet_.cat.hwnd) {
    DestroyWindow(pet_.cat.hwnd);
    pet_.cat.hwnd = nullptr;
  }
  if (pet_.yarn.hwnd) {
    DestroyWindow(pet_.yarn.hwnd);
    pet_.yarn.hwnd = nullptr;
  }
  if (hwnd_) {
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
  }
}

int App::Run(HINSTANCE inst, const AppOptions& opts) {
  opts_ = opts;
  try {
    if (!Init(inst)) {
      Shutdown();
      return 1;
    }
  } catch (...) {
    Shutdown();
    if (!opts_.silent) {
      MessageBoxW(nullptr, L"Forepaw-2 启动失败：无法读取内置猫咪帧资源（frames.bin）。\n请重新下载完整的 Forepaw-2.exe。",
                  kAppNameW, MB_OK | MB_ICONERROR);
    }
    return 1;
  }

  double last = -1.0, deadline = 0.0, armed = -1.0;
  double reportAt = 0.0;
  double frames = 0.0;

  HANDLE waits[2] = {timer_, nullptr};
  DWORD waitCount = 1;
  if (pointer_.initialized() && pointer_.guardHandle()) {
    waits[1] = pointer_.guardHandle();
    waitCount = 2;
  }
  LARGE_INTEGER due{};

  while (!quit_) {
    MSG msg;
    for (int i = 0; i < 64 && PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE); ++i) {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
    if (quit_) break;

    const double t = NowSec();
    if (!paused_) {
      if (dirty_) {
        deadline = std::min(deadline, last + kFrameInterval);
        dirty_ = false;
      }
      if (t + 0.0007 >= deadline && t - last >= kFrameInterval * 0.85) {
        POINT p{};
        GetCursorPos(&p);
        if (!opts_.headless) {
          if (held_ && !(GetAsyncKeyState(VK_LBUTTON) & 0x8000)) EndDrag(t);
          if (held_ && !pet_.drag &&
              std::hypot(double(p.x - down_.x), double(p.y - down_.y)) >= 3.0) {
            pet_.drag = true;
            ClearOverride();
            pet_.lastMove = t;
            DispatchEvents({"drag.start"});
          }
        }
        const double dt = std::clamp(t - last, 0.001, 0.1);
        const double period = RenderFrame(t, dt);
        ++frames;
        last = t;
        deadline = t + std::max(kFrameInterval, period);
        if (t - reportAt >= 2.0) {
          fps_ = frames / (t - reportAt);
          frames = 0.0;
          reportAt = t;
          if (trayInstalled_) {
            swprintf_s(nid_.szTip, L"Forepaw-2 · %.0f FPS", fps_);
            Shell_NotifyIconW(NIM_MODIFY, &nid_);
          }
        }
      }
      if (armed != deadline) {
        const double remain = std::max(0.001, deadline - NowSec());
        due.QuadPart = -LONGLONG(std::max(1.0, remain * 1e7));
        SetWaitableTimer(timer_, &due, 0, nullptr, nullptr, FALSE);
        armed = deadline;
      }
    } else if (armed != -1.0) {
      CancelWaitableTimer(timer_);
      armed = -1.0;
    }

    const DWORD result = MsgWaitForMultipleObjectsEx(waitCount, waits, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    if (result == WAIT_OBJECT_0) {
      armed = -1.0;
    } else if (waitCount == 2 && result == WAIT_OBJECT_0 + 1) {
      break;  // cursor-restore guard exited: stop rather than leaving the system without a cursor
    } else if (result == WAIT_FAILED) {
      break;
    }
  }
  running_ = false;
  Shutdown();
  return 0;
}

}  // namespace fp