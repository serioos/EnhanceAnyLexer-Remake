#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace eal {

// Converts 0xRRGGBB <-> 0xBBGGRR (Win32 COLORREF).
[[nodiscard]] constexpr std::uint32_t rgb_to_bgr(std::uint32_t rgb) noexcept {
    const std::uint32_t r = (rgb >> 16) & 0xFFu;
    const std::uint32_t g = (rgb >> 8) & 0xFFu;
    const std::uint32_t b = rgb & 0xFFu;
    return (b << 16) | (g << 8) | r;
}

// Zero-allocation color parser supporting:
//   - Hex with 0x / 0X prefix (e.g., 0xff0050)
//   - Hex with # prefix (e.g., #ff0050, or 3-digit shorthand #f05 -> #ff0055)
//   - Pure decimal (e.g., 2550, 0..16777215)
// Returns std::nullopt on invalid input or out-of-range (> 0xFFFFFF).
[[nodiscard]] constexpr std::optional<std::uint32_t> parse_color(std::string_view sv) noexcept {
    // Trim leading/trailing ASCII whitespace
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t')) sv.remove_prefix(1);
    while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t')) sv.remove_suffix(1);
    if (sv.empty()) return std::nullopt;

    bool is_hex = false;
    bool is_hash = false;
    if (sv.front() == '#') {
        is_hex = true;
        is_hash = true;
        sv.remove_prefix(1);
    } else if (sv.size() >= 2 && sv[0] == '0' && (sv[1] == 'x' || sv[1] == 'X')) {
        is_hex = true;
        sv.remove_prefix(2);
    }

    if (sv.empty()) return std::nullopt;

    if (is_hex) {
        if (sv.size() > 6) return std::nullopt;
        std::uint32_t val = 0;
        for (char c : sv) {
            std::uint32_t digit = 0;
            if (c >= '0' && c <= '9') {
                digit = static_cast<std::uint32_t>(c - '0');
            } else if (c >= 'a' && c <= 'f') {
                digit = static_cast<std::uint32_t>(c - 'a' + 10);
            } else if (c >= 'A' && c <= 'F') {
                digit = static_cast<std::uint32_t>(c - 'A' + 10);
            } else {
                return std::nullopt;
            }
            val = (val << 4) | digit;
        }
        // Support 3-digit CSS hex shorthand like #f0a -> #ff00aa
        if (is_hash && sv.size() == 3) {
            const std::uint32_t c1 = (val >> 8) & 0xFu;
            const std::uint32_t c2 = (val >> 4) & 0xFu;
            const std::uint32_t c3 = val & 0xFu;
            val = (c1 << 20) | (c1 << 16) | (c2 << 12) | (c2 << 8) | (c3 << 4) | c3;
        }
        return val;
    }

    // Decimal
    std::uint32_t val = 0;
    for (char c : sv) {
        if (c < '0' || c > '9') return std::nullopt;
        val = val * 10u + static_cast<std::uint32_t>(c - '0');
        if (val > 0xFFFFFFu) return std::nullopt;
    }
    return val;
}

// Parse a non-negative integer (trimmed).
[[nodiscard]] constexpr std::optional<int> parse_int(std::string_view sv) noexcept {
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t')) sv.remove_prefix(1);
    while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t')) sv.remove_suffix(1);
    if (sv.empty()) return std::nullopt;

    bool neg = false;
    if (sv.front() == '-') {
        neg = true;
        sv.remove_prefix(1);
        if (sv.empty()) return std::nullopt;
    }

    std::int64_t val = 0;
    for (char c : sv) {
        if (c < '0' || c > '9') return std::nullopt;
        val = val * 10 + (c - '0');
        if (val > 2147483647LL) return std::nullopt;
    }
    return static_cast<int>(neg ? -val : val);
}

}  // namespace eal
