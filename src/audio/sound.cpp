#include "audio/sound.h"

#include <windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "core/common.h"
#include "resource.h"

namespace fp {

namespace {

constexpr int kRate = 22050;
constexpr double kPi = 3.14159265358979323846;

// Chamberlin state-variable filter (band-pass output in `band`).
struct Svf {
  double low = 0.0, band = 0.0;
  void Step(double x, double f, double q) {
    low += f * band;
    const double high = x - low - q * band;
    band += f * high;
  }
};

double Clamp01(double v) { return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v); }

// Scales `samples` so the absolute peak equals `peak`.
void Normalize(std::vector<float>& samples, float peak) {
  float maxAbs = 0.0f;
  for (float v : samples) maxAbs = std::max(maxAbs, std::fabs(v));
  if (maxAbs < 1e-6f) return;
  const float g = peak / maxAbs;
  for (float& v : samples) v *= g;
}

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

// Cute synthesized "mew": soft glottal-ish harmonics through two sweeping
// formants (m -> e -> o -> w), a little breath noise, no shrill top end.
std::vector<float> SynthMeow() {
  const float dur = 0.58f;
  const int n = static_cast<int>(dur * kRate);
  std::vector<float> s(static_cast<size_t>(n));
  double phase = 0.0;
  uint32_t noise = 0x13579BDFu;
  Svf f1, f2;
  for (int i = 0; i < n; ++i) {
    const float t = static_cast<float>(i) / kRate;
    const float u = t / dur;
    // Rise quickly to a rounded peak, then relax into a soft "w".
    const float arc = sinf(static_cast<float>(kPi) * powf(u, 0.82f));
    float f0 = 545.0f + 430.0f * arc - 120.0f * u;
    f0 *= 1.0f + 0.012f * sinf(t * 2.0f * 3.14159265f * 5.4f);
    phase += f0 / kRate;
    const double ph = phase * 2.0 * kPi;
    // Gentle harmonic roll-off instead of a buzzy sawtooth.
    const double src = std::sin(ph) + 0.34 * std::sin(2.0 * ph) + 0.15 * std::sin(3.0 * ph) + 0.06 * std::sin(4.0 * ph);
    const float f1Hz = 620.0f + 330.0f * sinf(static_cast<float>(kPi) * std::min(1.0f, u * 1.15f)) - 170.0f * u;
    const float f2Hz = 1750.0f - 850.0f * u + 250.0f * sinf(static_cast<float>(kPi) * u);
    f1.Step(src, 2.0 * std::sin(kPi * f1Hz / kRate), 1.0 / 5.0);
    f2.Step(src, 2.0 * std::sin(kPi * f2Hz / kRate), 1.0 / 6.0);
    // Nasal onset: closed mouth first, then open into the formants.
    float open = Clamp01(u / 0.16f);
    open = static_cast<float>(open * open * (3.0 - 2.0 * open));
    noise ^= noise << 13;
    noise ^= noise >> 17;
    noise ^= noise << 5;
    const float nz = (static_cast<float>(noise & 0xFFFF) / 32768.0f - 1.0f) * 0.02f * (1.0f - 0.5f * u);
    float w = static_cast<float>(0.34 * src * (0.35 + 0.25 * (1.0 - open)) + open * (0.42 * f1.band + 0.14 * f2.band)) + nz;
    float env = std::min(1.0f, t / 0.045f);
    if (u > 0.72f) {
      const float r = (u - 0.72f) / 0.28f;
      env *= std::max(0.0f, 1.0f - r * r);
    }
    s[static_cast<size_t>(i)] = w * env;
  }
  Normalize(s, 0.48f);
  return s;
}

// Soft double paw pat ("pa-pa"): a round, low-mid pad thump plus a breathy
// band-limited "puff" for each tap. Nothing above ~4 kHz, nothing shrill.
std::vector<float> SynthPat() {
  const float dur = 0.27f;
  const int n = static_cast<int>(dur * kRate);
  std::vector<float> s(static_cast<size_t>(n), 0.0f);
  struct Hit {
    float at, pitch, amp, noiseAmp;
  };
  // Two taps ~0.11 s apart; the second is a touch softer and lower.
  const Hit hits[] = {{0.004f, 196.0f, 1.0f, 0.9f}, {0.112f, 182.0f, 0.80f, 0.70f}};
  uint32_t rng = 0x51ED270Bu;
  const float lpA = 1.0f - expf(-2.0f * 3.14159265f * 1300.0f / kRate);
  const float lowA = 1.0f - expf(-2.0f * 3.14159265f * 190.0f / kRate);
  for (const auto& h : hits) {
    const int start = static_cast<int>(h.at * kRate);
    double phase = 0.0;
    float lp1 = 0.0f, lp2 = 0.0f, low = 0.0f;
    for (int i = start; i < n; ++i) {
      const float t = static_cast<float>(i - start) / kRate;
      // Soft pad: pitch glides from ~196 Hz down to 118 Hz, like a felt pad landing.
      const float pitch = 118.0f + (h.pitch - 118.0f) * expf(-t / 0.032f);
      phase += pitch / kRate;
      const float attack = 1.0f - expf(-t / 0.004f);
      const float thump = sinf(static_cast<float>(phase) * 6.2831853f) * attack * expf(-t / 0.042f);
      // Airy paw puff: noise band-limited to roughly 190 Hz .. 1.3 kHz.
      rng ^= rng << 13;
      rng ^= rng >> 17;
      rng ^= rng << 5;
      const float nz = static_cast<float>(rng & 0xFFFF) / 32768.0f - 1.0f;
      lp1 += lpA * (nz - lp1);
      lp2 += lpA * (lp1 - lp2);
      low += lowA * (lp2 - low);
      const float puff = lp2 - low;
      const float puffEnv = attack * (0.55f * expf(-t / 0.028f) + 0.45f * expf(-t / 0.011f));
      s[static_cast<size_t>(i)] += h.amp * (0.62f * thump + 0.38f * h.noiseAmp * puffEnv * puff);
    }
  }
  // Gently round off the top end and tame the final tail so both taps stay soft.
  const float smooth = 1.0f - expf(-2.0f * 3.14159265f * 4200.0f / kRate);
  float z = 0.0f;
  for (int i = 0; i < n; ++i) {
    z += smooth * (s[static_cast<size_t>(i)] - z);
    const float t = static_cast<float>(i) / kRate;
    const float tail = std::min(1.0f, (dur - t) / 0.05f);
    s[static_cast<size_t>(i)] = z * tail;
  }
  Normalize(s, 0.58f);
  return s;
}

// Fallback purr for builds without the embedded recording (unit-test binary
// only; the real app always ships resources/sounds/purr.wav as RCDATA 104).
// A warm pulsed air column: 25 Hz soft pulses through low resonances + breath.
std::vector<float> SynthPurrFallback() {
  const float dur = 1.20f;
  const int n = static_cast<int>(dur * kRate);
  std::vector<float> s(static_cast<size_t>(n));
  uint32_t noise = 0x2468ACE1u;
  Svf r1, r2, r3;
  double pulsePhase = 0.0;
  const float f1 = 2.0 * std::sin(kPi * 260.0 / kRate);
  const float f2 = 2.0 * std::sin(kPi * 520.0 / kRate);
  const float f3 = 2.0 * std::sin(kPi * 950.0 / kRate);
  for (int i = 0; i < n; ++i) {
    const float t = static_cast<float>(i) / kRate;
    // 25 Hz pulse train with a slow, natural breath wobble (~1.4 Hz).
    const float pr = 25.0f + 0.5f * sinf(t * 6.2831853f * 1.4f);
    pulsePhase += pr / kRate;
    const double pulse = std::pow(0.5 - 0.5 * std::cos(pulsePhase * 2.0 * kPi), 2.2);
    noise ^= noise << 13;
    noise ^= noise >> 17;
    noise ^= noise << 5;
    const double nz = (static_cast<double>(noise & 0xFFFF) / 32768.0 - 1.0) * (0.35 + 0.65 * pulse);
    r1.Step(nz, f1, 0.42);
    r2.Step(nz, f2, 0.36);
    r3.Step(nz, f3, 0.45);
    const double breath = 0.75 + 0.25 * std::sin(t * 6.2831853 * 1.4 - 0.6);
    const double env = std::min(1.0, t / 0.09) * std::min(1.0, (dur - t) / 0.16);
    s[static_cast<size_t>(i)] = static_cast<float>((0.62 * r1.band + 0.52 * r2.band + 0.16 * r3.band) * breath * env);
  }
  Normalize(s, 0.42f);
  return s;
}

// The real purr recording (resources/sounds/purr.wav -> RCDATA 104).
std::string EmbeddedPurrWav() {
  HMODULE mod = GetModuleHandleW(nullptr);
  HRSRC res = FindResourceW(mod, MAKEINTRESOURCEW(IDR_SOUND_PURR), MAKEINTRESOURCEW(10));  // 10 = RT_RCDATA
  if (!res) return std::string();
  const DWORD size = SizeofResource(mod, res);
  HGLOBAL handle = LoadResource(mod, res);
  const void* data = handle ? LockResource(handle) : nullptr;
  if (!data || size <= 44) return std::string();
  return std::string(static_cast<const char*>(data), size);
}

// Sizes of the WAV files auto-generated by Forepaw-2 v1.0.0 (the "tractor purr"
// and shrill bell). Files matching these are replaced on upgrade; anything else
// is treated as a user-customised sound and kept.
bool IsLegacyDefault(const char* name, size_t size) {
  auto matches = [size](size_t expected) { return size + 16 >= expected && size <= expected + 16; };
  if (std::strcmp(name, "meow.wav") == 0) return matches(22976);
  if (std::strcmp(name, "purr.wav") == 0) return matches(46348);
  if (std::strcmp(name, "bell.wav") == 0) return matches(27386);
  return false;
}

bool NeedsWrite(const std::string& path, const char* name) {
  if (!FileExists(path)) return true;
  std::string existing;
  if (!ReadFileBytes(path, existing) || existing.empty()) return true;
  return IsLegacyDefault(name, existing.size());
}

}  // namespace

void EnsureDefaultSounds(const std::string& dir) {
  EnsureDir(dir);
  const std::string meowPath = JoinPath(dir, "meow.wav");
  const std::string purrPath = JoinPath(dir, "purr.wav");
  const std::string patPath = JoinPath(dir, "bell.wav");
  if (NeedsWrite(meowPath, "meow.wav")) WriteWav(meowPath, SynthMeow());
  if (NeedsWrite(patPath, "bell.wav")) WriteWav(patPath, SynthPat());
  if (NeedsWrite(purrPath, "purr.wav")) {
    const std::string real = EmbeddedPurrWav();
    if (!real.empty()) {
      WriteFileBytes(purrPath, real);
    } else {
      WriteWav(purrPath, SynthPurrFallback());
    }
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