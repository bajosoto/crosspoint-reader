#pragma once

#include <Epub/FocusReading.h>
#include <I18n.h>

#include <cstdint>
#include <iterator>

// Menu order. CrossPointSettings::focusReadingEnabled stores an index into both arrays; index 1 is
// also what the older on/off setting saved as "on".
inline constexpr StrId FOCUS_READING_IDS[] = {StrId::STR_STATE_OFF, StrId::STR_FOCUS_LETTER_PAIRS,
                                              StrId::STR_FOCUS_SYLLABLES, StrId::STR_FOCUS_FIRST_SYLLABLE};
inline constexpr FocusReading FOCUS_READING_MODES[] = {FocusReading::Off, FocusReading::LetterPairs,
                                                       FocusReading::Syllables, FocusReading::FirstSyllable};
static_assert(std::size(FOCUS_READING_IDS) == std::size(FOCUS_READING_MODES));

inline constexpr uint8_t focusReadingIndex(const uint8_t setting) {
  return setting < std::size(FOCUS_READING_MODES) ? setting : 0;
}
