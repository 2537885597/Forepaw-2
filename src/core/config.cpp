#include "core/config.h"

#include <algorithm>

#include "core/common.h"

namespace fp {

Json Config::ToJson() const {
  Json j = Json::MakeObject();
  j.Set("coat", NormalizeCoat(coat));
  j.Set("size", NormalizeSize(size));
  j.Set("sounds", sounds);
  j.Set("replaceCursor", replaceCursor);
  j.Set("fullscreenRestore", fullscreenRestore);
  j.Set("autostart", autostart);
  j.Set("pluginsEnabled", pluginsEnabled);
  j.Set("allowPluginScripts", allowPluginScripts);
  j.Set("sleepAfterSec", sleepAfterSec);
  return j;
}

Config Config::FromJson(const Json& j) {
  Config c;
  if (!j.IsObject()) return c;
  c.coat = NormalizeCoat(j.At("coat").AsString("black"));
  c.size = NormalizeSize(j.At("size").AsString("m"));
  c.sounds = j.At("sounds").AsBool(false);
  c.replaceCursor = j.At("replaceCursor").AsBool(true);
  c.fullscreenRestore = j.At("fullscreenRestore").AsBool(true);
  c.autostart = j.At("autostart").AsBool(false);
  c.pluginsEnabled = j.At("pluginsEnabled").AsBool(true);
  c.allowPluginScripts = j.At("allowPluginScripts").AsBool(false);
  c.sleepAfterSec = std::clamp(j.At("sleepAfterSec").AsInt(4), 3, 600);
  return c;
}

int SizePxFor(const std::string& size) {
  const std::string s = NormalizeSize(size);
  if (s == "s") return 55;
  if (s == "l") return 116;
  if (s == "xl") return 150;
  return 78;
}

std::string NormalizeSize(const std::string& size) {
  std::string s = ToLower(Trim(size));
  if (s == "s" || s == "small") return "s";
  if (s == "l" || s == "large") return "l";
  if (s == "xl" || s == "xlarge") return "xl";
  return "m";
}

std::string NormalizeCoat(const std::string& coat) {
  std::string c = ToLower(Trim(coat));
  if (c == "orange" || c == "橘猫" || c == "橘") return "orange";
  return "black";
}

Config LoadConfig(const std::string& path) {
  std::string text;
  if (!ReadTextFile(path, text)) return Config();
  Json j;
  if (!Json::Parse(text, j)) return Config();
  return Config::FromJson(j);
}

bool SaveConfig(const std::string& path, const Config& cfg) {
  return WriteTextFile(path, cfg.ToJson().DumpPretty(2) + "\n");
}

}  // namespace fp