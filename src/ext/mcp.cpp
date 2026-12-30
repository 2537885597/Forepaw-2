#include "ext/mcp.h"

#include <fcntl.h>
#include <io.h>

#include <cctype>
#include <cstdio>
#include <iostream>
#include <string>

#include "core/common.h"
#include "core/http_client.h"

namespace fp {

namespace {

Json RpcResult(const Json& id, Json result) {
  Json out = Json::MakeObject();
  out.Set("jsonrpc", "2.0");
  out.Set("id", id);
  out.Set("result", result);
  return out;
}

Json ToolDef(const char* name, const char* title, const char* description, const char* schemaJson) {
  Json t = Json::MakeObject();
  t.Set("name", name);
  t.Set("title", title);
  t.Set("description", description);
  Json schema;
  if (Json::Parse(schemaJson, schema)) t.Set("inputSchema", schema);
  return t;
}

Json BuildTools() {
  Json arr = Json::MakeArray();
  arr.Push(ToolDef("forepaw2_status", "猫猫状态",
                   "查询桌面猫猫鼠标 Forepaw-2 的当前状态：毛色、大小、动作、是否暂停、API 端口等。",
                   R"({"type":"object","properties":{},"additionalProperties":false})"));
  arr.Push(ToolDef("forepaw2_action", "猫猫动作",
                   "让桌面猫猫做指定动作。sit 坐下、walk 散步、run 奔跑、swat 挥爪、drag 推毛线球、roll 翻滚、sleep 打盹、pet 摸头、meow 喵叫、stretch 伸懒腰、purr 转圈呼噜、spin 原地转晕。duration 为持续秒数，省略或 0 使用默认时长（sit/walk/run/sleep/drag 省略时会一直保持直到下一次交互）。",
                   R"({"type":"object","properties":{"action":{"type":"string","enum":["sit","walk","run","swat","drag","roll","sleep","pet","meow","stretch","purr","spin"]},"duration":{"type":"number","minimum":0,"description":"持续秒数，0 或省略用默认"}},"required":["action"],"additionalProperties":false})"));
  arr.Push(ToolDef("forepaw2_say", "猫猫说话",
                   "让桌面猫猫头顶冒出一个对话气泡说一句话（最多约 160 字节）。适合向用户播报进度或提醒。",
                   R"({"type":"object","properties":{"text":{"type":"string","maxLength":160},"duration":{"type":"number","minimum":0.8,"maximum":14,"description":"气泡显示秒数，默认 3"}},"required":["text"],"additionalProperties":false})"));
  arr.Push(ToolDef("forepaw2_companion", "AI 伴侣状态",
                   "同步 AI 助手的工作状态：thinking 思考中（坐下抬头+气泡）、working 处理中（快步跟随）、done 完成（开心转圈）、error 出错（委屈趴下）、idle 空闲。可用 text 自定义气泡文案。",
                   R"({"type":"object","properties":{"state":{"type":"string","enum":["idle","thinking","working","done","error"]},"text":{"type":"string","maxLength":160}},"required":["state"],"additionalProperties":false})"));
  arr.Push(ToolDef("forepaw2_coat", "切换毛色",
                   "把猫猫换成指定毛色：black 黑猫（默认，黑英短）或 orange 橘猫。可先用 forepaw2_coats 查看可选 id。",
                   R"({"type":"object","properties":{"id":{"type":"string","enum":["black","orange"]}},"required":["id"],"additionalProperties":false})"));
  arr.Push(ToolDef("forepaw2_coats", "毛色列表", "列出当前可用的全部毛色（黑猫 / 橘猫）。",
                   R"({"type":"object","properties":{},"additionalProperties":false})"));
  arr.Push(ToolDef("forepaw2_config", "修改设置",
                   "修改 Forepaw-2 设置：coat(black/orange)、size(s/m/l/xl)、sounds、replaceCursor、fullscreenRestore、autostart、pluginsEnabled、allowPluginScripts、sleepAfterSec。只需传想修改的字段。",
                   R"({"type":"object","properties":{"coat":{"type":"string","enum":["black","orange"]},"size":{"type":"string","enum":["s","m","l","xl"]},"sounds":{"type":"boolean"},"replaceCursor":{"type":"boolean"},"fullscreenRestore":{"type":"boolean"},"autostart":{"type":"boolean"},"pluginsEnabled":{"type":"boolean"},"allowPluginScripts":{"type":"boolean"},"sleepAfterSec":{"type":"integer","minimum":3,"maximum":600}},"additionalProperties":false})"));
  arr.Push(ToolDef("forepaw2_pause", "暂停/恢复",
                   "暂停或恢复猫猫跟随鼠标。暂停后猫猫停在原地并恢复系统指针。",
                   R"({"type":"object","properties":{"paused":{"type":"boolean"}},"required":["paused"],"additionalProperties":false})"));
  return arr;
}

Json ToolTextResult(bool ok, const Json& result, const std::string& err) {
  Json content = Json::MakeObject();
  Json payload = Json::MakeObject();
  payload.Set("ok", ok);
  if (ok) {
    payload.Set("result", result);
  } else {
    payload.Set("error", err.empty() ? std::string("failed") : err);
  }
  Json text = Json::MakeObject();
  text.Set("type", "text");
  text.Set("text", payload.Dump());
  Json arr = Json::MakeArray();
  arr.Push(text);
  content.Set("content", arr);
  content.Set("isError", !ok);
  if (ok && result.IsObject()) content.Set("structuredContent", result);
  return content;
}

}  // namespace

Json McpError(const Json& id, int code, const std::string& message) {
  Json out = Json::MakeObject();
  out.Set("jsonrpc", "2.0");
  out.Set("id", id);
  Json err = Json::MakeObject();
  err.Set("code", code);
  err.Set("message", message);
  out.Set("error", err);
  return out;
}

Json McpHandle(const Json& request, const OpExecutor& exec) {
  if (!request.IsObject()) return McpError(Json(), -32600, "Invalid Request");
  const bool hasId = request.Has("id");
  const Json id = hasId ? request.At("id") : Json();
  const std::string method = request.At("method").AsString();
  if (method.empty()) return hasId ? McpError(id, -32600, "Invalid Request") : Json();

  // Notifications (no id) never receive a response body.
  if (!hasId) return Json();

  if (method == "initialize") {
    const Json& params = request.At("params");
    std::string proto = params.At("protocolVersion").AsString("2025-03-26");
    Json result = Json::MakeObject();
    result.Set("protocolVersion", proto);
    Json toolsCap = Json::MakeObject();
    toolsCap.Set("listChanged", false);
    Json caps = Json::MakeObject();
    caps.Set("tools", toolsCap);
    result.Set("capabilities", caps);
    Json info = Json::MakeObject();
    info.Set("name", "forepaw-2");
    info.Set("title", "Forepaw-2 猫猫鼠标");
    info.Set("version", kAppVersion);
    result.Set("serverInfo", info);
    result.Set(
        "instructions",
        "Forepaw-2 是一只住在 Windows 桌面上的小猫鼠标：系统光标是一枚光点（真实点击位置；黑猫时是黑色，橘猫时变成橘色），小猫追着光点跑。"
        "你可以在思考或工作时用 forepaw2_companion 同步状态，用 forepaw2_say 让它替你说一句话，用 forepaw2_action 让它做动作，用 forepaw2_coat 在黑色英短（black）和橘猫（orange）之间切换。"
        "所有工具都作用在本机正在运行的 Forepaw-2 桌面上。");
    return RpcResult(id, result);
  }
  if (method == "ping") return RpcResult(id, Json::MakeObject());
  if (method == "tools/list") {
    Json result = Json::MakeObject();
    result.Set("tools", BuildTools());
    return RpcResult(id, result);
  }
  if (method == "resources/list") {
    Json result = Json::MakeObject();
    result.Set("resources", Json::MakeArray());
    return RpcResult(id, result);
  }
  if (method == "prompts/list") {
    Json result = Json::MakeObject();
    result.Set("prompts", Json::MakeArray());
    return RpcResult(id, result);
  }
  if (method == "tools/call") {
    const Json& params = request.At("params");
    if (!params.IsObject()) return McpError(id, -32602, "Invalid params");
    const std::string name = params.At("name").AsString();
    Json args = params.At("arguments");
    if (args.IsNull()) args = Json::MakeObject();
    if (!args.IsObject()) return McpError(id, -32602, "Invalid params: arguments must be an object");

    Json result;
    std::string err;
    bool ok = false;
    if (name == "forepaw2_status") {
      ok = exec("status", args, result, err);
    } else if (name == "forepaw2_action") {
      const std::string action = args.At("action").AsString();
      if (action.empty()) err = "missing argument: action";
      else ok = exec("action", args, result, err);
    } else if (name == "forepaw2_say") {
      const std::string text = args.At("text").AsString();
      if (Trim(text).empty()) err = "missing argument: text";
      else ok = exec("say", args, result, err);
    } else if (name == "forepaw2_companion") {
      const std::string state = args.At("state").AsString();
      if (state.empty()) err = "missing argument: state";
      else ok = exec("companion", args, result, err);
    } else if (name == "forepaw2_coat") {
      const std::string coatId = args.At("id").AsString();
      if (coatId.empty()) err = "missing argument: id";
      else ok = exec("coat", args, result, err);
    } else if (name == "forepaw2_coats") {
      ok = exec("coats", args, result, err);
    } else if (name == "forepaw2_config") {
      ok = exec("config.set", args, result, err);
    } else if (name == "forepaw2_pause") {
      if (!args.Has("paused")) {
        err = "missing argument: paused";
      } else {
        ok = exec(args.At("paused").AsBool(true) ? "pause" : "resume", args, result, err);
      }
    } else {
      return McpError(id, -32602, "Unknown tool: " + name);
    }
    return RpcResult(id, ToolTextResult(ok, result, err));
  }
  return McpError(id, -32601, "Method not found: " + method);
}

int RunMcpStdioBridge() {
  _setmode(_fileno(stdin), _O_BINARY);
  _setmode(_fileno(stdout), _O_BINARY);
  OpExecutor offline = [](const std::string&, const Json&, Json&, std::string& err) {
    err = "Forepaw-2 is not running. Start Forepaw-2.exe first.";
    return false;
  };
  auto emit = [](const Json& resp) {
    if (resp.IsNull()) return;
    std::string out = resp.Dump();
    fwrite(out.data(), 1, out.size(), stdout);
    fputc('\n', stdout);
    fflush(stdout);
  };

  int port = DiscoverServerPort();
  bool appAlive = false;
  while (true) {
    // Supports both newline-delimited JSON and LSP-style Content-Length framing.
    std::string line;
    if (!std::getline(std::cin, line)) break;
    std::string trimmed = Trim(line);
    if (trimmed.empty()) continue;
    std::string message;
    if (ToLower(trimmed).rfind("content-length:", 0) == 0) {
      size_t len = static_cast<size_t>(strtoull(trimmed.c_str() + 15, nullptr, 10));
      if (len == 0 || len > 256u * 1024u) continue;
      std::string dummy;
      while (std::getline(std::cin, dummy)) {
        if (Trim(dummy).empty()) break;
      }
      message.resize(len);
      std::cin.read(&message[0], static_cast<std::streamsize>(len));
      if (std::cin.gcount() != static_cast<std::streamsize>(len)) break;
    } else {
      message = trimmed;
    }

    Json req;
    if (!Json::Parse(message, req)) {
      emit(McpError(Json(), -32700, "Parse error"));
      continue;
    }
    const bool expectReply = req.IsObject() ? req.Has("id") : req.IsArray();
    std::string out;
    bool delivered = false;

    if (!appAlive && port > 0) {
      HttpResult probe = HttpLocalRequest(port, "GET", "/health");
      appAlive = probe.Ok();
    }
    if (appAlive && port > 0) {
      HttpResult r = HttpLocalRequest(port, "POST", "/mcp", message);
      if (r.error.empty() && r.status >= 200 && r.status < 300) {
        out = r.body;
        delivered = true;
      } else {
        appAlive = false;
      }
    }
    if (!delivered) {
      Json resp = McpHandle(req, offline);
      if (!expectReply) continue;
      out = resp.IsNull() ? McpError(req.At("id"), -32000, "Forepaw-2 is not running. Start Forepaw-2.exe first.").Dump()
                          : resp.Dump();
    }
    if (!expectReply) continue;  // notifications / ACK-only replies produce no stdio output
    if (!out.empty() && out != "{}") {
      fwrite(out.data(), 1, out.size(), stdout);
      fputc('\n', stdout);
      fflush(stdout);
    }
  }
  return 0;
}

}  // namespace fp