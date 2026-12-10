#pragma once

#include "config.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace eal {

struct MatchSpan {
    std::size_t offset;
    std::size_t length;
};

struct ColorMatch {
    std::size_t offset;
    std::size_t length;
    std::uint32_t bgr_color;
};

// Classifies a RegexRule into Literal, WordList, or ScintillaRegex while preserving
// 100% behavioral equivalence with Scintilla's Boost.Regex engine (SCFIND_REGEXP | SCFIND_POSIX).
void classify_rule(RegexRule& rule);

// Fast direct-memory literal scanner (case-sensitive or ASCII case-insensitive).
// Appends matches into `out` without clearing `out` first (caller reuses buffer).
void scan_literal(std::string_view text, const RegexRule& rule, std::vector<MatchSpan>& out);

// Fast direct-memory word-boundary scanner for `\b(w1|w2|...)\b` rules.
// Single O(N) pass with bitmask length & first-character rejection.
void scan_word_list(std::string_view text, const RegexRule& rule, std::vector<MatchSpan>& out);

// Single-pass O(N) scanner for color tokens at line starts in EnhanceAnyLexerConfig.ini.
// Replaces per-line Boost.Regex search in style_config().
void scan_config_colors(std::string_view text, bool use_rgb_format, std::vector<ColorMatch>& out);

}  // namespace eal
