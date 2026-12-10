#pragma once

#include "notepadpp_bridge.hpp"
#include "scintilla_bridge.hpp"

#include <algorithm>
#include <cstdint>
#include <map>
#include <regex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace eal::test {

struct IndicatorFill {
    int indicator_id;
    std::uint32_t bgr_color;
    sci::Sci_Position start;
    sci::Sci_Position length;
};

class MockScintillaView final : public IScintillaView {
public:
    std::string text;
    std::vector<int> styles;  // per-byte lexer style ID (defaults to 0 if shorter than text)
    sci::Sci_Position first_visible_line = 0;
    sci::Sci_Position lines_on_screen = 40;
    int eol_mode = sci::SC_EOL_CRLF;

    int current_indicator = 0;
    std::uint32_t current_indicator_value = 0;
    int search_flags = 0;
    std::string fake_boost_error;
    bool simulate_regex_error = false;

    std::vector<IndicatorFill> fills;
    std::map<sci::Sci_Position, std::string> annotations;
    std::map<sci::Sci_Position, std::string> eol_annotations;

    // Telemetry counters
    std::uint64_t fill_calls = 0;
    std::uint64_t clear_calls = 0;
    std::uint64_t search_calls = 0;
    std::uint64_t style_at_calls = 0;

    void set_text(std::string s) {
        text = std::move(s);
        styles.assign(text.size(), 0);
        rebuild_line_starts();
    }

    void rebuild_line_starts() {
        line_starts_.clear();
        line_starts_.push_back(0);
        for (std::size_t i = 0; i < text.size(); ++i) {
            if (text[i] == '\n') {
                line_starts_.push_back(static_cast<sci::Sci_Position>(i + 1));
            }
        }
    }

    sci::Sci_Position get_length() const override { return static_cast<sci::Sci_Position>(text.size()); }
    sci::Sci_Position get_line_count() const override { return static_cast<sci::Sci_Position>(line_starts_.size()); }
    sci::Sci_Position get_first_visible_line() const override { return first_visible_line; }
    sci::Sci_Position get_lines_on_screen() const override { return lines_on_screen; }
    sci::Sci_Position doc_line_from_visible(sci::Sci_Position display_line) const override {
        return std::clamp<sci::Sci_Position>(display_line, 0, std::max<sci::Sci_Position>(0, get_line_count() - 1));
    }

    sci::Sci_Position position_from_line(sci::Sci_Position doc_line) const override {
        if (line_starts_.empty()) return 0;
        const auto idx = std::clamp<std::size_t>(static_cast<std::size_t>(std::max<sci::Sci_Position>(0, doc_line)),
                                                 0, line_starts_.size() - 1);
        return line_starts_[idx];
    }

    sci::Sci_Position get_line_end_position(sci::Sci_Position doc_line) const override {
        if (line_starts_.empty()) return 0;
        const std::size_t idx = std::clamp<std::size_t>(
            static_cast<std::size_t>(std::max<sci::Sci_Position>(0, doc_line)),
            0, line_starts_.size() - 1);
        if (idx + 1 < line_starts_.size()) {
            sci::Sci_Position end = line_starts_[idx + 1] - 1;
            if (end > line_starts_[idx] && text[static_cast<std::size_t>(end - 1)] == '\r') --end;
            return end;
        }
        return static_cast<sci::Sci_Position>(text.size());
    }

    sci::Sci_Position line_from_position(sci::Sci_Position pos) const override {
        auto it = std::upper_bound(line_starts_.begin(), line_starts_.end(), pos);
        if (it == line_starts_.begin()) return 0;
        return static_cast<sci::Sci_Position>(std::distance(line_starts_.begin(), it) - 1);
    }

    sci::Sci_Position line_length(sci::Sci_Position doc_line) const override {
        if (line_starts_.empty() || doc_line < 0 ||
            static_cast<std::size_t>(doc_line) >= line_starts_.size()) {
            return 0;
        }
        const std::size_t idx = static_cast<std::size_t>(doc_line);
        const sci::Sci_Position s = line_starts_[idx];
        const sci::Sci_Position e = (idx + 1 < line_starts_.size())
                                        ? line_starts_[idx + 1]
                                        : static_cast<sci::Sci_Position>(text.size());
        return e - s;
    }

    sci::Sci_Position position_after(sci::Sci_Position pos) const override {
        if (pos < 0) return 0;
        std::size_t p = static_cast<std::size_t>(pos);
        if (p >= text.size()) return static_cast<sci::Sci_Position>(text.size());
        ++p;
        // Skip UTF-8 continuation bytes (10xxxxxx)
        while (p < text.size() && (static_cast<unsigned char>(text[p]) & 0xC0u) == 0x80u) {
            ++p;
        }
        return static_cast<sci::Sci_Position>(p);
    }

    int get_eol_mode() const override { return eol_mode; }

    int get_style_at(sci::Sci_Position pos) const override {
        ++const_cast<MockScintillaView*>(this)->style_at_calls;
        if (pos < 0 || static_cast<std::size_t>(pos) >= styles.size()) return 0;
        return styles[static_cast<std::size_t>(pos)] & 0xFF;
    }

    const char* get_range_pointer(sci::Sci_Position start, sci::Sci_Position length) const override {
        if (start < 0 || length <= 0 || static_cast<std::size_t>(start + length) > text.size()) {
            return nullptr;
        }
        return text.data() + start;
    }

    void init_textfore_indicator(int indicator_id) override { initialized_indicator = indicator_id; }
    void set_indicator_current(int indicator_id) override { current_indicator = indicator_id; }
    void set_indicator_value(std::uint32_t bgr_color) override { current_indicator_value = bgr_color & 0xFFFFFFu; }

    void indicator_clear_range(sci::Sci_Position start, sci::Sci_Position length) override {
        ++clear_calls;
        if (length <= 0) return;
        const sci::Sci_Position end = start + length;
        std::vector<IndicatorFill> next;
        next.reserve(fills.size());
        for (const auto& f : fills) {
            if (f.indicator_id != current_indicator) {
                next.push_back(f);
                continue;
            }
            const sci::Sci_Position f_end = f.start + f.length;
            if (f_end <= start || f.start >= end) {
                next.push_back(f);
            } else {
                // Trim partially overlapping fills
                if (f.start < start) {
                    next.push_back(IndicatorFill{f.indicator_id, f.bgr_color, f.start, start - f.start});
                }
                if (f_end > end) {
                    next.push_back(IndicatorFill{f.indicator_id, f.bgr_color, end, f_end - end});
                }
            }
        }
        fills = std::move(next);
    }

    void indicator_fill_range(sci::Sci_Position start, sci::Sci_Position length) override {
        ++fill_calls;
        fills.push_back(IndicatorFill{current_indicator, current_indicator_value, start, length});
    }

    void set_search_flags(int flags) override { search_flags = flags; }

    sci::Sci_Position search_in_target(
        sci::Sci_Position start, sci::Sci_Position end, std::string_view pattern,
        sci::Sci_Position& match_end_out) override {
        ++search_calls;
        if (simulate_regex_error) {
            match_end_out = -1;
            return -2;
        }
        if (start < 0 || end > static_cast<sci::Sci_Position>(text.size()) || start > end) {
            match_end_out = -1;
            return -1;
        }
        const std::string slice = text.substr(static_cast<std::size_t>(start),
                                              static_cast<std::size_t>(end - start));
        if ((search_flags & sci::SCFIND_REGEXP) == 0) {
            const std::size_t pos = slice.find(pattern);
            if (pos == std::string::npos) {
                match_end_out = -1;
                return -1;
            }
            match_end_out = start + static_cast<sci::Sci_Position>(pos + pattern.size());
            return start + static_cast<sci::Sci_Position>(pos);
        }

        try {
            auto flags = std::regex_constants::ECMAScript;
            if ((search_flags & sci::SCFIND_MATCHCASE) == 0) {
                flags |= std::regex_constants::icase;
            }
            std::regex re(pattern.begin(), pattern.end(), flags);
            std::smatch m;
            if (std::regex_search(slice, m, re)) {
                const sci::Sci_Position found = start + static_cast<sci::Sci_Position>(m.position(0));
                match_end_out = found + static_cast<sci::Sci_Position>(m.length(0));
                return found;
            }
            match_end_out = -1;
            return -1;
        } catch (const std::regex_error& e) {
            fake_boost_error = e.what();
            match_end_out = -1;
            return -2;
        }
    }

    std::string get_boost_regex_error() const override { return fake_boost_error; }

    void set_style_fore_italic(int style_id, std::uint32_t bgr_color) override {
        last_error_style_id = style_id;
        last_error_color = bgr_color;
    }

    void clear_annotations() override { annotations.clear(); }
    void set_annotation(sci::Sci_Position line, int /*style_id*/, const char* msg) override {
        annotations[line] = msg ? msg : "";
    }
    void clear_eol_annotations() override { eol_annotations.clear(); }
    void set_eol_annotation(sci::Sci_Position line, int /*style_id*/, const char* msg) override {
        eol_annotations[line] = msg ? msg : "";
    }

    void append_text(std::string_view extra) override {
        text.append(extra.data(), extra.size());
        styles.resize(text.size(), 0);
        rebuild_line_starts();
    }

    void scroll_to_line(sci::Sci_Position doc_line) override { first_visible_line = doc_line; }

    int initialized_indicator = -1;
    int last_error_style_id = -1;
    std::uint32_t last_error_color = 0;

private:
    std::vector<sci::Sci_Position> line_starts_{0};
};

class MockNotepadPP final : public INotepadPP {
public:
    int current_view = 0;
    std::uintptr_t active_buf[2] = {1, 2};
    bool single_view = true;
    std::uintptr_t npp_version = (8u << 16) | 560u;  // Notepad++ 8.5.6 (0x80230)
    int allocated_indicator = 12;
    bool allow_allocate_indicator = true;
    std::wstring config_dir = L"C:\\Npp\\config";

    std::unordered_map<std::uintptr_t, std::string> buf_langs;
    std::unordered_map<std::uintptr_t, std::wstring> buf_paths;
    std::map<std::wstring, std::string> files;
    std::map<std::wstring, bool> dirs;
    std::map<int, bool> menu_checks;
    std::vector<std::wstring> messages;
    int move_to_other_view_calls = 0;

    int get_current_view() const override { return current_view; }
    std::uintptr_t get_current_buffer_id() const override { return active_buf[current_view & 1]; }
    std::pair<std::uintptr_t, std::uintptr_t> get_active_buffer_ids() const override {
        return {active_buf[0], active_buf[1]};
    }
    std::string get_language_name(std::uintptr_t buffer_id) const override {
        if (auto it = buf_langs.find(buffer_id); it != buf_langs.end()) return it->second;
        return {};
    }
    std::wstring get_buffer_filename(std::uintptr_t buffer_id) const override {
        if (auto it = buf_paths.find(buffer_id); it != buf_paths.end()) return it->second;
        return {};
    }
    std::wstring get_plugin_config_dir() const override { return config_dir; }
    std::uintptr_t get_notepad_version() const override { return npp_version; }
    bool is_single_view() const override { return single_view; }
    bool allocate_indicator(int& out_indicator_id) const override {
        if (!allow_allocate_indicator) return false;
        out_indicator_id = allocated_indicator;
        return true;
    }

    void open_document(const std::wstring& path) const override {
        auto* self = const_cast<MockNotepadPP*>(this);
        self->buf_paths[99] = path;
        self->active_buf[self->current_view & 1] = 99;
    }
    void move_to_other_view() const override {
        ++const_cast<MockNotepadPP*>(this)->move_to_other_view_calls;
    }
    void check_menu(int cmd_id, bool checked) const override {
        const_cast<MockNotepadPP*>(this)->menu_checks[cmd_id] = checked;
    }
    void show_message_box(const std::wstring& title, const std::wstring& text, bool /*is_error*/) const override {
        const_cast<MockNotepadPP*>(this)->messages.push_back(title + L": " + text);
    }

    bool path_exists(const std::wstring& path) const override {
        return files.count(path) > 0 || dirs.count(path) > 0;
    }
    bool create_directory(const std::wstring& path) const override {
        const_cast<MockNotepadPP*>(this)->dirs[path] = true;
        return true;
    }
    bool read_file_utf8(const std::wstring& path, std::string& out) const override {
        auto it = files.find(path);
        if (it == files.end()) return false;
        out = it->second;
        return true;
    }
    bool write_file_utf8(const std::wstring& path, std::string_view content) const override {
        const_cast<MockNotepadPP*>(this)->files[path] = std::string(content);
        return true;
    }
    bool remove_file(const std::wstring& path) const override {
        return const_cast<MockNotepadPP*>(this)->files.erase(path) > 0;
    }
};

}  // namespace eal::test
