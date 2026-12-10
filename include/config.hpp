#pragma once

#include "style_mask.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace eal {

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

    // Fast-path metadata (computed once at config load time)
    RuleKind kind = RuleKind::ScintillaRegex;
    bool case_sensitive = false;
    std::string fast_literal;
    std::vector<std::string> fast_words;
    std::uint64_t word_len_mask = 0;
    std::size_t min_word_len = 0;
    std::size_t max_word_len = 0;
    std::array<std::uint64_t, 4> first_char_mask{0, 0, 0, 0};
};

struct LexerConfig {
    std::string name;
    std::vector<RegexRule> rules;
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
    std::unordered_map<std::string, LexerConfig> lexers;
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
