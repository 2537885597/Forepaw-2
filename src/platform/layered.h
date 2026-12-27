#pragma once

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

#include <functional>

namespace fp {

// A borderless, topmost, per-pixel-alpha tool window. Content is painted with GDI+
// into a 32-bit premultiplied DIB and presented with UpdateLayeredWindow.
class LayeredWindow {
 public:
  LayeredWindow() = default;
  ~LayeredWindow();
  LayeredWindow(const LayeredWindow&) = delete;
  LayeredWindow& operator=(const LayeredWindow&) = delete;

  bool Create(HINSTANCE inst, int width, int height, const wchar_t* title, bool clickThrough = true);
  void Destroy();

  bool valid() const { return hwnd_ != nullptr; }
  HWND hwnd() const { return hwnd_; }
  int width() const { return w_; }
  int height() const { return h_; }
  const void* pixels() const { return bits_; }

  // Re-creates the backing surface when the size changes. Returns true if resized.
  bool Resize(int width, int height);

  // Paints a fresh frame into the backing surface (cleared to transparent first).
  void Render(const std::function<void(Gdiplus::Graphics&, int w, int h)>& paint);

  // Presents the last painted frame at physical screen pixel (x, y).
  void Present(int x, int y, BYTE alpha = 255);
  void Hide();

 private:
  void freeSurface();
  HWND hwnd_ = nullptr;
  int w_ = 0;
  int h_ = 0;
  HDC memDC_ = nullptr;
  HBITMAP dib_ = nullptr;
  HGDIOBJ oldBmp_ = nullptr;
  void* bits_ = nullptr;
  bool dirty_ = true;
  bool shown_ = false;
  bool hasPresented_ = false;
  int lastX_ = 0;
  int lastY_ = 0;
  BYTE lastAlpha_ = 255;
  ULONG_PTR gdiplusToken_ = 0;
};

HINSTANCE AppInstance();

}  // namespace fp