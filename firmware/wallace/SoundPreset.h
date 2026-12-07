#pragma once

#include <stdint.h>
#include <string.h>

// Tone patterns for a passive buzzer. The values match the API's `sound` field.
enum class Sound : uint8_t {
  Beep = 0,
  Siren = 1,
  Chime = 2,
  TwoTone = 3,
  Chirp = 4,
  AlarmClock = 5,
  SpaceCat = 6,
};
constexpr uint8_t SoundCount = 7;

constexpr const char* SoundNames[SoundCount] = {"beep",  "siren",       "chime",    "two_tone",
                                                "chirp", "alarm_clock", "space_cat"};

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

namespace sound_notes {
constexpr uint16_t C7 = 2093;
constexpr uint16_t D7 = 2349;
constexpr uint16_t E7 = 2637;
constexpr uint16_t G7 = 3136;
constexpr uint16_t A7 = 3520;
constexpr uint16_t Rest = 0;

// "Space Cat 8-bit": an original bouncy loop written for WallAce, 16 steps of 125 ms.
constexpr uint16_t SpaceCat[16] = {G7, E7, G7, A7, G7, E7, D7, C7,
                                   D7, E7, G7, E7, D7, C7, D7, Rest};
}  // namespace sound_notes

// Returns the frequency in Hz `elapsedMs` after an alert starts, or 0 for silence.
// Patterns loop so a continuous alarm keeps sounding. Frequencies stay between
// 2 and 3.5 kHz, around the resonance of 12 mm buzzers, where they are loudest.
inline uint16_t soundFrequency(Sound sound, int64_t elapsedMs) {
  using namespace sound_notes;
  if (elapsedMs < 0) {
    return 0;
  }
  const auto t = static_cast<uint32_t>(elapsedMs % 2000);
  const uint32_t s = t % 1000;
  switch (sound) {
    case Sound::Siren:
      return s < 500 ? 2000 + s * 3 : 3500 - (s - 500) * 3;
    case Sound::Chime:
      return s < 220 ? 3136 : s < 480 ? 2637 : 0;
    case Sound::TwoTone:
      return s % 500 < 250 ? 3136 : 2349;
    case Sound::Chirp:
      return s % 125 < 60 ? 2700 + (s % 125) * 15 : 0;
    case Sound::AlarmClock:
      return s < 560 && s % 140 < 80 ? 2900 : 0;
    case Sound::SpaceCat:
      return SpaceCat[t / 125];
    case Sound::Beep:
    default:
      return s % 400 < 200 ? 2700 : 0;
  }
}
