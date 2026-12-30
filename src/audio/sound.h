#pragma once

#include <string>

namespace fp {

// "Bell" is the legacy name of the left-click paw-pad sound (kept for
// API/plugin compatibility); "BellRight" is the slightly deeper right-click
// variant. Both default WAVs are soft, muffled "puji" paw-pad taps.
enum class SoundKind { Meow = 0, Purr, Bell, BellRight };

// Ensures the default WAV files (meow / purr / bell / bell_right) exist in `dir`.
// - purr.wav is extracted from the embedded real-cat purr recording (RCDATA 104);
//   if the resource is unavailable (e.g. unit-test binary), a synth fallback is written.
// - Legacy auto-generated defaults from earlier Forepaw-2 releases (v1.0.0 bell /
//   purr / meow and the v1.0.0+ "pa-pa" bell) are recognised by size and updated;
//   any user-customised file (different size) is preserved.
void EnsureDefaultSounds(const std::string& dir);

// Resolves the wav to play for a sound kind (user-provided file in <data>/sounds wins).
std::string SoundPathFor(SoundKind kind, const std::string& soundDir);

// Plays optional UI sounds asynchronously. Sound is off by default (config.sounds).
class SoundPlayer {
 public:
  void Init(const std::string& soundDir);
  void Play(SoundKind kind, bool enabled);
  void Stop();

 private:
  std::string dir_;
};

}  // namespace fp