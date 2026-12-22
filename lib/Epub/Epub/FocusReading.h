#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

// Where Focus Reading ends the emphasized start of a word. Values are stored in section caches
// and clipping signatures. Do not reuse 1: official builds store it for a different split.
enum class FocusReading : uint8_t {
  Off = 0,
  LetterPairs = 2,    // about 45% of the word, never inside a double letter or an English letter team
  Syllables = 3,      // the syllable break nearest to 45%
  FirstSyllable = 4,  // the first syllable break
};

// Flag stored in the same byte as the mode: the most common English words get no emphasis.
inline constexpr uint8_t FOCUS_READING_SKIP_COMMON = 0x80;

constexpr FocusReading skippingCommonWords(const FocusReading mode) {
  if (mode == FocusReading::Off) return mode;
  return static_cast<FocusReading>(static_cast<uint8_t>(mode) | FOCUS_READING_SKIP_COMMON);
}

// The emphasized prefix is copied into fixed buffers, so it never exceeds this.
inline constexpr size_t FOCUS_READING_MAX_CODEPOINTS = 9;

// Bytes at the start of `word` to emphasize. `word` holds letters and apostrophes only.
// Syllables come from the hyphenation patterns of the book's language; a word without a break
// is split as in LetterPairs. 0 means no emphasis.
size_t focusReadingPrefixBytes(std::string_view word, FocusReading mode);
