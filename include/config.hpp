#pragma once

#include "style_mask.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace eal {

// C++20 transparent hasher for zero-allocation std::string_view lookups in std::unordered_map.
struct TransparentStringHash {
    using is_transparent = void;

    [[nodiscard]] std::size_t operator()(std::string_view sv) const noexcept {
        return std::hash<std::string_view>{}(sv);
    }
    [[nodiscard]] std::size_t operator()(const std::string& s) const noexcept {
        return std::hash<std::string_view>{}(s);
    }
    [[nodiscard]] std::size_t operator()(const char* s) const noexcept {
        return std::hash<std::string_view>{}(s);
    }
};

// Flat open-addressed hash table for O(1), cache-friendly word lookup without pointer chasing.
struct WordHashSlot {
    std::uint64_t hash = 0;       // 0 = empty slot; real hashes are clamped to >= 1
    std::uint32_t offset = 0;     // byte offset in WordTable::pool
    std::uint16_t length = 0;     // word length (1..127)
    std::uint16_t rule_idx = 0;   // rule index within LexerConfig::rules
};

struct WordTable {
    std::string pool;
    std::vector<WordHashSlot> slots;
    std::size_t mask = 0;

    void clear() noexcept {
        pool.clear();
        slots.clear();
        mask = 0;
    }

    [[nodiscard]] bool empty() const noexcept { return slots.empty(); }
};

// Contiguous run of 2+ WordList rules merged for single-pass viewport scanning.
struct MergedWordGroup {
    std::size_t start_rule = 0;
    std::size_t end_rule = 0;  // exclusive
    std::uint64_t word_len_mask = 0;
    std::size_t min_word_len = 0;
    std::size_t max_word_len = 0;
    std::array<std::uint64_t, 4> first_char_mask{0, 0, 0, 0};
    WordTable cs_table{};
    WordTable ci_table{};
};

enum class RuleKind : std::uint8_t {
    ScintillaRegex = 0,
    Literal        = 1,
    WordList       = 2,
};

struct RegexRule {
    std::string pattern;
    std::uint32_t bgr_color = 0;

    StyleMask whitelist_mask{};
    StyleMask allowed_mask{};
    bool allow_all_styles = true;
    bool skip_rule = false;
    mutable bool runtime_invalid = false;  // set if Scintilla regex compilation returns -2

    // Fast-path metadata (computed once at config load time)
    RuleKind kind = RuleKind::ScintillaRegex;
    bool case_sensitive = false;
    std::string fast_literal;
    std::vector<std::string> fast_words;
    WordTable word_table{};
    std::uint64_t word_len_mask = 0;
    std::size_t min_word_len = 0;
    std::size_t max_word_len = 0;
    std::array<std::uint64_t, 4> first_char_mask{0, 0, 0, 0};
};

struct LexerConfig {
    std::string name;
    std::vector<RegexRule> rules;
    std::vector<MergedWordGroup> word_groups;
    StyleMask excluded_mask{};
    bool has_fast_rules = false;
    bool has_regex_rules = false;
};

struct GlobalConfig {
    int indicator_id = 0;
    int offset = 0;
    int regex_error_style_id = 30;
    std::uint32_t regex_error_color = 0x756ce0;
    bool use_rgb_format = false;
    bool fast_path = true;
    std::size_t max_file_size = 0;  // 0 = unlimited
};

struct PluginConfig {
    GlobalConfig global{};
    LexerConfig global_lexer{};  // Rules placed under [global] apply to all languages
    std::unordered_map<std::string, LexerConfig, TransparentStringHash, std::equal_to<>> lexers;
    std::uint64_t version = 0;

    [[nodiscard]] const LexerConfig* find_lexer(std::string_view lower_name) const noexcept;
    [[nodiscard]] bool has_global_rules() const noexcept { return !global_lexer.rules.empty(); }
};

// Parse INI-style configuration text into `out` (zero-copy line scanning).
void parse_config_text(std::string_view content, PluginConfig& out);

// Returns the default EnhanceAnyLexerConfig.ini file contents.
[[nodiscard]] std::string_view default_config_template() noexcept;

// Parse a single config rule line (used by live regex preview when editing config).
struct ParsedRuleLine {
    std::uint32_t bgr_color = 0;
    StyleMask whitelist_mask{};
    std::string_view regex;
};
[[nodiscard]] bool parse_rule_line(std::string_view line, bool use_rgb_format, ParsedRuleLine& out) noexcept;

}  // namespace eal
