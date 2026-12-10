#pragma once

#include "scintilla_defs.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace eal {

// Platform-independent interface to a single Scintilla editor view.
// In production DLL builds, DirectScintillaView calls SciFnDirect directly.
// In unit tests, MockScintillaView backs this with an in-memory buffer.
class IScintillaView {
public:
    virtual ~IScintillaView() = default;

    [[nodiscard]] virtual sci::Sci_Position get_length() const = 0;
    [[nodiscard]] virtual sci::Sci_Position get_line_count() const = 0;
    [[nodiscard]] virtual sci::Sci_Position get_first_visible_line() const = 0;
    [[nodiscard]] virtual sci::Sci_Position get_lines_on_screen() const = 0;
    [[nodiscard]] virtual sci::Sci_Position doc_line_from_visible(sci::Sci_Position display_line) const = 0;
    [[nodiscard]] virtual sci::Sci_Position position_from_line(sci::Sci_Position doc_line) const = 0;
    [[nodiscard]] virtual sci::Sci_Position get_line_end_position(sci::Sci_Position doc_line) const = 0;
    [[nodiscard]] virtual sci::Sci_Position line_from_position(sci::Sci_Position pos) const = 0;
    [[nodiscard]] virtual sci::Sci_Position line_length(sci::Sci_Position doc_line) const = 0;
    [[nodiscard]] virtual sci::Sci_Position position_after(sci::Sci_Position pos) const = 0;
    [[nodiscard]] virtual int get_eol_mode() const = 0;
    [[nodiscard]] virtual int get_style_at(sci::Sci_Position pos) const = 0;

    // Contiguous zero-copy pointer into Scintilla's document buffer for [start, start + length).
    // Returns nullptr if length <= 0 or unavailable.
    [[nodiscard]] virtual const char* get_range_pointer(sci::Sci_Position start, sci::Sci_Position length) const = 0;

    // Indicator operations
    virtual void init_textfore_indicator(int indicator_id) = 0;
    virtual void set_indicator_current(int indicator_id) = 0;
    virtual void set_indicator_value(std::uint32_t bgr_color) = 0;
    virtual void indicator_clear_range(sci::Sci_Position start, sci::Sci_Position length) = 0;
    virtual void indicator_fill_range(sci::Sci_Position start, sci::Sci_Position length) = 0;

    // Regex / plain search via Scintilla's target API
    virtual void set_search_flags(int flags) = 0;
    [[nodiscard]] virtual sci::Sci_Position search_in_target(
        sci::Sci_Position start, sci::Sci_Position end, std::string_view pattern,
        sci::Sci_Position& match_end_out) = 0;
    [[nodiscard]] virtual std::string get_boost_regex_error() const = 0;

    // Annotations & EOL error styling
    virtual void set_style_fore_italic(int style_id, std::uint32_t bgr_color) = 0;
    virtual void clear_annotations() = 0;
    virtual void set_annotation(sci::Sci_Position line, int style_id, const char* text) = 0;
    virtual void clear_eol_annotations() = 0;
    virtual void set_eol_annotation(sci::Sci_Position line, int style_id, const char* text) = 0;

    // Navigation & editing (used for "Enhance current language")
    virtual void append_text(std::string_view text) = 0;
    virtual void scroll_to_line(sci::Sci_Position doc_line) = 0;
};

// Direct-function Scintilla view implementation (zero Win32 SendMessage overhead).
class DirectScintillaView final : public IScintillaView {
public:
    DirectScintillaView() = default;
    DirectScintillaView(sci::SciFnDirect fn, sci::sptr_t ptr) noexcept
        : fn_(fn), ptr_(ptr) {}

    void bind(sci::SciFnDirect fn, sci::sptr_t ptr) noexcept {
        fn_ = fn;
        ptr_ = ptr;
    }

    [[nodiscard]] bool is_valid() const noexcept { return fn_ != nullptr && ptr_ != 0; }

    [[nodiscard]] sci::Sci_Position get_length() const override;
    [[nodiscard]] sci::Sci_Position get_line_count() const override;
    [[nodiscard]] sci::Sci_Position get_first_visible_line() const override;
    [[nodiscard]] sci::Sci_Position get_lines_on_screen() const override;
    [[nodiscard]] sci::Sci_Position doc_line_from_visible(sci::Sci_Position display_line) const override;
    [[nodiscard]] sci::Sci_Position position_from_line(sci::Sci_Position doc_line) const override;
    [[nodiscard]] sci::Sci_Position get_line_end_position(sci::Sci_Position doc_line) const override;
    [[nodiscard]] sci::Sci_Position line_from_position(sci::Sci_Position pos) const override;
    [[nodiscard]] sci::Sci_Position line_length(sci::Sci_Position doc_line) const override;
    [[nodiscard]] sci::Sci_Position position_after(sci::Sci_Position pos) const override;
    [[nodiscard]] int get_eol_mode() const override;
    [[nodiscard]] int get_style_at(sci::Sci_Position pos) const override;
    [[nodiscard]] const char* get_range_pointer(sci::Sci_Position start, sci::Sci_Position length) const override;

    void init_textfore_indicator(int indicator_id) override;
    void set_indicator_current(int indicator_id) override;
    void set_indicator_value(std::uint32_t bgr_color) override;
    void indicator_clear_range(sci::Sci_Position start, sci::Sci_Position length) override;
    void indicator_fill_range(sci::Sci_Position start, sci::Sci_Position length) override;

    void set_search_flags(int flags) override;
    [[nodiscard]] sci::Sci_Position search_in_target(
        sci::Sci_Position start, sci::Sci_Position end, std::string_view pattern,
        sci::Sci_Position& match_end_out) override;
    [[nodiscard]] std::string get_boost_regex_error() const override;

    void set_style_fore_italic(int style_id, std::uint32_t bgr_color) override;
    void clear_annotations() override;
    void set_annotation(sci::Sci_Position line, int style_id, const char* text) override;
    void clear_eol_annotations() override;
    void set_eol_annotation(sci::Sci_Position line, int style_id, const char* text) override;

    void append_text(std::string_view text) override;
    void scroll_to_line(sci::Sci_Position doc_line) override;

private:
    inline sci::sptr_t call(unsigned int msg, sci::uptr_t wp = 0, sci::sptr_t lp = 0) const noexcept {
        return fn_ ? fn_(ptr_, msg, wp, lp) : 0;
    }

    sci::SciFnDirect fn_ = nullptr;
    sci::sptr_t ptr_ = 0;
};

}  // namespace eal
