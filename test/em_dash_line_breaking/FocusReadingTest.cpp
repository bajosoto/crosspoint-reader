#include <Epub/FocusReading.h>
#include <Epub/ParsedText.h>
#include <Epub/blocks/TextBlock.h>
#include <Epub/hyphenation/Hyphenator.h>
#include <GfxRenderer.h>
#include <MiniBidi/BidiUtils.h>
#include <gtest/gtest.h>

#include <algorithm>

TEST(FocusReading, PreservesLetterOrderAndRunPlacement) {
  for (const bool rtlParagraph : {false, true}) {
    for (const int8_t tracking : {0, 2}) {
      for (const bool focus : {false, true}) {
        for (const auto style : {EpdFontFamily::REGULAR, EpdFontFamily::ITALIC, EpdFontFamily::BOLD}) {
          for (const char* word : {"שלום", "בראשית", "התלמידים", "reading", "١٢٣٤"}) {
            SCOPED_TRACE(word);
            GfxRenderer renderer;
            renderer.boldGlyphAdvance = 11;
            BlockStyle blockStyle;
            blockStyle.isRtl = rtlParagraph;
            blockStyle.directionDefined = true;
            blockStyle.characterSpacing = tracking;
            ParsedText text(false, focus ? FocusReading::LetterPairs : FocusReading::Off, blockStyle, 0);
            text.addWord(word, style);
            text.layoutAndExtractLines(
                renderer, 0, 400, [&](auto block, auto) { block->render(renderer, 0, 0, 0); }, true, tracking);
            ASSERT_FALSE(renderer.textDraws.empty());
            std::sort(renderer.textDraws.begin(), renderer.textDraws.end(),
                      [](const auto& a, const auto& b) { return a.x < b.x; });
            std::string actual;
            int nextX = renderer.textDraws.front().x;
            for (const auto& draw : renderer.textDraws) {
              EXPECT_EQ(draw.x, nextX);
              nextX += renderer.getTextAdvanceX(0, draw.text.c_str(), draw.style, tracking) + tracking;
              std::string visual;
              ASSERT_TRUE(BidiUtils::applyBidiVisual(draw.text.c_str(), visual, static_cast<int>(draw.direction)));
              actual += visual;
            }
            std::string expected;
            ASSERT_TRUE(BidiUtils::applyBidiVisual(word, expected));
            EXPECT_EQ(actual, expected);
            if (focus && style != EpdFontFamily::BOLD) {
              ASSERT_EQ(renderer.textDraws.size(), 2u);
              const bool rtlWord = BidiUtils::startsWithRtl(word);
              EXPECT_TRUE(renderer.textDraws[rtlWord ? 1 : 0].style & EpdFontFamily::BOLD);
              EXPECT_FALSE(renderer.textDraws[rtlWord ? 0 : 1].style & EpdFontFamily::BOLD);
              if (style == EpdFontFamily::ITALIC) {
                for (const auto& draw : renderer.textDraws) EXPECT_TRUE(draw.style & EpdFontFamily::ITALIC);
              }
            }
          }
        }
      }
    }
  }
}

namespace {

std::string split(const std::string& word, const FocusReading mode) {
  const size_t bytes = focusReadingPrefixBytes(word, mode);
  return word.substr(0, bytes) + "|" + word.substr(bytes);
}

struct LanguageScope {
  explicit LanguageScope(const char* language) { Hyphenator::setPreferredLanguage(language); }
  ~LanguageScope() { Hyphenator::setPreferredLanguage(""); }
};

}  // namespace

TEST(FocusReading, LetterPairsStayTogether) {
  const LanguageScope language("en-US");
  const auto mode = FocusReading::LetterPairs;
  for (const char* expected :
       {"see|med", "Loo|ked", "oth|er", "th|e", "Sh|e", "app|le", "thr|ough", "nowh|ere", "b|een", "s|ee", "a|", "I|",
        "ye|llow", "do|n't", "cou|ldn't"}) {
    std::string word = expected;
    word.erase(word.find('|'), 1);
    EXPECT_EQ(split(word, mode), expected);
  }
}

TEST(FocusReading, SyllablesUseTheBreakNearestToFortyFivePercent) {
  const LanguageScope language("en");
  const auto mode = FocusReading::Syllables;
  for (const char* expected :
       {"kitch|en", "fam|ily", "noth|ing", "believ|ing", "remem|ber", "under|standing", "Yes|terday", "happ|ened",
        "li|ttle", "sitt|ing", "re|ally", "moth|er's"}) {
    std::string word = expected;
    word.erase(word.find('|'), 1);
    EXPECT_EQ(split(word, mode), expected);
  }
  // No syllable break: same as LetterPairs.
  EXPECT_EQ(split("seemed", mode), "see|med");
  EXPECT_EQ(split("the", mode), "th|e");
}

TEST(FocusReading, FirstSyllableStopsAtTheFirstBreak) {
  const LanguageScope language("en");
  const auto mode = FocusReading::FirstSyllable;
  EXPECT_EQ(split("believing", mode), "be|lieving");
  EXPECT_EQ(split("remember", mode), "re|member");
  EXPECT_EQ(split("understanding", mode), "un|derstanding");
  EXPECT_EQ(split("happened", mode), "happ|ened");
  EXPECT_EQ(split("seemed", mode), "see|med");
}

TEST(FocusReading, QuotesDoNotCountAsLetters) {
  const LanguageScope language("en");
  EXPECT_EQ(split("‘Kitchen", FocusReading::Syllables), "‘Kitch|en");
  EXPECT_EQ(split("‘the’", FocusReading::LetterPairs), "‘th|e’");
  EXPECT_EQ(split("’", FocusReading::LetterPairs), "|’");
  EXPECT_EQ(split("‘a’", FocusReading::Syllables), "‘a|’");
}

TEST(FocusReading, OtherLanguages) {
  {
    const LanguageScope language("de");
    EXPECT_EQ(split("Straße", FocusReading::Syllables), "Stra|ße");
    EXPECT_EQ(split("essen", FocusReading::LetterPairs), "ess|en");
    EXPECT_EQ(split("aber", FocusReading::LetterPairs), "a|ber");
  }
  // No patterns for the language, or none stated in the book.
  EXPECT_EQ(split("kitchen", FocusReading::Syllables), "kit|chen");
  EXPECT_EQ(split("happened", FocusReading::FirstSyllable), "happ|ened");
}

TEST(FocusReading, ElidedArticlesKeepTheSyllablesOfTheWord) {
  {
    const LanguageScope language("fr");
    EXPECT_EQ(split("l'université", FocusReading::Syllables), "l'univer|sité");
    EXPECT_EQ(split("l’université", FocusReading::FirstSyllable), "l’uni|versité");
    EXPECT_EQ(split("l'enfant", FocusReading::FirstSyllable), "l'en|fant");
    EXPECT_EQ(split("aujourd'hui", FocusReading::Syllables), "au|jourd'hui");
  }
  {
    const LanguageScope language("it");
    EXPECT_EQ(split("nell'oscurità", FocusReading::Syllables), "nell'oscu|rità");
  }
  const LanguageScope language("en");
  EXPECT_EQ(split("family's", FocusReading::Syllables), "fam|ily's");
}

TEST(FocusReading, TripleLettersKeepTheSyllableBreak) {
  const LanguageScope language("de");
  EXPECT_EQ(split("Schifffahrt", FocusReading::Syllables), "Schiff|fahrt");
  EXPECT_EQ(split("Schifffahrt", FocusReading::FirstSyllable), "Schiff|fahrt");
}

TEST(FocusReading, PrefixFitsTheFixedBuffers) {
  for (const char* language : {"en", "de", "ru", ""}) {
    const LanguageScope scope(language);
    for (const auto mode : {FocusReading::LetterPairs, FocusReading::Syllables, FocusReading::FirstSyllable}) {
      for (const std::string letter : {"e", "е", "𝐚", "'", "’"}) {
        std::string word;
        for (int count = 1; count <= 80; ++count) {
          word += letter;
          const size_t bytes = focusReadingPrefixBytes(word, mode);
          EXPECT_LE(bytes, FOCUS_READING_MAX_CODEPOINTS * letter.size());
          EXPECT_EQ(bytes % letter.size(), 0u);
        }
      }
      for (const char* word : {"Donaudampfschifffahrtsgesellschaft", "dell'internazionalizzazione",
                               "abcdefghijkl'internationalization", "''''''l'internationalization"}) {
        EXPECT_LE(focusReadingPrefixBytes(word, mode), FOCUS_READING_MAX_CODEPOINTS) << word;
      }
    }
  }
  EXPECT_EQ(focusReadingPrefixBytes("word", FocusReading::Off), 0u);
}

TEST(FocusReading, SkipsCommonEnglishWords) {
  for (const auto base : {FocusReading::LetterPairs, FocusReading::Syllables, FocusReading::FirstSyllable}) {
    const auto mode = skippingCommonWords(base);
    const LanguageScope language("en-GB");
    for (const char* word : {"the", "The", "I", "a", "through", "‘The’", "BECAUSE"}) {
      EXPECT_EQ(focusReadingPrefixBytes(word, mode), 0u) << word;
      EXPECT_GT(focusReadingPrefixBytes(word, base), 0u) << word;
    }
    for (const char* word : {"kitchen", "seemed", "thé", "throughout", "he's"}) {
      EXPECT_EQ(split(word, mode), split(word, base));
    }
  }
  {
    const LanguageScope language("de");
    EXPECT_EQ(split("was", skippingCommonWords(FocusReading::LetterPairs)), "w|as");
  }
  EXPECT_EQ(skippingCommonWords(FocusReading::Off), FocusReading::Off);
}
