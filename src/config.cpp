#include "config.hpp"

#include "color_utils.hpp"
#include "fast_scanner.hpp"

namespace eal {

namespace {

[[nodiscard]] constexpr std::string_view trim_sv(std::string_view sv) noexcept {
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r' || sv.front() == '\n')) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r' || sv.back() == '\n')) {
        sv.remove_suffix(1);
    }
    return sv;
}

[[nodiscard]] std::string to_lower_ascii(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (unsigned char c : sv) {
        out.push_back((c >= 'A' && c <= 'Z') ? static_cast<char>(c | 0x20) : static_cast<char>(c));
    }
    return out;
}

void parse_style_list(std::string_view sv, StyleMask& mask) noexcept {
    while (!sv.empty()) {
        const std::size_t comma = sv.find(',');
        const std::string_view token = (comma == std::string_view::npos) ? sv : sv.substr(0, comma);
        if (auto id = parse_int(token); id.has_value() && *id >= 0 && *id < 256) {
            mask.set(*id);
        }
        if (comma == std::string_view::npos) break;
        sv.remove_prefix(comma + 1);
    }
}

void finalize_lexer(LexerConfig& lexer, bool use_rgb_format) {
    const StyleMask base_allowed = ~lexer.excluded_mask;
    lexer.has_fast_rules = false;
    lexer.has_regex_rules = false;

    for (auto& rule : lexer.rules) {
        if (use_rgb_format) {
            rule.bgr_color = rgb_to_bgr(rule.bgr_color);
        }
        rule.allowed_mask = base_allowed | rule.whitelist_mask;
        rule.allow_all_styles = rule.allowed_mask.all_set();
        rule.skip_rule = rule.allowed_mask.none_set();
        rule.runtime_invalid = false;

        classify_rule(rule);
        if (rule.kind == RuleKind::ScintillaRegex) {
            lexer.has_regex_rules = true;
        } else {
            lexer.has_fast_rules = true;
        }
    }

    build_merged_word_groups(lexer);
}

}  // namespace

const LexerConfig* PluginConfig::find_lexer(std::string_view lower_name) const noexcept {
    if (lower_name.empty()) return nullptr;
    if (auto it = lexers.find(lower_name); it != lexers.end()) {
        return &it->second;
    }
    return nullptr;
}

bool parse_rule_line(std::string_view line, bool use_rgb_format, ParsedRuleLine& out) noexcept {
    line = trim_sv(line);
    if (line.size() < 3 || line.front() == ';') return false;

    const std::size_t eq_pos = line.find('=');
    if (eq_pos == std::string_view::npos || eq_pos == 0) return false;

    std::string_view lhs = trim_sv(line.substr(0, eq_pos));
    std::string_view rhs = trim_sv(line.substr(eq_pos + 1));
    if (lhs.empty() || rhs.empty()) return false;

    out.whitelist_mask.clear();
    const std::size_t lb = lhs.find('[');
    if (lb != std::string_view::npos) {
        const std::size_t rb = lhs.find(']', lb + 1);
        if (rb == std::string_view::npos) return false;
        // Reject trailing non-whitespace characters after ']' before '='
        if (!trim_sv(lhs.substr(rb + 1)).empty()) return false;
        parse_style_list(lhs.substr(lb + 1, rb - lb - 1), out.whitelist_mask);
        lhs = trim_sv(lhs.substr(0, lb));
    }

    auto color = parse_color(lhs);
    if (!color.has_value()) return false;

    out.bgr_color = use_rgb_format ? rgb_to_bgr(*color) : *color;
    out.regex = rhs;
    return true;
}

void parse_config_text(std::string_view content, PluginConfig& out) {
    const std::uint64_t next_version = out.version + 1;
    out = PluginConfig{};
    out.version = next_version;
    out.global_lexer.name = "global";

    // Strip UTF-8 BOM if present
    if (content.size() >= 3 &&
        static_cast<unsigned char>(content[0]) == 0xEF &&
        static_cast<unsigned char>(content[1]) == 0xBB &&
        static_cast<unsigned char>(content[2]) == 0xBF) {
        content.remove_prefix(3);
    }

    enum class SectionKind { None, Global, Lexer };
    SectionKind section = SectionKind::None;
    LexerConfig current_lexer{};
    bool has_error_color_override = false;
    std::uint32_t raw_error_color = out.global.regex_error_color;

    auto commit_lexer = [&]() {
        if (section == SectionKind::Lexer && !current_lexer.name.empty()) {
            // Use try_emplace so current_lexer is NOT moved-from when the section already exists.
            auto [it, inserted] = out.lexers.try_emplace(current_lexer.name, std::move(current_lexer));
            if (!inserted) {
                auto& existing = it->second;
                existing.excluded_mask = existing.excluded_mask | current_lexer.excluded_mask;
                existing.rules.reserve(existing.rules.size() + current_lexer.rules.size());
                for (auto& r : current_lexer.rules) {
                    existing.rules.push_back(std::move(r));
                }
            }
            current_lexer = LexerConfig{};
        }
    };

    auto append_rule_if_valid = [](std::string_view line, LexerConfig& target) {
        ParsedRuleLine parsed{};
        if (parse_rule_line(line, false, parsed)) {
            RegexRule rule{};
            rule.pattern.assign(parsed.regex.data(), parsed.regex.size());
            rule.bgr_color = parsed.bgr_color;
            rule.whitelist_mask = parsed.whitelist_mask;
            target.rules.push_back(std::move(rule));
        }
    };

    std::size_t pos = 0;
    while (pos < content.size()) {
        std::size_t nl = content.find('\n', pos);
        const std::string_view raw_line = (nl == std::string_view::npos)
                                              ? content.substr(pos)
                                              : content.substr(pos, nl - pos);
        pos = (nl == std::string_view::npos) ? content.size() : nl + 1;

        const std::string_view line = trim_sv(raw_line);
        if (line.size() < 3 || line.front() == ';') {
            continue;
        }

        if (line.front() == '[' && line.back() == ']') {
            commit_lexer();
            std::string_view sec_name = trim_sv(line.substr(1, line.size() - 2));
            std::string lower_name = to_lower_ascii(sec_name);
            if (lower_name == "global") {
                section = SectionKind::Global;
            } else if (!lower_name.empty()) {
                section = SectionKind::Lexer;
                current_lexer = LexerConfig{};
                current_lexer.name = std::move(lower_name);
            } else {
                section = SectionKind::None;
            }
            continue;
        }

        // Strict INI section scoping: ignore key/value lines outside any valid section
        if (section == SectionKind::None) {
            continue;
        }

        const std::size_t eq_pos = line.find('=');
        if (eq_pos == std::string_view::npos || eq_pos == 0) {
            continue;
        }

        const std::string_view key = trim_sv(line.substr(0, eq_pos));
        const std::string_view val = trim_sv(line.substr(eq_pos + 1));

        if (section == SectionKind::Global) {
            if (key == "indicator_id") {
                if (auto v = parse_int(val); v.has_value() && *v >= 0 && *v <= 35) {
                    out.global.indicator_id = *v;
                }
            } else if (key == "offset") {
                if (auto v = parse_int(val); v.has_value() && *v >= 0) {
                    out.global.offset = *v;
                }
            } else if (key == "regex_error_style_id") {
                if (auto v = parse_int(val); v.has_value() && *v >= 0 && *v <= 255) {
                    out.global.regex_error_style_id = *v;
                }
            } else if (key == "regex_error_color") {
                if (auto c = parse_color(val); c.has_value()) {
                    raw_error_color = *c;
                    has_error_color_override = true;
                }
            } else if (key == "use_rgb_format") {
                if (auto v = parse_int(val); v.has_value()) {
                    out.global.use_rgb_format = (*v != 0);
                }
            } else if (key == "fast_path") {
                if (auto v = parse_int(val); v.has_value()) {
                    out.global.fast_path = (*v != 0);
                }
            } else if (key == "max_file_size") {
                if (auto v = parse_uint64(val); v.has_value()) {
                    out.global.max_file_size = static_cast<std::size_t>(*v);
                }
            } else if (key == "excluded_styles") {
                parse_style_list(val, out.global_lexer.excluded_mask);
            } else {
                // Color/regex rules placed in [global] apply to ALL languages!
                append_rule_if_valid(line, out.global_lexer);
            }
            continue;
        }

        // SectionKind::Lexer
        if (key == "excluded_styles") {
            parse_style_list(val, current_lexer.excluded_mask);
            continue;
        }

        append_rule_if_valid(line, current_lexer);
    }

    commit_lexer();

    // Only convert regex_error_color from RGB to BGR if explicitly overridden by the user
    // (the built-in default 0x756ce0 is already in BGR format).
    if (has_error_color_override) {
        out.global.regex_error_color = out.global.use_rgb_format
                                           ? rgb_to_bgr(raw_error_color)
                                           : raw_error_color;
    }

    finalize_lexer(out.global_lexer, out.global.use_rgb_format);
    for (auto& [_, lexer] : out.lexers) {
        finalize_lexer(lexer, out.global.use_rgb_format);
    }
}

std::string_view default_config_template() noexcept {
    return
        "; The configuration is stored in an ini-like syntax.\n"
        "; The [global] section defines plugin-wide settings AND optional global regex rules\n"
        "; that apply to ALL languages (language-specific sections run after global rules).\n"
        "; A line starting with a semicolon is treated as a comment line; NO inline comment is supported.\n"
        "; ONLY styling of the text foreground color is supported.\n"
        "; Updates to the configuration are read automatically when the file is saved.\n"
        "[global]\n"
        "; The ID of the indicator used to style the matches.\n"
        "; The plugin requests an ID from Notepad++ automatically; this value is used as fallback (0..35).\n"
        "indicator_id=0\n"
        "; Extra lines above and below the visible viewport to style (helps with multi-line patterns).\n"
        "offset=0\n"
        "; Scintilla style ID used to display regex error annotations (0..255).\n"
        "regex_error_style_id=30\n"
        "; Color used for regex error annotations.\n"
        "regex_error_color=0x756ce0\n"
        "; Use standard RGB color order (1) instead of Win32 COLORREF BGR order (0).\n"
        "use_rgb_format=0\n"
        "; Enable zero-copy direct-memory fast scanner for literal and word-list patterns (1=on, 0=off).\n"
        "fast_path=1\n"
        "; Optional max document size in bytes to enhance (0 = unlimited).\n"
        "max_file_size=0\n"
        "\n"
        "; You can also place color = regex rules directly under [global] to apply them everywhere,\n"
        "; or create per-language sections (use \"Enhance current language\" from the plugin menu).\n"
        "; Syntax:\n"
        ";   color[optional whitelist] = regular expression\n"
        "; Colors may be decimal (0..16777215) or hex (0xff00ff, #ff00ff, #f0f).\n"
        "; Optional excluded_styles = 1,2,3,... skips matches on those lexer style IDs.\n"
        "; Optional per-rule [whitelist] overrides excluded_styles for specific style IDs.\n"
        ";\n"
        "; Example:\n"
        "; [python]\n"
        "; ; function parameters\n"
        "; 0x66ad1 = (?:(?:def)\\s\\w+)\\s*\\(\\K.+(?=\\):)\n"
        "; ; cls and self keywords (automatically accelerated by fast_path)\n"
        "; 2550 = \\b(cls|self)\\b\n"
        "; ; args and kwargs\n"
        "; 0xff33ff = (\\*|\\*\\*)\\w+\n"
        "; excluded_styles = 1,3,4,6,7,12,16,17,18,19\n";
}

}  // namespace eal
