#pragma once
// The real pointer marker: a compact BLACK dot (white ring + faint halo) whose
// hotspot is the dot's centre. It replaces the Windows cursor scheme while
// Forepaw-2 is active, so the click point is always unambiguous; the big cat is
// an overlay companion that chases the dot.
//
// Guard process / SPI_SETCURSORS restore logic adapted from
// SpaceX-Vision/CatCursor (Windows/native/laser.h, MIT License,
// Copyright (c) 2026 CatCursor contributors); the red laser dot is replaced by
// a black dot to match the Forepaw-2 / catcursor.space look.

#include <windows.h>

#include <cmath>
#include <cstdio>
#include <cstring>

namespace fp {

inline bool RestoreCursorScheme() { return SystemParametersInfoW(SPI_SETCURSORS, 0, nullptr, 0) != FALSE; }

// Second process: waits for the main process to exit and, if the "active" event
// is still signaled (abnormal termination), restores the Windows cursor scheme.
inline int GuardMain(const wchar_t* args) {
  HANDLE parent = nullptr, active = nullptr;
  if (swscanf_s(args, L"--guard %p %p", &parent, &active) != 2) return 1;
  int rc = 0;
  if (WaitForSingleObject(parent, INFINITE) == WAIT_OBJECT_0 && WaitForSingleObject(active, 0) == WAIT_OBJECT_0) {
    rc = RestoreCursorScheme() ? 0 : 1;
  }
  return rc;
}

class PointerDot {
 public:
  PointerDot() = default;
  ~PointerDot() { Shutdown(); }
  PointerDot(const PointerDot&) = delete;
  PointerDot& operator=(const PointerDot&) = delete;

  bool Init() {
    if (inited_) return true;
    dot_ = MakeCursor(false);
    blank_ = MakeCursor(true);
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    active_ = CreateEventW(&sa, TRUE, FALSE, nullptr);
    HANDLE parent = OpenProcess(SYNCHRONIZE, TRUE, GetCurrentProcessId());
    if (!dot_ || !blank_ || !active_ || !parent) {
      if (parent) CloseHandle(parent);
      Shutdown();
      return false;
    }
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    wchar_t cmd[MAX_PATH + 96]{};
    swprintf_s(cmd, L"\"%ls\" --guard %p %p", exe, parent, active_);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    BOOL ok = CreateProcessW(exe, cmd, nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi);
    CloseHandle(parent);
    if (!ok) {
      Shutdown();
      return false;
    }
    CloseHandle(pi.hThread);
    guard_ = pi.hProcess;
    inited_ = true;
    return true;
  }

  // target: 0 = restore the user's cursor scheme, 1 = black dot, 2 = blank (while dragging)
  bool Set(int target) {
    if (!inited_) return false;
    if (target == 0) {
      if (mode_ == 0) return true;
      if (RestoreCursorScheme()) {
        ResetEvent(active_);
        mode_ = 0;
        return true;
      }
      return false;
    }
    SetEvent(active_);
    mode_ = target;
    // OCR_NORMAL .. OCR_PIN (same 14 roles the upstream CatCursor covers).
    static const int kIds[] = {32512, 32513, 32514, 32515, 32516, 32642, 32643,
                               32644, 32645, 32646, 32648, 32649, 32650, 32651};
    bool any = false;
    for (int id : kIds) {
      HCURSOR c = CopyCursor(target == 2 ? blank_ : dot_);
      if (!c) continue;
      if (SetSystemCursor(c, id)) {
        any = true;
      } else {
        DestroyCursor(c);
      }
    }
    if (!any) mode_ = 0;
    return any;
  }

  void Shutdown() {
    if (inited_) Set(0);
    if (dot_) DestroyCursor(dot_);
    if (blank_) DestroyCursor(blank_);
    dot_ = nullptr;
    blank_ = nullptr;
    if (guard_) CloseHandle(guard_);
    if (active_) CloseHandle(active_);
    guard_ = nullptr;
    active_ = nullptr;
    inited_ = false;
    mode_ = 0;
  }

  bool initialized() const { return inited_; }
  bool replaced() const { return mode_ != 0; }
  int mode() const { return mode_; }
  HANDLE guardHandle() const { return guard_; }  // signaled when the restore guard exits

 private:
  // Builds the 32bpp premultiplied cursor bitmap (black core + white ring + faint
  // white halo, all scaled to the current system cursor size).
  static HCURSOR MakeCursor(bool hidden) {
    const int n = GetSystemMetrics(SM_CXCURSOR);
    if (n < 16 || n > 256) return nullptr;
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), n, -n, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* data = nullptr;
    HBITMAP color = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &data, nullptr, 0);
    if (!color || !data) {
      if (color) DeleteObject(color);
      return nullptr;
    }
    std::memset(data, 0, static_cast<size_t>(n) * n * 4u);
    HBITMAP mask = CreateBitmap(n, n, 1, 1, nullptr);
    if (!mask) {
      DeleteObject(color);
      return nullptr;
    }
    HDC dc = CreateCompatibleDC(nullptr);
    if (dc) {
      auto old = SelectObject(dc, mask);
      PatBlt(dc, 0, 0, n, n, hidden ? WHITENESS : BLACKNESS);
      SelectObject(dc, old);
      DeleteDC(dc);
    }
    if (!hidden) {
      auto clamp01 = [](double v) { return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v); };
      const double k = 32.0 / n;  // design units: 32 px at 96 DPI
      DWORD* px = static_cast<DWORD*>(data);
      for (int y = 0; y < n; ++y) {
        for (int x = 0; x < n; ++x) {
          const double dx = (x - n / 2.0) * k;
          const double dy = (y - n / 2.0) * k;
          const double r = std::hypot(dx, dy);
          if (r > 12.0) continue;  // far outside: fully transparent, zero alpha
          const double aCore = clamp01(4.6 - r + 0.5);          // solid black core
          const double aRing = 0.95 * clamp01(6.6 - r + 0.5);   // white separating ring
          const double aHalo = 0.16 * clamp01((11.0 - r) / 1.5);  // faint halo on dark windows
          // Composite back-to-front in premultiplied float: halo -> ring -> core.
          double pr = aHalo, pg = aHalo, pb = aHalo, pa = aHalo;
          pr = aRing + pr * (1 - aRing);
          pg = aRing + pg * (1 - aRing);
          pb = aRing + pb * (1 - aRing);
          pa = aRing + pa * (1 - aRing);
          pr = (12.0 / 255.0) * aCore + pr * (1 - aCore);
          pg = (12.0 / 255.0) * aCore + pg * (1 - aCore);
          pb = (14.0 / 255.0) * aCore + pb * (1 - aCore);
          pa = aCore + pa * (1 - aCore);
          const DWORD A = static_cast<DWORD>(clamp01(pa) * 255.0 + 0.5);
          const DWORD R = static_cast<DWORD>(clamp01(pr) * 255.0 + 0.5);
          const DWORD G = static_cast<DWORD>(clamp01(pg) * 255.0 + 0.5);
          const DWORD B = static_cast<DWORD>(clamp01(pb) * 255.0 + 0.5);
          px[y * n + x] = (A << 24) | (R << 16) | (G << 8) | B;
        }
      }
    }
    ICONINFO icon{FALSE, static_cast<DWORD>(n / 2), static_cast<DWORD>(n / 2), mask, color};
    HCURSOR c = CreateIconIndirect(&icon);
    DeleteObject(color);
    DeleteObject(mask);
    return c;
  }

  bool inited_ = false;
  HANDLE active_ = nullptr, guard_ = nullptr;
  HCURSOR dot_ = nullptr, blank_ = nullptr;
  int mode_ = 0;
};

}  // namespace fp