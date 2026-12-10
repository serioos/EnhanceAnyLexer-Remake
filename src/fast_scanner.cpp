#include "fast_scanner.hpp"

#include "color_utils.hpp"

#include <algorithm>
#include <array>
#include <cstring>

namespace eal {

namespace {

// Compile-time ASCII lowercase table (zero locale overhead).
constexpr std::array<unsigned char, 256> make_ascii_lower_table() noexcept {
    std::array<unsigned char, 256> t{};
    for (int i = 0; i < 256; ++i) {
        t[i] = (i >= 'A' && i <= 'Z') ? static_cast<unsigned char>(i | 0x20)
                                      : static_cast<unsigned char>(i);
    }
    return t;
}

// Compile-time ASCII word character table: [A-Za-z0-9_].
constexpr std::array<std::uint8_t, 256> make_word_char_table() noexcept {
    std::array<std::uint8_t, 256> t{};
    for (int i = '0'; i <= '9'; ++i) t[i] = 1;
    for (int i = 'A'; i <= 'Z'; ++i) t[i] = 1;
    for (int i = 'a'; i <= 'z'; ++i) t[i] = 1;
    t['_'] = 1;
    return t;
}

// Compile-time regex metacharacter table.
constexpr std::array<std::uint8_t, 256> make_regex_meta_table() noexcept {
    std::array<std::uint8_t, 256> t{};
    constexpr std::string_view metas = ".^$*+?()[]{}\\|";
    for (unsigned char c : metas) t[c] = 1;
    return t;
}

inline constexpr auto kAsciiLower = make_ascii_lower_table();
inline constexpr auto kIsWordChar = make_word_char_table();
inline constexpr auto kIsRegexMeta = make_regex_meta_table();

[[nodiscard]] inline std::uint64_t fnv1a_64(const char* data, std::size_t len) noexcept {
    std::uint64_t h = 14695981039346656037ULL;
    for (std::size_t i = 0; i < len; ++i) {
        h ^= static_cast<unsigned char>(data[i]);
        h *= 1099511628211ULL;
    }
    return h ? h : 1ULL;
}

[[nodiscard]] std::size_t next_pow2(std::size_t n) noexcept {
    std::size_t cap = 8;
    while (cap < n) cap <<= 1;
    return cap;
}

// Lookup a token in a flat open-addressed WordTable; returns rule_idx or -1 if not found.
[[nodiscard]] inline int word_table_find(const WordTable& table, std::string_view tok) noexcept {
    if (table.slots.empty()) return -1;
    const std::uint64_t h = fnv1a_64(tok.data(), tok.size());
    std::size_t idx = static_cast<std::size_t>(h) & table.mask;
    const char* const pool = table.pool.data();
    const std::size_t tlen = tok.size();
    for (;;) {
        const auto& slot = table.slots[idx];
        if (slot.hash == 0) return -1;
        if (slot.hash == h && slot.length == tlen &&
            std::memcmp(pool + slot.offset, tok.data(), tlen) == 0) {
            return static_cast<int>(slot.rule_idx);
        }
        idx = (idx + 1) & table.mask;
    }
}

void build_word_table(const std::vector<std::pair<std::string_view, std::uint16_t>>& entries,
                      WordTable& out) {
    out.clear();
    if (entries.empty()) return;

    std::size_t total_bytes = 0;
    for (const auto& [w, _] : entries) total_bytes += w.size();
    out.pool.reserve(total_bytes);

    const std::size_t cap = next_pow2(entries.size() * 2 + 1);
    out.slots.assign(cap, WordHashSlot{});
    out.mask = cap - 1;

    for (const auto& [w, ridx] : entries) {
        const std::uint64_t h = fnv1a_64(w.data(), w.size());
        std::size_t idx = static_cast<std::size_t>(h) & out.mask;
        for (;;) {
            auto& slot = out.slots[idx];
            if (slot.hash == 0) {
                slot.hash = h;
                slot.offset = static_cast<std::uint32_t>(out.pool.size());
                slot.length = static_cast<std::uint16_t>(w.size());
                slot.rule_idx = ridx;
                out.pool.append(w.data(), w.size());
                break;
            }
            if (slot.hash == h && slot.length == w.size() &&
                std::memcmp(out.pool.data() + slot.offset, w.data(), w.size()) == 0) {
                // Later rule overrides earlier rule
                slot.rule_idx = ridx;
                break;
            }
            idx = (idx + 1) & out.mask;
        }
    }
}

[[nodiscard]] constexpr bool is_pure_ascii_literal(std::string_view sv) noexcept {
    if (sv.empty()) return false;
    for (unsigned char c : sv) {
        if (c >= 0x80 || kIsRegexMeta[c]) return false;
    }
    return true;
}

[[nodiscard]] constexpr bool is_ascii_word(std::string_view sv) noexcept {
    if (sv.empty() || sv.size() > 127) return false;
    for (unsigned char c : sv) {
        if (!kIsWordChar[c]) return false;
    }
    return true;
}

[[nodiscard]] std::string to_lower_copy(std::string_view sv) {
    std::string out;
    out.resize(sv.size());
    for (std::size_t i = 0; i < sv.size(); ++i) {
        out[i] = static_cast<char>(kAsciiLower[static_cast<unsigned char>(sv[i])]);
    }
    return out;
}

void set_bit_256(std::array<std::uint64_t, 4>& mask, unsigned char c) noexcept {
    mask[c >> 6] |= (std::uint64_t{1} << (c & 63u));
}

[[nodiscard]] inline bool test_bit_256(const std::array<std::uint64_t, 4>& mask, unsigned char c) noexcept {
    return ((mask[c >> 6] >> (c & 63u)) & std::uint64_t{1}) != 0;
}

// Try to parse `\bword\b` or `\b(w1|w2|...)\b` or `\b(?:w1|w2|...)\b`.
bool try_parse_word_list(std::string_view sv, std::vector<std::string_view>& words_out) {
    if (sv.size() < 5) return false;
    if (sv.substr(0, 2) != "\\b" || sv.substr(sv.size() - 2) != "\\b") return false;

    std::string_view inner = sv.substr(2, sv.size() - 4);
    if (inner.empty()) return false;

    // Single word: \bword\b
    if (is_ascii_word(inner)) {
        words_out.push_back(inner);
        return true;
    }

    // Group: \b(w1|w2|...)\b or \b(?:w1|w2|...)\b
    if (inner.size() >= 3 && inner.front() == '(' && inner.back() == ')') {
        inner = inner.substr(1, inner.size() - 2);
        if (inner.size() >= 2 && inner[0] == '?' && inner[1] == ':') {
            inner.remove_prefix(2);
        }
        if (inner.empty()) return false;

        std::size_t pos = 0;
        while (pos <= inner.size()) {
            std::size_t bar = inner.find('|', pos);
            std::string_view tok = (bar == std::string_view::npos)
                                       ? inner.substr(pos)
                                       : inner.substr(pos, bar - pos);
            if (!is_ascii_word(tok)) {
                words_out.clear();
                return false;
            }
            words_out.push_back(tok);
            if (bar == std::string_view::npos) break;
            pos = bar + 1;
        }
        return !words_out.empty();
    }

    return false;
}

}  // namespace

bool has_non_ascii(std::string_view text) noexcept {
    const char* p = text.data();
    std::size_t n = text.size();
    while (n >= 8) {
        std::uint64_t chunk = 0;
        std::memcpy(&chunk, p, 8);
        if ((chunk & 0x8080808080808080ULL) != 0) return true;
        p += 8;
        n -= 8;
    }
    while (n > 0) {
        if ((static_cast<unsigned char>(*p) & 0x80u) != 0) return true;
        ++p;
        --n;
    }
    return false;
}

void classify_rule(RegexRule& rule) {
    rule.kind = RuleKind::ScintillaRegex;
    rule.case_sensitive = false;
    rule.fast_literal.clear();
    rule.fast_words.clear();
    rule.word_table.clear();
    rule.word_len_mask = 0;
    rule.min_word_len = 0;
    rule.max_word_len = 0;
    rule.first_char_mask = {0, 0, 0, 0};

    std::string_view pat = rule.pattern;
    if (pat.empty()) return;

    // Detect explicit inline case flags at start of pattern
    if (pat.size() > 5 && pat.substr(0, 5) == "(?-i)") {
        rule.case_sensitive = true;
        pat.remove_prefix(5);
    } else if (pat.size() > 4 && pat.substr(0, 4) == "(?i)") {
        rule.case_sensitive = false;
        pat.remove_prefix(4);
    }

    // 1. Pure ASCII literal
    if (is_pure_ascii_literal(pat)) {
        rule.kind = RuleKind::Literal;
        rule.fast_literal = rule.case_sensitive ? std::string(pat) : to_lower_copy(pat);
        return;
    }

    // 2. Pure ASCII word list: \bword\b or \b(w1|w2|...)\b
    std::vector<std::string_view> words;
    if (try_parse_word_list(pat, words)) {
        rule.kind = RuleKind::WordList;
        rule.fast_words.reserve(words.size());
        for (std::string_view w : words) {
            rule.fast_words.push_back(rule.case_sensitive ? std::string(w) : to_lower_copy(w));
        }
        std::sort(rule.fast_words.begin(), rule.fast_words.end());
        rule.fast_words.erase(std::unique(rule.fast_words.begin(), rule.fast_words.end()),
                              rule.fast_words.end());

        rule.min_word_len = rule.fast_words.front().size();
        rule.max_word_len = rule.fast_words.front().size();
        for (const auto& w : rule.fast_words) {
            const std::size_t len = w.size();
            if (len < rule.min_word_len) rule.min_word_len = len;
            if (len > rule.max_word_len) rule.max_word_len = len;
            if (len < 64) {
                rule.word_len_mask |= (std::uint64_t{1} << len);
            }
            const unsigned char c0 = static_cast<unsigned char>(w[0]);
            set_bit_256(rule.first_char_mask, c0);
            if (!rule.case_sensitive && c0 >= 'a' && c0 <= 'z') {
                set_bit_256(rule.first_char_mask, static_cast<unsigned char>(c0 & ~0x20u));
            }
        }

        if (rule.fast_words.size() > 1) {
            std::vector<std::pair<std::string_view, std::uint16_t>> entries;
            entries.reserve(rule.fast_words.size());
            for (const auto& w : rule.fast_words) {
                entries.emplace_back(w, std::uint16_t{0});
            }
            build_word_table(entries, rule.word_table);
        }
        return;
    }
}

void build_merged_word_groups(LexerConfig& lexer) {
    lexer.word_groups.clear();
    const std::size_t n = lexer.rules.size();
    std::size_t i = 0;

    while (i < n) {
        if (lexer.rules[i].skip_rule || lexer.rules[i].kind != RuleKind::WordList ||
            lexer.rules[i].fast_words.empty()) {
            ++i;
            continue;
        }

        // Collect a contiguous run of WordList rules that can be safely merged
        // (no word collision with differing allowed_mask).
        std::size_t run_start = i;
        std::size_t run_end = i + 1;

        while (run_end < n) {
            const auto& cand = lexer.rules[run_end];
            if (cand.skip_rule || cand.kind != RuleKind::WordList || cand.fast_words.empty()) {
                break;
            }
            // Check if any word in cand collides with an earlier rule in [run_start, run_end)
            // that has a different allowed_mask (which could change style-dependent precedence).
            bool conflict = false;
            for (std::size_t prev = run_start; prev < run_end && !conflict; ++prev) {
                const auto& pr = lexer.rules[prev];
                if (pr.allowed_mask == cand.allowed_mask) continue;
                for (const auto& cw : cand.fast_words) {
                    const std::string cw_lower = to_lower_copy(cw);
                    for (const auto& pw : pr.fast_words) {
                        if (pr.case_sensitive && cand.case_sensitive) {
                            if (pw == cw) { conflict = true; break; }
                        } else {
                            if (to_lower_copy(pw) == cw_lower) { conflict = true; break; }
                        }
                    }
                    if (conflict) break;
                }
            }
            if (conflict) break;
            ++run_end;
        }

        if (run_end - run_start >= 2) {
            MergedWordGroup grp{};
            grp.start_rule = run_start;
            grp.end_rule = run_end;
            grp.min_word_len = lexer.rules[run_start].min_word_len;
            grp.max_word_len = lexer.rules[run_start].max_word_len;

            std::vector<std::pair<std::string_view, std::uint16_t>> cs_entries;
            std::vector<std::pair<std::string_view, std::uint16_t>> ci_entries;

            for (std::size_t r = run_start; r < run_end; ++r) {
                const auto& rule = lexer.rules[r];
                grp.min_word_len = std::min(grp.min_word_len, rule.min_word_len);
                grp.max_word_len = std::max(grp.max_word_len, rule.max_word_len);
                grp.word_len_mask |= rule.word_len_mask;
                for (std::size_t w = 0; w < 4; ++w) {
                    grp.first_char_mask[w] |= rule.first_char_mask[w];
                }
                auto& dst = rule.case_sensitive ? cs_entries : ci_entries;
                for (const auto& word : rule.fast_words) {
                    dst.emplace_back(word, static_cast<std::uint16_t>(r));
                }
            }

            build_word_table(cs_entries, grp.cs_table);
            build_word_table(ci_entries, grp.ci_table);
            lexer.word_groups.push_back(std::move(grp));
        }

        i = run_end;
    }
}

void scan_literal(std::string_view text, const RegexRule& rule, std::vector<MatchSpan>& out) {
    const std::string_view needle = rule.fast_literal;
    const std::size_t nlen = needle.size();
    if (nlen == 0 || text.size() < nlen) return;

    const char* const hay = text.data();
    const std::size_t hlen = text.size();
    const std::size_t limit = hlen - nlen;

    if (rule.case_sensitive) {
        const char first = needle[0];
        std::size_t pos = 0;
        while (pos <= limit) {
            const void* found = std::memchr(hay + pos, static_cast<unsigned char>(first), limit - pos + 1);
            if (!found) break;
            const std::size_t idx = static_cast<std::size_t>(static_cast<const char*>(found) - hay);
            if (nlen == 1 || std::memcmp(hay + idx + 1, needle.data() + 1, nlen - 1) == 0) {
                out.push_back(MatchSpan{idx, nlen});
                pos = idx + nlen;  // Non-overlapping, matches Scintilla search progression
            } else {
                pos = idx + 1;
            }
        }
        return;
    }

    // ASCII case-insensitive literal scan
    const unsigned char first_lower = static_cast<unsigned char>(needle[0]);
    const bool first_is_alpha = (first_lower >= 'a' && first_lower <= 'z');
    std::size_t pos = 0;
    while (pos <= limit) {
        if (!first_is_alpha) {
            const void* found = std::memchr(hay + pos, first_lower, limit - pos + 1);
            if (!found) break;
            pos = static_cast<std::size_t>(static_cast<const char*>(found) - hay);
        } else {
            // Scan forward until first char matches case-insensitively
            while (pos <= limit &&
                   (static_cast<unsigned char>(hay[pos]) | 0x20u) != first_lower) {
                ++pos;
            }
            if (pos > limit) break;
        }

        bool eq = true;
        for (std::size_t j = 1; j < nlen; ++j) {
            if (kAsciiLower[static_cast<unsigned char>(hay[pos + j])] !=
                static_cast<unsigned char>(needle[j])) {
                eq = false;
                break;
            }
        }
        if (eq) {
            out.push_back(MatchSpan{pos, nlen});
            pos += nlen;
        } else {
            ++pos;
        }
    }
}

void scan_word_list(std::string_view text, const RegexRule& rule, std::vector<MatchSpan>& out) {
    if (rule.fast_words.empty() || text.size() < rule.min_word_len) return;

    const char* const data = text.data();
    const std::size_t len = text.size();
    const std::size_t min_len = rule.min_word_len;
    const std::size_t max_len = rule.max_word_len;
    const std::uint64_t len_mask = rule.word_len_mask;
    const auto& words = rule.fast_words;
    const bool single_word = (words.size() == 1);

    char lower_buf[128];

    std::size_t i = 0;
    while (i < len) {
        // Skip non-word characters
        while (i < len && !kIsWordChar[static_cast<unsigned char>(data[i])]) {
            ++i;
        }
        if (i >= len) break;

        const std::size_t start = i;
        ++i;
        while (i < len && kIsWordChar[static_cast<unsigned char>(data[i])]) {
            ++i;
        }

        // Guard against UTF-8 non-ASCII word characters adjacent to ASCII letters (e.g. "üself")
        if ((start > 0 && static_cast<unsigned char>(data[start - 1]) >= 0x80u) ||
            (i < len && static_cast<unsigned char>(data[i]) >= 0x80u)) {
            continue;
        }

        const std::size_t wlen = i - start;
        if (wlen < min_len || wlen > max_len) continue;
        if (wlen < 64 && ((len_mask >> wlen) & std::uint64_t{1}) == 0) continue;
        if (!test_bit_256(rule.first_char_mask, static_cast<unsigned char>(data[start]))) continue;

        std::string_view tok;
        if (rule.case_sensitive) {
            tok = std::string_view(data + start, wlen);
        } else {
            for (std::size_t k = 0; k < wlen; ++k) {
                lower_buf[k] = static_cast<char>(kAsciiLower[static_cast<unsigned char>(data[start + k])]);
            }
            tok = std::string_view(lower_buf, wlen);
        }

        if (single_word) {
            if (tok == words[0]) {
                out.push_back(MatchSpan{start, wlen});
            }
        } else {
            if (word_table_find(rule.word_table, tok) >= 0) {
                out.push_back(MatchSpan{start, wlen});
            }
        }
    }
}

void scan_merged_word_group(std::string_view text, const MergedWordGroup& group,
                            std::vector<RuleMatchSpan>& out) {
    if (text.size() < group.min_word_len) return;

    const char* const data = text.data();
    const std::size_t len = text.size();
    const std::size_t min_len = group.min_word_len;
    const std::size_t max_len = group.max_word_len;
    const std::uint64_t len_mask = group.word_len_mask;
    const bool has_cs = !group.cs_table.empty();
    const bool has_ci = !group.ci_table.empty();

    char lower_buf[128];

    std::size_t i = 0;
    while (i < len) {
        while (i < len && !kIsWordChar[static_cast<unsigned char>(data[i])]) {
            ++i;
        }
        if (i >= len) break;

        const std::size_t start = i;
        ++i;
        while (i < len && kIsWordChar[static_cast<unsigned char>(data[i])]) {
            ++i;
        }

        if ((start > 0 && static_cast<unsigned char>(data[start - 1]) >= 0x80u) ||
            (i < len && static_cast<unsigned char>(data[i]) >= 0x80u)) {
            continue;
        }

        const std::size_t wlen = i - start;
        if (wlen < min_len || wlen > max_len) continue;
        if (wlen < 64 && ((len_mask >> wlen) & std::uint64_t{1}) == 0) continue;
        if (!test_bit_256(group.first_char_mask, static_cast<unsigned char>(data[start]))) continue;

        int matched_rule = -1;
        if (has_cs) {
            matched_rule = word_table_find(group.cs_table, std::string_view(data + start, wlen));
        }
        if (has_ci) {
            for (std::size_t k = 0; k < wlen; ++k) {
                lower_buf[k] = static_cast<char>(kAsciiLower[static_cast<unsigned char>(data[start + k])]);
            }
            const int ci_rule = word_table_find(group.ci_table, std::string_view(lower_buf, wlen));
            if (ci_rule > matched_rule) {
                matched_rule = ci_rule;
            }
        }
        if (matched_rule >= 0) {
            out.push_back(RuleMatchSpan{start, wlen, static_cast<std::uint16_t>(matched_rule)});
        }
    }
}

void scan_config_colors(std::string_view text, bool use_rgb_format, std::vector<ColorMatch>& out) {
    std::size_t pos = 0;
    while (pos < text.size()) {
        std::size_t nl = text.find('\n', pos);
        const std::size_t line_end = (nl == std::string_view::npos) ? text.size() : nl;

        // Skip leading spaces/tabs on the line
        std::size_t p = pos;
        while (p < line_end && (text[p] == ' ' || text[p] == '\t')) ++p;

        if (p < line_end) {
            const char c0 = text[p];
            // Check for color token at start of line: 0x..., #..., or decimal digits
            if (c0 == '#' || (c0 >= '0' && c0 <= '9')) {
                std::size_t tok_end = p;
                if (c0 == '#') {
                    ++tok_end;
                    while (tok_end < line_end) {
                        const unsigned char ch = static_cast<unsigned char>(text[tok_end]);
                        if ((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F')) {
                            ++tok_end;
                        } else {
                            break;
                        }
                    }
                } else if (p + 1 < line_end && c0 == '0' && (text[p + 1] == 'x' || text[p + 1] == 'X')) {
                    tok_end += 2;
                    while (tok_end < line_end) {
                        const unsigned char ch = static_cast<unsigned char>(text[tok_end]);
                        if ((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F')) {
                            ++tok_end;
                        } else {
                            break;
                        }
                    }
                } else {
                    while (tok_end < line_end && text[tok_end] >= '0' && text[tok_end] <= '9') {
                        ++tok_end;
                    }
                }

                // Validate that only optional whitespace and/or a '[...]' whitelist precedes '='
                if (tok_end > p) {
                    std::size_t q = tok_end;
                    while (q < line_end && (text[q] == ' ' || text[q] == '\t')) ++q;
                    if (q < line_end && text[q] == '[') {
                        const std::size_t rb = text.find(']', q + 1);
                        if (rb != std::string_view::npos && rb < line_end) {
                            q = rb + 1;
                            while (q < line_end && (text[q] == ' ' || text[q] == '\t')) ++q;
                        } else {
                            q = line_end;  // unclosed bracket -> reject
                        }
                    }
                    if (q < line_end && text[q] == '=') {
                        const std::string_view tok = text.substr(p, tok_end - p);
                        if (auto color = parse_color(tok); color.has_value()) {
                            const std::uint32_t bgr = use_rgb_format ? rgb_to_bgr(*color) : *color;
                            out.push_back(ColorMatch{p, tok_end - p, bgr});
                        }
                    }
                }
            }
        }

        pos = (nl == std::string_view::npos) ? text.size() : nl + 1;
    }
}

}  // namespace eal
