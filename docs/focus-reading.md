# Focus Reading

Focus Reading is a reading aid that bolds the first portion of each word, guiding your eyes to natural fixation points and helping you read faster with less effort. Some readers — particularly those with ADHD — find it helps them stay engaged with the text and reduces mind-wandering. It is inspired by the Bionic Reading technique.

<img src="./images/focus-reading/focus-reading.jpg" height="500" alt="Comparison of the same page with and without Focus Reading enabled" />

*Left: Focus Reading off. Right: Focus Reading on. Both using Literata.*

## Enabling Focus Reading

1. Open **Settings > Reader**
2. Open **Focus Reading** and choose a mode

| Mode | Emphasized part | Examples |
| --- | --- | --- |
| Letter Pairs | About 45% of the word. Double letters and English letter teams (th, sh, ea, ou) stay together | **see**med, **oth**er, **beli**eving |
| Syllables | Up to the syllable break nearest to 45% | **kitch**en, **noth**ing, **believ**ing |
| First Syllable | Up to the first syllable break | **kitch**en, **re**member, **be**lieving |

The syllable modes use the hyphenation patterns of the book's language and keep double letters together. Words without a syllable break, and books in a language without patterns, are split as in Letter Pairs.

**Focus: Skip Common Words** leaves about 100 of the most common English words (the, and, was) without emphasis, in any mode. It applies to books whose language is English.

Changing these settings invalidates affected EPUB section caches for the current layout, the same as changing font settings. Sections are rebuilt on demand, then page turns proceed as normal. No changes are made to your EPUB files.

## Examples

<img src="./images/focus-reading/focus-reading-notoserif.jpg" height="500" alt="Focus Reading with Noto Serif font" />

*Focus Reading with Noto Serif font*

<img src="./images/focus-reading/focus-reading-merriweather.jpg" height="500" alt="Focus Reading with Merriweather font" />

*Focus Reading with Merriweather font*

<img src="./images/focus-reading/focus-reading-atkinson.jpg" height="500" alt="Focus Reading with Atkinson Hyperlegible Next font" />

*Focus Reading with Atkinson Hyperlegible Next font*

## Notes

- Focus Reading only applies to regular body text. Already-bold text (headings, emphasis) is left unchanged.
- The setting is per-device, not per-book — it applies to all books while enabled.
