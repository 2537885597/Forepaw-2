#pragma once

#include <string>

namespace fp {

enum class SoundKind { Meow = 0, Purr, Bell };

// Generates tiny synthesized WAV files (meow / purr / bell) into `dir` when missing.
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