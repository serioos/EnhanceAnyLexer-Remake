#pragma once

#include <array>
#include <cstdint>

namespace eal {

// 256-bit style mask for O(1), branchless style ID lookup (Scintilla style IDs are 0..255).
// Fits in 32 bytes (half a cache line).
struct StyleMask {
    std::array<std::uint64_t, 4> words{0, 0, 0, 0};

    constexpr void clear() noexcept {
        words = {0, 0, 0, 0};
    }

    constexpr void set_all() noexcept {
        words = {~std::uint64_t{0}, ~std::uint64_t{0}, ~std::uint64_t{0}, ~std::uint64_t{0}};
    }

    constexpr void set(int style_id) noexcept {
        if (style_id >= 0 && style_id < 256) {
            const auto idx = static_cast<unsigned>(style_id);
            words[idx >> 6] |= (std::uint64_t{1} << (idx & 63u));
        }
    }

    constexpr void reset(int style_id) noexcept {
        if (style_id >= 0 && style_id < 256) {
            const auto idx = static_cast<unsigned>(style_id);
            words[idx >> 6] &= ~(std::uint64_t{1} << (idx & 63u));
        }
    }

    [[nodiscard]] constexpr bool test(int style_id) const noexcept {
        const auto idx = static_cast<unsigned>(style_id) & 0xFFu;
        return ((words[idx >> 6] >> (idx & 63u)) & std::uint64_t{1}) != 0;
    }

    [[nodiscard]] constexpr bool all_set() const noexcept {
        return (words[0] & words[1] & words[2] & words[3]) == ~std::uint64_t{0};
    }

    [[nodiscard]] constexpr bool none_set() const noexcept {
        return (words[0] | words[1] | words[2] | words[3]) == 0;
    }

    [[nodiscard]] constexpr StyleMask operator~() const noexcept {
        return StyleMask{{~words[0], ~words[1], ~words[2], ~words[3]}};
    }

    [[nodiscard]] constexpr StyleMask operator|(const StyleMask& rhs) const noexcept {
        return StyleMask{{words[0] | rhs.words[0], words[1] | rhs.words[1],
                          words[2] | rhs.words[2], words[3] | rhs.words[3]}};
    }

    [[nodiscard]] constexpr bool operator==(const StyleMask& rhs) const noexcept = default;
};

}  // namespace eal
