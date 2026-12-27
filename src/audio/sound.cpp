#include "audio/sound.h"

#include <windows.h>
#include <mmsystem.h>

#include <cmath>
#include <cstdint>
#include <vector>

#include "core/common.h"

namespace fp {

namespace {

constexpr int kRate = 22050;

void WriteWav(const std::string& path, const std::vector<float>& samples) {
  const int n = static_cast<int>(samples.size());
  const uint32_t dataSize = static_cast<uint32_t>(n * 2);
  std::string out;
  out.reserve(44 + dataSize);
  auto u32 = [&](uint32_t v) {
    out.push_back(static_cast<char>(v & 0xFF));
    out.push_back(static_cast<char>((v >> 8) & 0xFF));
    out.push_back(static_cast<char>((v >> 16) & 0xFF));
    out.push_back(static_cast<char>((v >> 24) & 0xFF));
  };
  auto u16 = [&](uint16_t v) {
    out.push_back(static_cast<char>(v & 0xFF));
    out.push_back(static_cast<char>((v >> 8) & 0xFF));
  };
  out += "RIFF";
  u32(36 + dataSize);
  out += "WAVE";
  out += "fmt ";
  u32(16);
  u16(1);  // PCM
  u16(1);  // mono
  u32(kRate);
  u32(kRate * 2);
  u16(2);
  u16(16);
  out += "data";
  u32(dataSize);
  for (float s : samples) {
    float v = s;
    if (v > 1.0f) v = 1.0f;
    if (v < -1.0f) v = -1.0f;
    int16_t pcm = static_cast<int16_t>(v * 32767.0f);
    out.push_back(static_cast<char>(pcm & 0xFF));
    out.push_back(static_cast<char>((static_cast<uint16_t>(pcm) >> 8) & 0xFF));
  }
  WriteFileBytes(path, out);
}

std::vector<float> SynthMeow() {
  const float dur = 0.52f;
  const int n = static_cast<int>(dur * kRate);
  std::vector<float> s(static_cast<size_t>(n));
  double phase = 0.0;
  uint32_t noise = 0x13579BDFu;
  for (int i = 0; i < n; ++i) {
    float t = static_cast<float>(i) / kRate;
    float u = t / dur;
    float f = 520.0f + 380.0f * sinf(u * 3.14159f) - 180.0f * u;
    f *= 1.0f + 0.025f * sinf(t * 2.0f * 3.14159f * 9.0f);
    phase += f / kRate;
    float w = sinf(static_cast<float>(phase) * 6.2831853f);
    w += 0.42f * sinf(static_cast<float>(phase) * 12.5663706f);
    w += 0.20f * sinf(static_cast<float>(phase) * 18.8495559f);
    w += 0.08f * sinf(static_cast<float>(phase) * 25.1327412f);
    float env = std::fmin(1.0f, u / 0.07f) * (1.0f - 0.15f * u);
    if (u > 0.68f) {
      float r = (u - 0.68f) / 0.32f;
      env *= 1.0f - r * r;
    }
    noise ^= noise << 13;
    noise ^= noise >> 17;
    noise ^= noise << 5;
    float nz = (static_cast<float>(noise & 0xFFFF) / 32768.0f - 1.0f) * 0.03f * (1.0f - u);
    s[static_cast<size_t>(i)] = (w * 0.24f + nz) * env;
  }
  return s;
}

std::vector<float> SynthPurr() {
  const float dur = 1.05f;
  const int n = static_cast<int>(dur * kRate);
  std::vector<float> s(static_cast<size_t>(n));
  uint32_t noise = 0x2468ACE1u;
  for (int i = 0; i < n; ++i) {
    float t = static_cast<float>(i) / kRate;
    float pulse = 0.5f + 0.5f * sinf(t * 6.2831853f * 26.0f);
    pulse = pulse * pulse * pulse;
    noise ^= noise << 13;
    noise ^= noise >> 17;
    noise ^= noise << 5;
    float nz = static_cast<float>(noise & 0xFFFF) / 32768.0f - 1.0f;
    float w = 0.55f * sinf(t * 6.2831853f * 72.0f) + 0.28f * sinf(t * 6.2831853f * 144.0f) + 0.18f * nz;
    float env = std::fmin(1.0f, t / 0.08f) * std::fmin(1.0f, (dur - t) / 0.16f);
    s[static_cast<size_t>(i)] = w * pulse * env * 0.42f;
  }
  return s;
}

std::vector<float> SynthBell() {
  const float dur = 0.62f;
  const int n = static_cast<int>(dur * kRate);
  std::vector<float> s(static_cast<size_t>(n));
  for (int i = 0; i < n; ++i) {
    float t = static_cast<float>(i) / kRate;
    float w = sinf(t * 6.2831853f * 2093.0f) * expf(-6.5f * t);
    w += 0.45f * sinf(t * 6.2831853f * 3136.0f) * expf(-8.5f * t);
    w += 0.22f * sinf(t * 6.2831853f * 4186.0f) * expf(-11.0f * t);
    float env = std::fmin(1.0f, t / 0.004f);
    s[static_cast<size_t>(i)] = w * env * 0.26f;
  }
  return s;
}

}  // namespace

void EnsureDefaultSounds(const std::string& dir) {
  EnsureDir(dir);
  struct Item {
    const char* name;
    std::vector<float> (*fn)();
  };
  const Item items[] = {{"meow.wav", &SynthMeow}, {"purr.wav", &SynthPurr}, {"bell.wav", &SynthBell}};
  for (const auto& it : items) {
    std::string path = JoinPath(dir, it.name);
    if (!FileExists(path)) WriteWav(path, it.fn());
  }
}

std::string SoundPathFor(SoundKind kind, const std::string& soundDir) {
  const char* name = kind == SoundKind::Meow ? "meow.wav" : (kind == SoundKind::Purr ? "purr.wav" : "bell.wav");
  std::string p = JoinPath(soundDir, name);
  return FileExists(p) ? p : std::string();
}

void SoundPlayer::Init(const std::string& soundDir) {
  dir_ = soundDir;
  EnsureDefaultSounds(dir_);
}

void SoundPlayer::Play(SoundKind kind, bool enabled) {
  if (!enabled) return;
  std::string path = SoundPathFor(kind, dir_);
  if (path.empty()) return;
  PlaySoundW(Widen(path).c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
}

void SoundPlayer::Stop() { PlaySoundW(nullptr, nullptr, 0); }

}  // namespace fp