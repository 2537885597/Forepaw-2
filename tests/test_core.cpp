// Forepaw-2 unit tests (no GUI): core helpers, JSON, config, zip safety, sounds, plugins, MCP.
// Build & run: pwsh -File build.ps1 -Test

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "audio/sound.h"
#include "core/common.h"
#include "core/config.h"
#include "core/json.h"
#include "core/zip.h"
#include "ext/mcp.h"
#include "ext/plugins.h"

using namespace fp;

static int g_failed = 0;
static int g_passed = 0;

#define CHECK(cond)                                                               \
  do {                                                                            \
    if (cond) {                                                                   \
      ++g_passed;                                                                 \
    } else {                                                                      \
      ++g_failed;                                                                 \
      std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);               \
    }                                                                             \
  } while (0)

#define CHECK_EQ(a, b)                                                            \
  do {                                                                            \
    auto _va = (a);                                                               \
    auto _vb = (b);                                                               \
    if (_va == _vb) {                                                             \
      ++g_passed;                                                                 \
    } else {                                                                      \
      ++g_failed;                                                                 \
      std::printf("  FAIL %s:%d  %s == %s\n", __FILE__, __LINE__, #a, #b);        \
    }                                                                             \
  } while (0)

static std::string TempDir() {
  wchar_t buf[MAX_PATH];
  GetTempPathW(MAX_PATH, buf);
  std::string dir = JoinPath(Narrow(buf), Format("forepaw2_tests_%lu", static_cast<unsigned long>(GetCurrentProcessId())));
  RemoveTree(dir);
  EnsureDir(dir);
  return dir;
}

static void TestStrings() {
  std::printf("[strings & paths]\n");
  CHECK_EQ(Trim("  hi \t\n"), std::string("hi"));
  CHECK_EQ(ToLower("FoRePaW-2"), std::string("forepaw-2"));
  auto parts = Split("a,b,,c", ',');
  CHECK_EQ(parts.size(), static_cast<size_t>(4));
  CHECK_EQ(Join({"x", "y", "z"}, "-"), std::string("x-y-z"));
  CHECK_EQ(ReplaceAll("a-b-b", "b", "c"), std::string("a-c-c"));
  CHECK(StartsWith("Forepaw-2.exe", "Forepaw-2"));
  CHECK(EndsWith("plugin.json", ".json"));
  CHECK(IsSafeId("focus-buddy"));
  CHECK(IsSafeId("buddy_2_x"));
  CHECK(!IsSafeId(""));
  CHECK(!IsSafeId("../evil"));
  CHECK(!IsSafeId("a b"));
  CHECK(!IsSafeId("a/b"));
  CHECK(IsPathInside("C:\\data\\plugins", "C:\\data\\plugins\\a\\b"));
  CHECK(!IsPathInside("C:\\data\\plugins", "C:\\data\\plugins\\..\\x"));
  CHECK(!IsPathInside("C:\\data\\plugins", "C:\\data\\plugins2\\a"));
  CHECK_EQ(Widen("前前"), std::wstring(L"前前"));
  CHECK_EQ(Narrow(L"Forepaw-2 前前"), std::string("Forepaw-2 前前"));
  CHECK_EQ(std::string(kAppName), std::string("Forepaw-2"));
  CHECK_EQ(kDefaultPort, 27601);
}

static void TestJson() {
  std::printf("[json]\n");
  Json j;
  std::string err;
  CHECK(Json::Parse("{\"a\":1,\"b\":[true,null,\"x\\\"y\"],\"c\":{\"d\":-2.5}}", j, &err));
  CHECK(j.IsObject());
  CHECK(j.Has("a"));
  CHECK_EQ(j.At("a").AsInt(), 1);
  CHECK_EQ(j.At("b").Size(), static_cast<size_t>(3));
  CHECK_EQ(j.At("b").At(0).AsBool(), true);
  CHECK(j.At("b").At(1).IsNull());
  CHECK_EQ(j.At("b").At(2).AsString(), std::string("x\"y"));
  CHECK_EQ(j.At("c").At("d").AsDouble(), -2.5);
  CHECK_EQ(j.At("missing").AsString("fallback"), std::string("fallback"));

  Json bad;
  CHECK(!Json::Parse("{oops", bad, &err));
  CHECK(!err.empty());

  Json out = Json::MakeObject();
  out.Set("name", "前前");
  out.Set("n", 42);
  out.Set("ok", true);
  out.Set("pi", 3.25);
  Json arr = Json::MakeArray();
  arr.Push("a");
  arr.Push(2);
  out.Set("arr", arr);
  Json back;
  CHECK(Json::Parse(out.Dump(), back, &err));
  CHECK_EQ(back.At("name").AsString(), std::string("前前"));
  CHECK_EQ(back.At("n").AsInt(), 42);
  CHECK(back.At("ok").AsBool());
  CHECK_EQ(back.At("pi").AsDouble(), 3.25);
  CHECK_EQ(back.At("arr").Size(), static_cast<size_t>(2));
}

static void TestConfig() {
  std::printf("[config]\n");
  Config def;
  CHECK_EQ(def.coat, std::string("black"));
  CHECK_EQ(def.size, std::string("m"));
  CHECK(def.replaceCursor);
  CHECK(def.fullscreenRestore);
  CHECK(!def.sounds);
  CHECK(!def.autostart);
  CHECK_EQ(def.sleepAfterSec, 4);

  CHECK_EQ(NormalizeCoat("BLACK"), std::string("black"));
  CHECK_EQ(NormalizeCoat(" Orange "), std::string("orange"));
  CHECK_EQ(NormalizeCoat("calico"), std::string("black"));
  CHECK_EQ(NormalizeSize("S"), std::string("s"));
  CHECK_EQ(NormalizeSize("XL"), std::string("xl"));
  CHECK_EQ(NormalizeSize("weird"), std::string("m"));
  CHECK_EQ(SizePxFor("s"), 55);
  CHECK_EQ(SizePxFor("m"), 78);
  CHECK_EQ(SizePxFor("l"), 116);
  CHECK_EQ(SizePxFor("xl"), 150);

  Json partial;
  std::string err;
  CHECK(Json::Parse("{\"coat\":\"orange\",\"size\":\"l\",\"sounds\":true,\"sleepAfterSec\":5}", partial, &err));
  Config c = Config::FromJson(partial);
  CHECK_EQ(c.coat, std::string("orange"));
  CHECK_EQ(c.size, std::string("l"));
  CHECK(c.sounds);
  CHECK_EQ(c.sleepAfterSec, 5);
  CHECK(c.replaceCursor);  // untouched defaults survive

  Json full;
  CHECK(Json::Parse(c.ToJson().Dump(), full, &err));
  CHECK_EQ(full.At("coat").AsString(), std::string("orange"));
  CHECK_EQ(full.At("size").AsString(), std::string("l"));
  CHECK_EQ(full.At("sleepAfterSec").AsInt(), 5);

  const std::string dir = TempDir();
  const std::string path = JoinPath(dir, "config.json");
  CHECK(SaveConfig(path, c));
  Config loaded = LoadConfig(path);
  CHECK_EQ(loaded.coat, std::string("orange"));
  CHECK_EQ(loaded.size, std::string("l"));
  CHECK(loaded.sounds);
  CHECK_EQ(loaded.sleepAfterSec, 5);
  Config missing = LoadConfig(JoinPath(dir, "nope.json"));
  CHECK_EQ(missing.coat, std::string("black"));
  CHECK_EQ(missing.size, std::string("m"));
  RemoveTree(dir);
}

// --- tiny stored-zip writer used to exercise ZipExtract -----------------------
static void Z16(std::string& s, uint16_t v) {
  s.push_back(static_cast<char>(v & 0xFF));
  s.push_back(static_cast<char>((v >> 8) & 0xFF));
}
static void Z32(std::string& s, uint32_t v) {
  s.push_back(static_cast<char>(v & 0xFF));
  s.push_back(static_cast<char>((v >> 8) & 0xFF));
  s.push_back(static_cast<char>((v >> 16) & 0xFF));
  s.push_back(static_cast<char>((v >> 24) & 0xFF));
}
static std::string MakeStoredZip(const std::vector<std::pair<std::string, std::string>>& entries) {
  std::string zip, cd;
  for (const auto& e : entries) {
    const uint32_t off = static_cast<uint32_t>(zip.size());
    Z32(zip, 0x04034b50u); Z16(zip, 20); Z16(zip, 0); Z16(zip, 0); Z16(zip, 0); Z16(zip, 0);
    Z32(zip, 0); Z32(zip, static_cast<uint32_t>(e.second.size())); Z32(zip, static_cast<uint32_t>(e.second.size()));
    Z16(zip, static_cast<uint16_t>(e.first.size())); Z16(zip, 0);
    zip += e.first; zip += e.second;
    Z32(cd, 0x02014b50u); Z16(cd, 20); Z16(cd, 20); Z16(cd, 0); Z16(cd, 0); Z16(cd, 0); Z16(cd, 0);
    Z32(cd, 0); Z32(cd, static_cast<uint32_t>(e.second.size())); Z32(cd, static_cast<uint32_t>(e.second.size()));
    Z16(cd, static_cast<uint16_t>(e.first.size())); Z16(cd, 0); Z16(cd, 0); Z16(cd, 0); Z16(cd, 0); Z32(cd, 0); Z32(cd, off);
    cd += e.first;
  }
  const uint32_t cdOff = static_cast<uint32_t>(zip.size());
  zip += cd;
  Z32(zip, 0x06054b50u); Z16(zip, 0); Z16(zip, 0);
  Z16(zip, static_cast<uint16_t>(entries.size())); Z16(zip, static_cast<uint16_t>(entries.size()));
  Z32(zip, static_cast<uint32_t>(cd.size())); Z32(zip, cdOff); Z16(zip, 0);
  return zip;
}

static void TestZip() {
  std::printf("[zip]\n");
  const std::string dir = TempDir();
  std::string err;
  const std::string zip = MakeStoredZip({{"a.txt", "hello forepaw-2"}, {"sub/b.txt", "second"}});
  CHECK(ZipExtract(zip, dir, err));
  std::string s;
  CHECK(ReadTextFile(JoinPath(dir, "a.txt"), s));
  CHECK_EQ(s, std::string("hello forepaw-2"));
  CHECK(ReadTextFile(JoinPath(dir, "sub") + "\\b.txt", s));
  CHECK_EQ(s, std::string("second"));

  // Path traversal must be rejected (whole archive fails, nothing escapes).
  const std::string evil = MakeStoredZip({{"../escape.txt", "bad"}});
  std::string err2;
  CHECK(!ZipExtract(evil, dir, err2));
  CHECK(err2.find("unsafe") != std::string::npos);
  CHECK(!FileExists(JoinPath(ParentDir(dir), "escape.txt")));

  // Absolute / drive paths are rejected too.
  const std::string evil2 = MakeStoredZip({{"C:/temp/abs.txt", "bad"}});
  std::string err3;
  CHECK(!ZipExtract(evil2, dir, err3));
  CHECK(!FileExists("C:\\temp\\abs.txt"));

  // Garbage input fails cleanly.
  std::string err4;
  CHECK(!ZipExtract("not a zip at all", dir, err4));
  RemoveTree(dir);
}

static void TestSound() {
  std::printf("[sound]\n");
  const std::string dir = TempDir();
  EnsureDefaultSounds(dir);
  const char* files[] = {"meow.wav", "purr.wav", "bell.wav", "bell_right.wav"};
  for (const char* f : files) {
    const std::string path = JoinPath(dir, f);
    CHECK(FileExists(path));
    std::string bytes;
    CHECK(ReadFileBytes(path, bytes));
    CHECK(bytes.size() > 1000);
    CHECK(bytes.size() > 4 && bytes.compare(0, 4, "RIFF") == 0);
    CHECK(bytes.size() > 12 && bytes.compare(8, 4, "WAVE") == 0);
  }
  // Soft paw-pad "puji" click: dull, low, gentle and smooth — no shrill chime.
  {
    auto analyse = [&](const char* name, double& seconds, double& peakNorm, double& zcr, double& roughness,
                       double& rebRatio) {
      std::string bell;
      CHECK(ReadFileBytes(JoinPath(dir, name), bell));
      const size_t dataBytes = bell.size() - 44;
      const size_t n = dataBytes / 2;
      seconds = n / 22050.0;
      std::vector<double> x(n);
      double peak = 0.0, sumSq = 0.0, diffAbs = 0.0, sumAbs = 0.0;
      int zc = 0;
      for (size_t i = 0; i < n; ++i) {
        const int16_t s = static_cast<int16_t>(static_cast<uint16_t>(static_cast<uint8_t>(bell[44 + i * 2])) |
                                               (static_cast<uint16_t>(static_cast<uint8_t>(bell[45 + i * 2])) << 8));
        x[i] = s / 32768.0;
        const double a = x[i] < 0 ? -x[i] : x[i];
        if (a > peak) peak = a;
        sumSq += x[i] * x[i];
        if (i) { if ((x[i] >= 0) != (x[i - 1] >= 0)) ++zc; const double d = x[i] - x[i - 1]; diffAbs += d < 0 ? -d : d; }
        sumAbs += a;
      }
      peakNorm = peak;
      zcr = zc / seconds;
      roughness = diffAbs / (sumAbs + 1e-9);  // mean slope per sample: a dull, smooth wave
      // Rebound swell: RMS around 70-120 ms should still be a noticeable fraction of the 0-50 ms press.
      auto rmsAt = [&](double a, double b) {
        size_t i0 = static_cast<size_t>(a * 22050.0), i1 = std::min(n, static_cast<size_t>(b * 22050.0));
        double e = 0.0;
        for (size_t i = i0; i < i1; ++i) e += x[i] * x[i];
        return std::sqrt(e / static_cast<double>(i1 - i0 + 1));
      };
      rebRatio = rmsAt(0.070, 0.125) / (rmsAt(0.0, 0.055) + 1e-9);
    };
    double lSec, lPeak, lZcr, lRough, lReb, rSec, rPeak, rZcr, rRough, rReb;
    analyse("bell.wav", lSec, lPeak, lZcr, lRough, lReb);
    analyse("bell_right.wav", rSec, rPeak, rZcr, rRough, rReb);
    CHECK(lSec > 0.23 && lSec < 0.25);          // left paw: 0.24 s soft puff
    CHECK(rSec > 0.25 && rSec < 0.27);          // right paw: slightly longer 0.26 s
    CHECK(lPeak < 0.50 && rPeak < 0.45);        // quiet, gentle taps (0.42 / 0.40 FS)
    CHECK(lZcr < 1000.0 && rZcr < 1000.0);      // low, muffled "puji", no high-pitched ring
    CHECK(lRough < 0.25 && rRough < 0.25);    // smooth, low-passed waveform: no crispy transient (old chime was >> 1)
    CHECK(lReb > 0.25 && rReb > 0.25);          // audible rebound swell after the press-in
    // Right-paw tap is measurably different and slightly deeper than left.
    CHECK(rSec > lSec);
    CHECK(lPeak > rPeak);
    std::string lb, rb;
    CHECK(ReadFileBytes(JoinPath(dir, "bell.wav"), lb));
    CHECK(ReadFileBytes(JoinPath(dir, "bell_right.wav"), rb));
    CHECK(lb != rb);
    CHECK(rZcr <= lZcr + 5.0);                  // right is at least as low/round as left
  }
  // Fallback purr (unit-test binary has no embedded recording) is still generated.
  {
    std::string purr;
    CHECK(ReadFileBytes(JoinPath(dir, "purr.wav"), purr));
    CHECK(purr.size() > 20000);
  }
  // Legacy v1.0.0 / v1.0.0+ auto-generated defaults (known sizes) are upgraded on next Init...
  {
    WriteFileBytes(JoinPath(dir, "bell.wav"), std::string(27386, '\0'));
    WriteFileBytes(JoinPath(dir, "purr.wav"), std::string(46348, '\0'));
    EnsureDefaultSounds(dir);
    std::string bell, purr;
    CHECK(ReadFileBytes(JoinPath(dir, "bell.wav"), bell));
    CHECK(ReadFileBytes(JoinPath(dir, "purr.wav"), purr));
    CHECK(bell.size() != 27386 && bell.compare(0, 4, "RIFF") == 0);
    CHECK(purr.size() != 46348 && purr.compare(0, 4, "RIFF") == 0);
    // ...including the previous 0.27 s "pa-pa" bell (11950 bytes) replaced by the new "puji" tap.
    WriteFileBytes(JoinPath(dir, "bell.wav"), std::string(11950, '\0'));
    EnsureDefaultSounds(dir);
    CHECK(ReadFileBytes(JoinPath(dir, "bell.wav"), bell));
    CHECK(bell.size() != 11950 && bell.compare(0, 4, "RIFF") == 0);
  }
  // ...but a user-customised file is never overwritten (both left and right paws).
  {
    const std::string custom = "MY_CUSTOM_SOUND_FILE";
    WriteFileBytes(JoinPath(dir, "meow.wav"), custom);
    WriteFileBytes(JoinPath(dir, "bell_right.wav"), custom);
    EnsureDefaultSounds(dir);
    std::string meow, bellRight;
    CHECK(ReadFileBytes(JoinPath(dir, "meow.wav"), meow));
    CHECK(ReadFileBytes(JoinPath(dir, "bell_right.wav"), bellRight));
    CHECK_EQ(meow, custom);
    CHECK_EQ(bellRight, custom);
  }
  CHECK_EQ(SoundPathFor(SoundKind::Meow, dir), JoinPath(dir, "meow.wav"));
  CHECK(EndsWith(SoundPathFor(SoundKind::Bell, dir), "bell.wav"));
  CHECK(EndsWith(SoundPathFor(SoundKind::BellRight, dir), "bell_right.wav"));
  RemoveTree(dir);
}

static void TestPlugins() {
  std::printf("[plugins]\n");
  const std::string dir = TempDir();
  const std::string p1 = JoinPath(dir, "focus-buddy");
  EnsureDir(p1);
  CHECK(WriteTextFile(JoinPath(p1, "plugin.json"),
                      "{\"id\":\"focus-buddy\",\"name\":\"Focus Buddy\",\"version\":\"1.0.0\","
                      "\"webhook\":\"http://127.0.0.1:18787/forepaw2\","
                      "\"rules\":[{\"on\":\"companion.done\",\"state\":\"done\",\"say\":\"搞定啦\",\"saySec\":2.0,\"sound\":\"bell\"},"
                      "{\"on\":\"click\",\"action\":\"roll\",\"actionSec\":0.5},"
                      "{\"on\":\"click\",\"action\":\"pause\"}]}"));
  // Plugin with non-loopback webhook: loads, but webhook ignored + warning.
  const std::string p2 = JoinPath(dir, "remote-hook");
  EnsureDir(p2);
  CHECK(WriteTextFile(JoinPath(p2, "plugin.json"),
                      "{\"id\":\"remote-hook\",\"webhook\":\"http://example.com/hook\",\"rules\":[{\"on\":\"meow\",\"say\":\"mew\"}]}"));
  // Invalid: folder/id mismatch.
  const std::string p3 = JoinPath(dir, "bad-id");
  EnsureDir(p3);
  CHECK(WriteTextFile(JoinPath(p3, "plugin.json"), "{\"id\":\"other\",\"rules\":[]}"));
  // Script declared but ignored in v1 (warning only).
  const std::string p4 = JoinPath(dir, "scripted");
  EnsureDir(p4);
  CHECK(WriteTextFile(JoinPath(p4, "plugin.json"), "{\"id\":\"scripted\",\"script\":\"main.js\",\"rules\":[{\"on\":\"wake\",\"say\":\"早\"}]}"));

  PluginManager pm;
  pm.Load(dir, false);
  CHECK_EQ(pm.Count(), static_cast<size_t>(3));
  CHECK_EQ(pm.EnabledCount(), static_cast<size_t>(3));
  CHECK(pm.HasWebhooks());
  CHECK(pm.warnings().size() >= 1);
  const PluginInfo* buddy = nullptr;
  for (const auto& p : pm.plugins()) {
    if (p.id == "focus-buddy") buddy = &p;
  }
  CHECK(buddy != nullptr);
  if (buddy) {
    // The third rule only had action "pause", which is not allowed for plugins, so that
    // rule is dropped (2 left).
    CHECK_EQ(buddy->rules.size(), static_cast<size_t>(2));
    CHECK_EQ(buddy->webhook, std::string("http://127.0.0.1:18787/forepaw2"));
  }

  auto doneFx = pm.Dispatch("companion.done", "done");
  CHECK_EQ(doneFx.size(), static_cast<size_t>(1));
  if (!doneFx.empty()) {
    CHECK_EQ(doneFx[0].say, std::string("搞定啦"));
    CHECK_EQ(doneFx[0].sound, std::string("bell"));
    CHECK_EQ(doneFx[0].pluginId, std::string("focus-buddy"));
  }
  CHECK(pm.Dispatch("companion.done", "working").empty());  // state filter
  auto clickFx = pm.Dispatch("click", "idle");
  size_t withAction = 0;
  for (const auto& e : clickFx) {
    if (!e.action.empty()) ++withAction;
  }
  CHECK_EQ(withAction, static_cast<size_t>(1));
  CHECK(pm.Dispatch("unknown.event", "idle").empty());

  Json j = pm.ToJson();
  CHECK(j.Has("ok"));
  CHECK_EQ(j.At("plugins").Size(), static_cast<size_t>(3));
  CHECK(j.At("plugins").IsArray());
  CHECK(j.At("warnings").Size() >= 1);

  // Disabled plugins don't dispatch.
  const std::string disabledDir = JoinPath(dir, "off");
  EnsureDir(disabledDir);
  CHECK(WriteTextFile(JoinPath(disabledDir, "plugin.json"),
                      "{\"id\":\"off\",\"enabled\":false,\"rules\":[{\"on\":\"click\",\"say\":\"x\"}]}"));
  pm.Load(dir, false);
  CHECK_EQ(pm.Count(), static_cast<size_t>(4));
  CHECK_EQ(pm.EnabledCount(), static_cast<size_t>(3));
  RemoveTree(dir);
}

static void TestMcp() {
  std::printf("[mcp]\n");
  int calls = 0;
  std::string lastOp;
  OpExecutor exec = [&](const std::string& op, const Json& args, Json& result, std::string& err) -> bool {
    ++calls;
    lastOp = op;
    if (op == "status") {
      result = Json::MakeObject();
      result.Set("ok", true);
      result.Set("name", "Forepaw-2");
      return true;
    }
    if (op == "say") {
      if (args.At("text").AsString().empty()) {
        err = "missing field: text";
        return false;
      }
      result = Json::MakeObject();
      result.Set("ok", true);
      result.Set("text", args.At("text").AsString());
      return true;
    }
    if (op == "coat") {
      result = Json::MakeObject();
      result.Set("ok", true);
      result.Set("coat", args.At("id").AsString());
      return true;
    }
    err = "unknown operation: " + op;
    return false;
  };

  std::string err;
  Json j;
  CHECK(Json::Parse("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":{\"protocolVersion\":\"2025-03-26\"}}", j, &err));
  Json r = McpHandle(j, exec);
  CHECK_EQ(r.At("jsonrpc").AsString(), std::string("2.0"));
  CHECK_EQ(r.At("id").AsInt(), 1);
  CHECK_EQ(r.At("result").At("protocolVersion").AsString(), std::string("2025-03-26"));
  CHECK(r.At("result").At("capabilities").Has("tools"));
  CHECK_EQ(r.At("result").At("serverInfo").At("name").AsString(), std::string("forepaw-2"));

  // Notification: no id -> null response.
  CHECK(Json::Parse("{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}", j, &err));
  CHECK(McpHandle(j, exec).IsNull());

  // tools/list -> 8 tools, all prefixed forepaw2_.
  CHECK(Json::Parse("{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/list\"}", j, &err));
  r = McpHandle(j, exec);
  CHECK_EQ(r.At("result").At("tools").Size(), static_cast<size_t>(8));
  if (r.At("result").At("tools").Size() >= 1) {
    const std::string first = r.At("result").At("tools").At(0).At("name").AsString();
    CHECK(StartsWith(first, "forepaw2_"));
  }

  // tools/call forepaw2_status -> ok.
  CHECK(Json::Parse("{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":\"forepaw2_status\",\"arguments\":{}}}", j, &err));
  r = McpHandle(j, exec);
  CHECK_EQ(r.At("id").AsInt(), 3);
  CHECK_EQ(lastOp, std::string("status"));
  CHECK(!r.At("result").At("isError").AsBool(true));
  CHECK(r.At("result").At("structuredContent").At("ok").AsBool());

  // tools/call forepaw2_say maps text -> say op.
  CHECK(Json::Parse("{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"tools/call\",\"params\":{\"name\":\"forepaw2_say\",\"arguments\":{\"text\":\"hello\"}}}", j, &err));
  r = McpHandle(j, exec);
  CHECK_EQ(lastOp, std::string("say"));
  CHECK(!r.At("result").At("isError").AsBool(true));
  CHECK_EQ(r.At("result").At("structuredContent").At("text").AsString(), std::string("hello"));

  // tools/call forepaw2_coat maps id -> coat op.
  CHECK(Json::Parse("{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"tools/call\",\"params\":{\"name\":\"forepaw2_coat\",\"arguments\":{\"id\":\"orange\"}}}", j, &err));
  r = McpHandle(j, exec);
  CHECK_EQ(lastOp, std::string("coat"));
  CHECK_EQ(r.At("result").At("structuredContent").At("coat").AsString(), std::string("orange"));

  // tools/call forepaw2_say without text -> rejected before hitting executor -> isError true.
  const int before = calls;
  CHECK(Json::Parse("{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"tools/call\",\"params\":{\"name\":\"forepaw2_say\",\"arguments\":{}}}", j, &err));
  r = McpHandle(j, exec);
  CHECK(r.At("result").At("isError").AsBool());
  CHECK_EQ(calls, before);

  // Unknown tool -> JSON-RPC error -32602.
  CHECK(Json::Parse("{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"tools/call\",\"params\":{\"name\":\"nope\",\"arguments\":{}}}", j, &err));
  r = McpHandle(j, exec);
  CHECK_EQ(r.At("error").At("code").AsInt(), -32602);

  // Unknown method -> -32601.
  CHECK(Json::Parse("{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"does/not/exist\"}", j, &err));
  r = McpHandle(j, exec);
  CHECK_EQ(r.At("error").At("code").AsInt(), -32601);

  // Malformed request object with an id -> -32600; without an id it is ignored (notification).
  CHECK(Json::Parse("{\"jsonrpc\":\"2.0\",\"id\":9}", j, &err));
  r = McpHandle(j, exec);
  CHECK_EQ(r.At("error").At("code").AsInt(), -32600);
  CHECK(Json::Parse("{\"jsonrpc\":\"2.0\"}", j, &err));
  CHECK(McpHandle(j, exec).IsNull());

  // ping
  CHECK(Json::Parse("{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"ping\"}", j, &err));
  r = McpHandle(j, exec);
  CHECK(r.At("result").IsObject());

  // Error helper shape.
  Json e = McpError(Json(), -32700, "Parse error");
  CHECK_EQ(e.At("error").At("code").AsInt(), -32700);
  CHECK(!e.Has("id") || e.At("id").IsNull());
  CHECK_EQ(calls, 3);  // status + say(hello) + coat(orange)
}

int main() {
  std::printf("Forepaw-2 unit tests\n");
  TestStrings();
  TestJson();
  TestConfig();
  TestZip();
  TestSound();
  TestPlugins();
  TestMcp();
  std::printf("\n%d passed, %d failed\n", g_passed, g_failed);
  return g_failed == 0 ? 0 : 1;
}