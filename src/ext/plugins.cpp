#include "ext/plugins.h"

#include <algorithm>
#include <thread>

#include "core/common.h"
#include "core/http_client.h"

namespace fp {

namespace {

bool ParseLoopbackUrl(const std::string& url, int& port, std::string& path) {
  std::string u = Trim(url);
  std::string lower = ToLower(u);
  if (lower.rfind("http://127.0.0.1:", 0) == 0) {
    u = u.substr(17);
  } else if (lower.rfind("http://localhost:", 0) == 0) {
    u = u.substr(17);
  } else {
    return false;
  }
  size_t slash = u.find('/');
  std::string portStr = slash == std::string::npos ? u : u.substr(0, slash);
  path = slash == std::string::npos ? "/" : u.substr(slash);
  if (portStr.empty() || portStr.size() > 5) return false;
  for (char c : portStr)
    if (c < '0' || c > '9') return false;
  port = atoi(portStr.c_str());
  return port >= 1024 && port <= 65535;
}

std::string ReadSoundField(const Json& j, const char* key) {
  std::string s = ToLower(Trim(j.At(key).AsString()));
  if (s == "meow" || s == "purr" || s == "bell") return s;
  return std::string();
}

bool LoadOnePlugin(const std::string& dir, const std::string& folderName, PluginInfo& out, std::string& err) {
  std::string path = JoinPath(dir, "plugin.json");
  std::string text;
  if (!ReadTextFile(path, text)) {
    err = "cannot read plugin.json";
    return false;
  }
  if (text.size() > 64u * 1024u) {
    err = "plugin.json too large";
    return false;
  }
  Json j;
  if (!Json::Parse(text, j) || !j.IsObject()) {
    err = "plugin.json is not valid JSON";
    return false;
  }
  std::string id = j.At("id").AsString(folderName);
  if (!IsSafeId(id) || id != folderName) {
    err = "plugin id must equal its folder name ([A-Za-z0-9_-] up to 48 chars)";
    return false;
  }
  out = PluginInfo();
  out.id = id;
  out.name = j.At("name").AsString(id);
  out.version = j.At("version").AsString("1.0.0");
  out.description = j.At("description").AsString();
  out.dir = dir;
  out.enabled = j.At("enabled").AsBool(true);
  out.script = j.At("script").AsString();
  if (j.Has("webhook")) {
    int p = 0;
    std::string wp;
    if (ParseLoopbackUrl(j.At("webhook").AsString(), p, wp)) {
      out.webhook = j.At("webhook").AsString();
    } else {
      err = "webhook ignored: only http://127.0.0.1:<port>/path or http://localhost:<port>/path is allowed";
    }
  }
  if (j.At("rules").IsArray()) {
    const Json& rules = j.At("rules");
    size_t n = std::min<size_t>(rules.Size(), 48);
    for (size_t i = 0; i < n; ++i) {
      const Json& r = rules.At(i);
      if (!r.IsObject()) continue;
      PluginRule rule;
      rule.on = ToLower(Trim(r.At("on").AsString()));
      rule.state = ToLower(Trim(r.At("state").AsString()));
      rule.say = r.At("say").AsString();
      rule.saySec = static_cast<float>(r.At("saySec").AsDouble(0.0));
      rule.action = ToLower(Trim(r.At("action").AsString()));
      rule.actionSec = static_cast<float>(r.At("actionSec").AsDouble(0.0));
      rule.sound = ReadSoundField(r, "sound");
      if (rule.action == "pause" || rule.action == "resume" || rule.action == "quit") rule.action.clear();
      if (rule.on.empty()) continue;
      if (rule.say.empty() && rule.action.empty() && rule.sound.empty()) continue;
      out.rules.push_back(rule);
    }
  }
  return true;
}

}  // namespace

void PluginManager::Clear() {
  plugins_.clear();
  warnings_.clear();
}

void PluginManager::Load(const std::string& pluginsDir, bool allowScripts) {
  Clear();
  EnsureDir(pluginsDir);
  for (const auto& name : ListDirs(pluginsDir)) {
    if (!IsSafeId(name) || name == "_template") continue;
    PluginInfo info;
    std::string warn;
    std::string dir = JoinPath(pluginsDir, name);
    if (!LoadOnePlugin(dir, name, info, warn)) {
      warnings_.push_back(name + ": " + warn);
      continue;
    }
    if (!warn.empty()) warnings_.push_back(name + ": " + warn);
    if (!info.script.empty() && !allowScripts) {
      warnings_.push_back(name + ": script '" + info.script + "' ignored (enable allowPluginScripts to allow in a future release)");
    }
    plugins_.push_back(info);
  }
  std::sort(plugins_.begin(), plugins_.end(),
            [](const PluginInfo& a, const PluginInfo& b) { return a.id < b.id; });
}

size_t PluginManager::EnabledCount() const {
  size_t n = 0;
  for (const auto& p : plugins_)
    if (p.enabled) ++n;
  return n;
}

bool PluginManager::HasWebhooks() const {
  for (const auto& p : plugins_)
    if (p.enabled && !p.webhook.empty()) return true;
  return false;
}

std::vector<PluginManager::Effect> PluginManager::Dispatch(const std::string& event, const std::string& companionState) const {
  std::vector<Effect> effects;
  for (const auto& p : plugins_) {
    if (!p.enabled) continue;
    for (const auto& r : p.rules) {
      if (r.on != event) continue;
      if (!r.state.empty() && r.state != companionState) continue;
      Effect e;
      e.pluginId = p.id;
      e.say = r.say;
      e.saySec = r.saySec;
      e.action = r.action;
      e.actionSec = r.actionSec;
      e.sound = r.sound;
      effects.push_back(e);
      if (effects.size() >= 16) return effects;
    }
  }
  return effects;
}

void PluginManager::NotifyWebhooks(const std::string& event, const Json& payload) const {
  for (const auto& p : plugins_) {
    if (!p.enabled || p.webhook.empty()) continue;
    int port = 0;
    std::string path;
    if (!ParseLoopbackUrl(p.webhook, port, path)) continue;
    Json body = payload;
    body.Set("event", event);
    body.Set("plugin", p.id);
    std::string text = body.Dump();
    std::thread([port, path, text]() { HttpLocalRequest(port, "POST", path, text); }).detach();
  }
}

Json PluginManager::ToJson() const {
  Json root = Json::MakeObject();
  Json arr = Json::MakeArray();
  for (const auto& p : plugins_) {
    Json j = Json::MakeObject();
    j.Set("id", p.id);
    j.Set("name", p.name);
    j.Set("version", p.version);
    j.Set("description", p.description);
    j.Set("enabled", p.enabled);
    j.Set("rules", static_cast<int>(p.rules.size()));
    j.Set("webhook", !p.webhook.empty());
    j.Set("script", p.script);
    arr.Push(j);
  }
  root.Set("ok", true);
  root.Set("plugins", arr);
  Json w = Json::MakeArray();
  for (const auto& s : warnings_) w.Push(s);
  root.Set("warnings", w);
  return root;
}

}  // namespace fp