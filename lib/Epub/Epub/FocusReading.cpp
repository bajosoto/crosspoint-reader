#include "FocusReading.h"

#include <Utf8.h>

#include <algorithm>
#include <iterator>
#include <vector>

#include "hyphenation/HyphenationCommon.h"
#include "hyphenation/Hyphenator.h"

namespace {

constexpr size_t FOCUS_PERCENT = 45;

// English letters read as one sound. Longer entries come before their own prefixes.
constexpr std::string_view LETTER_TEAMS[] = {
    "tch", "dge", "sch", "sh", "ch", "th", "ph", "wh", "gh", "ck", "ng", "qu", "kn", "wr", "gn", "eau", "igh", "ee",
    "oo",  "ea",  "ai",  "ay", "oa", "ou", "ow", "oi", "oy", "au", "aw", "ei", "ey", "ie", "ue", "ui",  "ew"};

// The most frequent words of English fiction, about half of its text. Sorted for binary search.
constexpr std::string_view COMMON_WORDS[] = {
    "a", "about", "after", "again", "all", "an", "and", "are", "as", "at", "away", "back", "be", "because", "been",
    "before", "but", "by", "came", "can", "could", "did", "do", "down", "eyes", "for", "from", "get", "go", "had",
    "has", "have", "he", "her", "here", "him", "his", "how", "i", "if", "in", "into", "is", "it", "just", "know",
    "like", "little", "me", "more", "my", "never", "no", "not", "now", "of", "off", "on", "one", "only", "or",
    "other", "our", "out", "over", "said", "see", "she", "so", "some", "than", "that", "the", "their", "them",
    "then", "there", "they", "this", "through", "time", "to", "too", "two", "up", "very", "was", "way", "we",
    "well", "were", "what", "when", "where", "which", "who", "will", "with", "would", "you", "your"};
static_assert(std::is_sorted(std::begin(COMMON_WORDS), std::end(COMMON_WORDS)));
constexpr size_t MAX_COMMON_WORD_LETTERS = 7;
static_assert(std::all_of(std::begin(COMMON_WORDS), std::end(COMMON_WORDS),
                          [](const std::string_view word) { return word.size() <= MAX_COMMON_WORD_LETTERS; }));

using Letters = std::vector<CodepointInfo>;  // values are lowercase

bool startsWithAt(const Letters& letters, const size_t at, const std::string_view text) {
  if (at + text.size() > letters.size()) return false;
  for (size_t i = 0; i < text.size(); ++i) {
    if (letters[at + i].value != static_cast<unsigned char>(text[i])) return false;
  }
  return true;
}

// Number of letters, starting at `at`, that must stay in the same style.
size_t unitLength(const Letters& letters, const size_t at, const bool english) {
  if (at + 1 < letters.size() && letters[at].value == letters[at + 1].value) return 2;
  if (!english) return 1;
  for (const auto team : LETTER_TEAMS) {
    if (!startsWithAt(letters, at, team)) continue;
    // "nowhere": the w belongs to "wh", not to "ow".
    const size_t next = at + team.size();
    if (team.back() == 'w' && next < letters.size() && letters[next].value == 'h') continue;
    return team.size();
  }
  return 1;
}

bool isCommonWord(const Letters& letters) {
  if (letters.size() > MAX_COMMON_WORD_LETTERS || !Hyphenator::isPreferredLanguage("en")) return false;
  char word[MAX_COMMON_WORD_LETTERS];
  for (size_t i = 0; i < letters.size(); ++i) {
    if (letters[i].value > 0x7F) return false;
    word[i] = static_cast<char>(letters[i].value);
  }
  return std::binary_search(std::begin(COMMON_WORDS), std::end(COMMON_WORDS), std::string_view(word, letters.size()));
}

size_t distanceFromTarget(const size_t split, const size_t length) {
  const size_t a = split * 100;
  const size_t b = length * FOCUS_PERCENT;
  return a > b ? a - b : b - a;
}

size_t splitByLetterPairs(const Letters& letters, const size_t maxPrefix) {
  const size_t target = std::clamp<size_t>(letters.size() * FOCUS_PERCENT / 100, 1, maxPrefix);
  const bool english = Hyphenator::isPreferredLanguage("en");
  size_t split = 0;
  while (split < target) {
    const size_t next = split + unitLength(letters, split, english);
    if (next > maxPrefix) break;
    split = next;
  }
  return split;
}

// 0 when the word has no syllable break.
size_t splitBySyllable(const Letters& letters, const FocusReading mode, const size_t maxPrefix) {
  // Patterns reject apostrophes, so only the longer side counts: "mother" in "mother's",
  // "université" in "l'université".
  const auto apostrophe =
      std::find_if(letters.begin(), letters.end(), [](const CodepointInfo& c) { return isApostrophe(c.value); });
  const Letters* stem = &letters;
  Letters longerSide;
  size_t skipped = 0;
  if (apostrophe != letters.end()) {
    if (apostrophe - letters.begin() > letters.end() - (apostrophe + 1)) {
      longerSide.assign(letters.begin(), apostrophe);
    } else {
      longerSide.assign(apostrophe + 1, letters.end());
      skipped = apostrophe + 1 - letters.begin();
    }
    stem = &longerSide;
  }
  if (skipped >= maxPrefix) return 0;
  const size_t maxSplit = maxPrefix - skipped;

  const size_t length = stem->size();
  const auto breaks = Hyphenator::syllableBreakIndexes(*stem);
  size_t split = 0;
  for (const size_t candidate : breaks) {
    if (candidate > maxSplit) break;
    if (split != 0 && distanceFromTarget(candidate, length) > distanceFromTarget(split, length)) break;
    split = candidate;
    if (mode == FocusReading::FirstSyllable) break;
  }
  if (split == 0) return 0;

  // Syllables often end between double letters ("hap-pen"): move to the nearer side of the pair.
  // Three equal letters ("Schiff-fahrt") already keep a pair on one side.
  const auto sameLetter = [stem](const size_t a, const size_t b) { return (*stem)[a].value == (*stem)[b].value; };
  if (sameLetter(split - 1, split) && !sameLetter(split - 2, split) && !sameLetter(split, split + 1)) {
    const bool after =
        split < maxSplit && distanceFromTarget(split + 1, length) <= distanceFromTarget(split - 1, length);
    split = after ? split + 1 : split - 1;
  }
  return skipped + split;
}

}  // namespace

size_t focusReadingPrefixBytes(const std::string_view word, const FocusReading setting) {
  const bool skipCommon = (static_cast<uint8_t>(setting) & FOCUS_READING_SKIP_COMMON) != 0;
  const auto mode = static_cast<FocusReading>(static_cast<uint8_t>(setting) & ~FOCUS_READING_SKIP_COMMON);
  if (mode == FocusReading::Off || word.empty()) return 0;

  // Quotes around the word are not part of its length.
  const auto* const begin = reinterpret_cast<const unsigned char*>(word.data());
  const auto* const end = begin + word.size();
  Letters letters;
  letters.reserve(word.size());
  size_t leading = 0;
  for (const auto* ptr = begin; ptr < end;) {
    const size_t offset = ptr - begin;
    const uint32_t cp = utf8NextCodepoint(&ptr);
    if (letters.empty() && isApostrophe(cp)) {
      ++leading;
    } else {
      letters.push_back({utf8ToLower(cp), offset});
    }
  }
  size_t lettersEnd = word.size();
  while (!letters.empty() && isApostrophe(letters.back().value)) {
    lettersEnd = letters.back().byteOffset;
    letters.pop_back();
  }
  if (letters.empty() || leading >= FOCUS_READING_MAX_CODEPOINTS) return 0;
  if (skipCommon && isCommonWord(letters)) return 0;

  const size_t maxPrefix = FOCUS_READING_MAX_CODEPOINTS - leading;
  size_t split = 0;
  if (mode != FocusReading::LetterPairs) split = splitBySyllable(letters, mode, maxPrefix);
  if (split == 0) split = splitByLetterPairs(letters, maxPrefix);
  return split < letters.size() ? letters[split].byteOffset : lettersEnd;
}
