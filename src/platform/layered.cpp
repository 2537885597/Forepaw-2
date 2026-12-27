#include "platform/layered.h"

#include <algorithm>
#include <cstring>

namespace fp {

namespace {

const wchar_t* kClassName = L"Forepaw2LayeredSurface";

LRESULT CALLBACK LayeredProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_NCHITTEST) return HTTRANSPARENT;
  if (msg == WM_ERASEBKGND) return 1;
  return DefWindowProcW(hwnd, msg, wp, lp);
}

bool RegisterLayeredClass(HINSTANCE inst) {
  static bool registered = false;
  if (registered) return true;
  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = LayeredProc;
  wc.hInstance = inst;
  wc.lpszClassName = kClassName;
  ATOM a = RegisterClassExW(&wc);
  registered = (a != 0) || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
  return registered;
}

}  // namespace

HINSTANCE AppInstance() {
  static HINSTANCE inst = GetModuleHandleW(nullptr);
  return inst;
}

LayeredWindow::~LayeredWindow() { Destroy(); }

bool LayeredWindow::Create(HINSTANCE inst, int width, int height, const wchar_t* title, bool clickThrough) {
  Destroy();
  if (width <= 0 || height <= 0) return false;
  if (!RegisterLayeredClass(inst)) return false;
  DWORD ex = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
  if (clickThrough) ex |= WS_EX_TRANSPARENT;
  hwnd_ = CreateWindowExW(ex, kClassName, title ? title : L"Forepaw-2", WS_POPUP, 0, 0, width, height, nullptr, nullptr,
                          inst, nullptr);
  if (!hwnd_) return false;
  if (!Resize(width, height)) {
    Destroy();
    return false;
  }
  dirty_ = true;
  shown_ = false;
  hasPresented_ = false;
  return true;
}

void LayeredWindow::Destroy() {
  freeSurface();
  if (hwnd_) {
    DestroyWindow(hwnd_);
    hwnd_ = nullptr;
  }
  shown_ = false;
  hasPresented_ = false;
}

bool LayeredWindow::Resize(int width, int height) {
  if (width <= 0 || height <= 0) return false;
  if (w_ == width && h_ == height && dib_) return false;
  if (!hwnd_) return false;
  freeSurface();

  HDC screen = GetDC(nullptr);
  memDC_ = CreateCompatibleDC(screen);
  BITMAPINFO bi{};
  bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  bi.bmiHeader.biWidth = width;
  bi.bmiHeader.biHeight = -height;  // top-down
  bi.bmiHeader.biPlanes = 1;
  bi.bmiHeader.biBitCount = 32;
  bi.bmiHeader.biCompression = BI_RGB;
  void* bits = nullptr;
  dib_ = CreateDIBSection(memDC_, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
  if (!dib_ || !bits) {
    ReleaseDC(nullptr, screen);
    freeSurface();
    return false;
  }
  bits_ = bits;
  oldBmp_ = SelectObject(memDC_, dib_);
  w_ = width;
  h_ = height;
  dirty_ = true;
  hasPresented_ = false;
  ReleaseDC(nullptr, screen);
  // Keep a DC leak from accumulating: CreateCompatibleDC was paired with the screen DC above.
  return true;
}

void LayeredWindow::freeSurface() {
  if (memDC_) {
    if (oldBmp_) {
      SelectObject(memDC_, oldBmp_);
      oldBmp_ = nullptr;
    }
    DeleteDC(memDC_);
    memDC_ = nullptr;
  }
  if (dib_) {
    DeleteObject(dib_);
    dib_ = nullptr;
  }
  bits_ = nullptr;
  w_ = 0;
  h_ = 0;
}

void LayeredWindow::Render(const std::function<void(Gdiplus::Graphics&, int w, int h)>& paint) {
  if (!dib_ || !bits_ || !memDC_) return;
  std::memset(bits_, 0, static_cast<size_t>(w_) * static_cast<size_t>(h_) * 4u);
  Gdiplus::Bitmap bmp(w_, h_, w_ * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(bits_));
  if (bmp.GetLastStatus() != Gdiplus::Ok) return;
  {
    Gdiplus::Graphics g(&bmp);
    g.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
    g.Clear(Gdiplus::Color(0, 0, 0, 0));
    paint(g, w_, h_);
    g.Flush();
  }
  dirty_ = true;
}

void LayeredWindow::Present(int x, int y, BYTE alpha) {
  if (!hwnd_ || !memDC_ || !dib_) return;
  if (shown_ && !dirty_ && hasPresented_ && x == lastX_ && y == lastY_ && alpha == lastAlpha_) return;

  POINT ptDst{x, y};
  SIZE sz{w_, h_};
  POINT ptSrc{0, 0};
  BLENDFUNCTION blend{};
  blend.BlendOp = AC_SRC_OVER;
  blend.BlendFlags = 0;
  blend.SourceConstantAlpha = alpha;
  blend.AlphaFormat = AC_SRC_ALPHA;

  HDC screen = GetDC(nullptr);
  BOOL ok = UpdateLayeredWindow(hwnd_, screen, &ptDst, &sz, memDC_, &ptSrc, 0, &blend, ULW_ALPHA);
  ReleaseDC(nullptr, screen);
  if (ok) {
    lastX_ = x;
    lastY_ = y;
    lastAlpha_ = alpha;
    hasPresented_ = true;
    dirty_ = false;
    if (!shown_) {
      ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
      SetWindowPos(hwnd_, HWND_TOPMOST, x, y, w_, h_, SWP_NOACTIVATE | SWP_SHOWWINDOW);
      shown_ = true;
    }
  }
}

void LayeredWindow::Hide() {
  if (hwnd_ && shown_) {
    ShowWindow(hwnd_, SW_HIDE);
    shown_ = false;
  }
}

}  // namespace fp