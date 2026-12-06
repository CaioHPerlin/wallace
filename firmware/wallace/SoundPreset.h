#pragma once

#include <stdint.h>
#include <string.h>

// Tone patterns for a passive buzzer. The values match the API's `sound` field.
enum class Sound : uint8_t { Beep = 0, Siren = 1, Chime = 2, TwoTone = 3 };
constexpr uint8_t SoundCount = 4;

constexpr const char* SoundNames[SoundCount] = {"beep", "siren", "chime", "two_tone"};

inline bool parseSound(const char* name, Sound& sound) {
  for (uint8_t i = 0; i < SoundCount; ++i) {
    if (strcmp(name, SoundNames[i]) == 0) {
      sound = static_cast<Sound>(i);
      return true;
    }
  }
  return false;
}

inline const char* soundName(Sound sound) {
  const auto index = static_cast<uint8_t>(sound);
  return index < SoundCount ? SoundNames[index] : SoundNames[0];
}

// Returns the frequency in Hz `elapsedMs` after an alert starts, or 0 for silence.
// Every pattern repeats each second so a continuous alarm keeps sounding. The
// frequencies stay near the 2–3 kHz resonance of 12 mm buzzers, where they are loudest.
inline uint16_t soundFrequency(Sound sound, int64_t elapsedMs) {
  if (elapsedMs < 0) {
    return 0;
  }
  const auto t = static_cast<uint16_t>(elapsedMs % 1000);
  switch (sound) {
    case Sound::Siren:
      return t < 500 ? 1200 + t * 14 / 5 : 2600 - (t - 500) * 14 / 5;
    case Sound::Chime:
      return t < 200 ? 2637 : t < 450 ? 2093 : 0;
    case Sound::TwoTone:
      return t % 500 < 250 ? 2600 : 1800;
    case Sound::Beep:
    default:
      return t % 400 < 200 ? 2700 : 0;
  }
}
