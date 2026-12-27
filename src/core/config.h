#pragma once

#include <string>

#include "core/json.h"

namespace fp {

struct Config {
  std::string coat = "black";  // black | orange
  std::string size = "m";      // s | m | l | xl
  bool sounds = false;
  bool replaceCursor = true;
  bool fullscreenRestore = true;
  bool autostart = false;
  bool pluginsEnabled = true;
  bool allowPluginScripts = false;  // reserved for a future release
  int sleepAfterSec = 4;

  Json ToJson() const;
  static Config FromJson(const Json& j);
};

// Logical cat size in CatCursor units (55 / 78 / 116 / 150 at 100% DPI).
int SizePxFor(const std::string& size);
std::string NormalizeSize(const std::string& size);
std::string NormalizeCoat(const std::string& coat);
Config LoadConfig(const std::string& path);
bool SaveConfig(const std::string& path, const Config& cfg);

}  // namespace fp