#pragma once

#include <string>
#include <vector>

#include "core/json.h"

namespace fp {

// Declarative plugin rules, loaded from <data>/plugins/<id>/plugin.json.
// Plugins can only react to Forepaw-2 events with safe built-in effects (say / action /
// sound) and optionally POST events to a loopback webhook. No arbitrary code is run;
// the optional "script" field is recorded but ignored in v1.

struct PluginRule {
  std::string on;       // event name: click, swat, drag.start, drag.end, roll, pet, meow,
                        // sleep, wake, action, say, companion.thinking/working/done/error/idle
  std::string state;    // optional companion state filter (thinking/working/done/error/idle)
  std::string say;
  float saySec = 0.0f;
  std::string action;
  float actionSec = 0.0f;
  std::string sound;    // meow | purr | bell
};

struct PluginInfo {
  std::string id;
  std::string name;
  std::string version;
  std::string description;
  std::string dir;
  bool enabled = true;
  std::string webhook;  // optional loopback URL, e.g. http://127.0.0.1:8787/forepaw2
  std::string script;   // declared but not executed in v1
  std::vector<PluginRule> rules;
};

class PluginManager {
 public:
  struct Effect {
    std::string pluginId;
    std::string say;
    float saySec = 0.0f;
    std::string action;
    float actionSec = 0.0f;
    std::string sound;
  };

  void Clear();
  void Load(const std::string& pluginsDir, bool allowScripts);

  std::vector<Effect> Dispatch(const std::string& event, const std::string& companionState) const;
  void NotifyWebhooks(const std::string& event, const Json& payload) const;

  const std::vector<PluginInfo>& plugins() const { return plugins_; }
  const std::vector<std::string>& warnings() const { return warnings_; }
  size_t Count() const { return plugins_.size(); }
  size_t EnabledCount() const;
  bool HasWebhooks() const;

  Json ToJson() const;

 private:
  std::vector<PluginInfo> plugins_;
  std::vector<std::string> warnings_;
};

}  // namespace fp