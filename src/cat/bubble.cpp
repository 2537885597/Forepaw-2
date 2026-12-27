#include "cat/bubble.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace fp {

namespace {

constexpr float kW = 300.0f, kH = 140.0f;
const wchar_t* kFont = L"Microsoft YaHei UI";

void AddRoundedRect(Gdiplus::GraphicsPath& path, float x, float y, float w, float h, float r) {
  const float d = r * 2.0f;
  path.AddArc(x, y, d, d, 180.0f, 90.0f);
  path.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
  path.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
  path.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
  path.CloseFigure();
}

float MeasureLine(Gdiplus::Graphics& g, const std::wstring& s, float em) {
  Gdiplus::Font font(kFont, em, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
  Gdiplus::PointF origin(0, 0);
  Gdiplus::RectF box;
  g.MeasureString(s.c_str(), static_cast<INT>(s.size()), &font, origin, &box);
  return box.Width;
}

std::vector<std::wstring> WrapLines(Gdiplus::Graphics& g, const std::wstring& text, float em, float maxW,
                                    int maxLines) {
  std::vector<std::wstring> lines;
  std::wstring cur;
  for (wchar_t ch : text) {
    if (ch == L'\n') {
      lines.push_back(cur);
      cur.clear();
      continue;
    }
    if (ch == L'\r') continue;
    std::wstring test = cur + ch;
    if (!cur.empty() && MeasureLine(g, test, em) > maxW) {
      lines.push_back(cur);
      cur.clear();
      if (ch == L' ') continue;
      cur += ch;
    } else {
      cur = test;
    }
  }
  if (!cur.empty()) lines.push_back(cur);
  if (static_cast<int>(lines.size()) > maxLines) {
    lines.resize(static_cast<size_t>(maxLines));
    lines.back() += L"…";
  }
  return lines;
}

}  // namespace

void DrawSpeechBubble(Gdiplus::Graphics& g, const std::wstring& text, float alpha) {
  if (text.empty() || alpha <= 0.01f) return;
  alpha = std::clamp(alpha, 0.0f, 1.0f);
  g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
  g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
  g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);

  float em = 15.0f;
  const float maxTextW = 250.0f;
  std::vector<std::wstring> lines = WrapLines(g, text, em, maxTextW, 2);
  if (lines.size() == 2 && lines[1].size() > 16) {
    em = 13.0f;
    lines = WrapLines(g, text, em, maxTextW, 3);
  }
  if (lines.empty()) return;
  const float lineH = em * 1.36f;
  float maxLineW = 0.0f;
  for (const auto& ln : lines) maxLineW = std::max(maxLineW, MeasureLine(g, ln, em));
  const float padX = 12.0f, padY = 8.0f;
  const float bw = std::min(kW - 16.0f, maxLineW + 2.0f + padX * 2.0f);
  const float bh = lineH * static_cast<float>(lines.size()) + padY * 2.0f;
  const float bottom = kH - 9.0f;  // leave room for the tail
  const float left = (kW - bw) / 2.0f;
  const float top = bottom - bh;

  // Soft drop shadow.
  {
    Gdiplus::GraphicsPath shadow;
    AddRoundedRect(shadow, left, top + 2.5f, bw, bh, 10.0f);
    Gdiplus::SolidBrush sb(Gdiplus::Color(static_cast<BYTE>(34 * alpha), 0, 0, 0));
    g.FillPath(&sb, &shadow);
  }
  Gdiplus::GraphicsPath body;
  AddRoundedRect(body, left, top, bw, bh, 10.0f);
  Gdiplus::SolidBrush fill(Gdiplus::Color(static_cast<BYTE>(246 * alpha), 0xFD, 0xFB, 0xF7));
  g.FillPath(&fill, &body);
  Gdiplus::Pen border(Gdiplus::Color(static_cast<BYTE>(58 * alpha), 0x2B, 0x2A, 0x33), 1.4f);
  g.DrawPath(&border, &body);
  Gdiplus::PointF tail[3] = {Gdiplus::PointF(kW / 2.0f - 6.0f, bottom - 0.8f),
                             Gdiplus::PointF(kW / 2.0f + 6.0f, bottom - 0.8f),
                             Gdiplus::PointF(kW / 2.0f, bottom + 8.5f)};
  Gdiplus::GraphicsPath tailPath;
  tailPath.AddPolygon(tail, 3);
  g.FillPath(&fill, &tailPath);
  g.DrawLine(&border, tail[0].X, tail[0].Y, tail[2].X, tail[2].Y - 0.3f);
  g.DrawLine(&border, tail[2].X, tail[2].Y - 0.3f, tail[1].X, tail[1].Y);

  Gdiplus::Font font(kFont, em, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
  Gdiplus::SolidBrush textBrush(Gdiplus::Color(static_cast<BYTE>(255 * alpha), 0x26, 0x25, 0x30));
  Gdiplus::StringFormat fmt;
  fmt.SetAlignment(Gdiplus::StringAlignmentCenter);
  fmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
  fmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
  for (size_t i = 0; i < lines.size(); ++i) {
    const float cy = top + padY + lineH * (static_cast<float>(i) + 0.5f);
    Gdiplus::RectF box(left, cy - lineH / 2.0f, bw, lineH);
    g.DrawString(lines[i].c_str(), static_cast<INT>(lines[i].size()), &font, box, &fmt, &textBrush);
  }
}

}  // namespace fp