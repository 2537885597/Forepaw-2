#pragma once

#include <objidl.h>
#include <gdiplus.h>

#include <string>

namespace fp {

// Paints a speech bubble (auto width, up to three lines, tail pointing down at
// the bubble's bottom centre) into a GDI+ target. The design canvas is 300x140
// units; the caller scales `g` to the real window size.
void DrawSpeechBubble(Gdiplus::Graphics& g, const std::wstring& text, float alpha);

}  // namespace fp