#pragma once

// Resource IDs shared by app.rc and the C++ code.
#define IDI_APP 101
// 102 RCDATA = dist/frames/frames.bin (baked CatCursor frame atlas)
// 104 RCDATA = resources/sounds/purr.wav (real cat purr recording, KuroCat MIT)
#define IDR_SOUND_PURR 104
// Used by installer/setup.cpp (RCDATA payload = Forepaw-2-Windows-x64.zip)
#define IDR_PAYLOAD 200