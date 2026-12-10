#include "plugin_engine.hpp"

#include "version.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace eal {

namespace {

inline constexpr std::uintptr_t kNppVersionAllocateIndicator = 0x80230;  // Notepad++ 8.5.6+
inline constexpr std::uintptr_t kNppVersionEolAnnotation     = 0x80021;  // Notepad++ 8.2.1+
inline constexpr int kLivePreviewLineMargin                  = 200;

[[nodiscard]] std::wstring join_path(const std::wstring& dir, const wchar_t* name) {
    if (dir.empty()) return name;
    if (dir.back() == L'\\' || dir.back() == L'/') return dir + name;
    return dir + L'\\' + name;
}

[[nodiscard]] std::wstring utf8_to_wide_ascii(std::string_view sv) {
    std::wstring out;
    out.reserve(sv.size());
    for (unsigned char c : sv) {
        out.push_back(static_cast<wchar_t>(c));
    }
    return out;
}

}  // namespace

PluginEngine::PluginEngine(INotepadPP& npp, IScintillaView& view0, IScintillaView& view1) noexcept
    : npp_(npp), view0_(view0), view1_(view1) {
    match_scratch_.reserve(256);
    color_scratch_.reserve(64);
}

void PluginEngine::on_ready() {
    npp_version_ = npp_.get_notepad_version();
    plugin_config_dir_ = join_path(npp_.get_plugin_config_dir(), L"EnhanceAnyLexer");

    if (!npp_.path_exists(plugin_config_dir_)) {
        if (!npp_.create_directory(plugin_config_dir_)) {
            npp_.show_message_box(L"EnhanceAnyLexer Error",
                                  L"Unable to create plugin configuration directory:\n" + plugin_config_dir_,
                                  true);
            return;
        }
    }

    config_file_path_ = join_path(plugin_config_dir_, L"EnhanceAnyLexerConfig.ini");
    disable_flag_path_ = join_path(plugin_config_dir_, L"EnhanceAnyLexer_disabled");

    if (npp_.path_exists(disable_flag_path_)) {
        plugin_enabled_ = false;
        npp_.check_menu(disable_cmd_id_, true);
    } else {
        plugin_enabled_ = true;
        npp_.check_menu(disable_cmd_id_, false);
    }

    if (npp_version_ >= kNppVersionAllocateIndicator) {
        int id = -1;
        if (npp_.allocate_indicator(id) && id >= 0) {
            allocated_indicator_id_ = id;
        }
    }

    initialize_config();
}

void PluginEngine::on_shutdown() {
    if (disable_flag_path_.empty()) return;
    if (!plugin_enabled_) {
        (void)npp_.write_file_utf8(disable_flag_path_, "");
    } else if (npp_.path_exists(disable_flag_path_)) {
        (void)npp_.remove_file(disable_flag_path_);
    }
}

void PluginEngine::initialize_config() {
    if (!npp_.path_exists(config_file_path_)) {
        if (!npp_.write_file_utf8(config_file_path_, default_config_template())) {
            npp_.show_message_box(L"EnhanceAnyLexer Error",
                                  L"Unable to create configuration file:\n" + config_file_path_,
                                  true);
            return;
        }
    }

    std::string content;
    if (npp_.read_file_utf8(config_file_path_, content)) {
        parse_config_text(content, config_);
    }

    // Prefer Notepad++-allocated indicator ID; fall back to configured ID.
    indicator_id_ = (allocated_indicator_id_ >= 0)
                        ? allocated_indicator_id_
                        : config_.global.indicator_id;

    // Configure indicator and error style on both views (without touching indicator_id + 1!).
    for (int v = 0; v < 2; ++v) {
        auto& view = view_at(v);
        view.init_textfore_indicator(indicator_id_);
        view.set_style_fore_italic(config_.global.regex_error_style_id,
                                   config_.global.regex_error_color);
        views_[v].invalidate();
    }

    refresh_view_lexers();

    if (plugin_enabled_) {
        style_view(0, true);
        if (!npp_.is_single_view()) {
            style_view(1, true);
        }
    }
}

void PluginEngine::refresh_view_lexers() {
    const auto [id0, id1] = npp_.get_active_buffer_ids();
    same_document_in_both_views_ = (id0 != 0 && id0 == id1);

    const std::uintptr_t ids[2] = {id0, id1};
    for (int v = 0; v < 2; ++v) {
        auto& st = views_[v];
        const bool buf_changed = (st.buffer_id != ids[v]);
        st.buffer_id = ids[v];

        const bool was_config = st.is_config_file;
        st.is_config_file = (ids[v] != 0) && (npp_.get_buffer_filename(ids[v]) == config_file_path_);

        if (st.is_config_file) {
            st.lexer = nullptr;
            view_at(v).set_style_fore_italic(config_.global.regex_error_style_id,
                                             config_.global.regex_error_color);
        } else {
            if (was_config) {
                view_at(v).clear_eol_annotations();
            }
            const std::string lang = (ids[v] != 0) ? npp_.get_language_name(ids[v]) : std::string{};
            const LexerConfig* next_lexer = config_.find_lexer(lang);
            if (next_lexer != st.lexer || buf_changed) {
                st.lexer = next_lexer;
                st.invalidate();
            }
        }
        if (buf_changed || was_config != st.is_config_file) {
            st.invalidate();
        }
    }
}

void PluginEngine::on_file_saved(std::uintptr_t buffer_id) {
    if (buffer_id != 0 && npp_.get_buffer_filename(buffer_id) == config_file_path_) {
        on_config_file_saved();
    }
}

void PluginEngine::on_config_file_saved() {
    initialize_config();
}

void PluginEngine::on_buffer_activated(std::uintptr_t buffer_id) {
    if (!plugin_enabled_) return;

    const int active_view = npp_.get_current_view() == 1 ? 1 : 0;
    const bool is_cfg = (buffer_id != 0) && (npp_.get_buffer_filename(buffer_id) == config_file_path_);

    if (!is_cfg) {
        auto& view = view_at(active_view);
        view.clear_annotations();
    }

    refresh_view_lexers();
    views_[active_view].invalidate();
    style_view(active_view, true);
}

void PluginEngine::on_language_changed(std::uintptr_t /*buffer_id*/) {
    if (!plugin_enabled_) return;
    refresh_view_lexers();
    for (int v = 0; v < 2; ++v) {
        if (views_[v].dirty) {
            style_view(v, true);
        }
    }
}

void PluginEngine::on_update_ui(int view_idx, int updated_flags) {
    if (!plugin_enabled_) return;
    view_idx = (view_idx == 1) ? 1 : 0;

    // Cloned view guard: skip content/styling echo notifications on the inactive clone,
    // while still allowing independent scrolling of the inactive view.
    if ((npp_.get_current_view() != view_idx) &&
        same_document_in_both_views_ &&
        ((updated_flags & sci::SC_UPDATE_CONTENT) != 0)) {
        ++stats_.skipped_updates;
        return;
    }

    auto& st = views_[view_idx];
    const bool has_any_rules = config_.has_global_rules() || (st.lexer != nullptr && !st.lexer->rules.empty());
    if (!st.is_config_file && !has_any_rules) {
        ++stats_.skipped_updates;
        return;
    }

    const bool content_changed = (updated_flags & sci::SC_UPDATE_CONTENT) != 0;
    const bool v_scrolled      = (updated_flags & sci::SC_UPDATE_V_SCROLL) != 0;
    const bool force_all       = (updated_flags < 0);  // e.g. margin click / fold change

    // Ignore pure caret movement (SC_UPDATE_SELECTION) and horizontal scrolling
    // (SC_UPDATE_H_SCROLL) when the viewport is already clean.
    if (!st.dirty && !content_changed && !v_scrolled && !force_all) {
        ++stats_.skipped_updates;
        return;
    }

    if (st.is_config_file) {
        style_config_view(view_idx, content_changed || force_all || st.dirty);
    } else {
        style_view(view_idx, content_changed || force_all || st.dirty);
    }
}

void PluginEngine::on_modified(int view_idx, sci::Sci_Position position, int modification_type) {
    if (!plugin_enabled_) return;
    view_idx = (view_idx == 1) ? 1 : 0;

    const bool text_changed = (modification_type & (sci::SC_MOD_INSERTTEXT | sci::SC_MOD_DELETETEXT)) != 0;
    if (!text_changed) return;

    views_[view_idx].dirty = true;
    if (same_document_in_both_views_) {
        views_[1 - view_idx].dirty = true;
    }

    if (views_[view_idx].is_config_file && !npp_.is_single_view()) {
        highlight_live_config_match(view_idx, position);
    }
}

void PluginEngine::on_margin_click(int view_idx) {
    if (!plugin_enabled_) return;
    view_idx = (view_idx == 1) ? 1 : 0;
    views_[view_idx].invalidate();
    on_update_ui(view_idx, -1);
}

std::pair<sci::Sci_Position, sci::Sci_Position>
PluginEngine::get_visible_range(const IScintillaView& view, int offset) const {
    const sci::Sci_Position line_count = view.get_line_count();
    if (line_count <= 0) return {0, 0};

    const sci::Sci_Position first_vis = view.get_first_visible_line();
    const sci::Sci_Position lines_on_screen = view.get_lines_on_screen();

    sci::Sci_Position first_doc = view.doc_line_from_visible(first_vis);
    sci::Sci_Position last_doc = view.doc_line_from_visible(first_vis + lines_on_screen);

    if (first_doc < 0) first_doc = 0;
    if (last_doc >= line_count) last_doc = line_count - 1;
    if (last_doc < first_doc) last_doc = first_doc;

    if (offset > 0) {
        first_doc = (first_doc > offset) ? (first_doc - offset) : 0;
        last_doc = std::min(line_count - 1, last_doc + static_cast<sci::Sci_Position>(offset));
    }

    const sci::Sci_Position start_pos = view.position_from_line(first_doc);
    const sci::Sci_Position end_pos = view.get_line_end_position(last_doc);
    if (end_pos <= start_pos) return {0, 0};
    return {start_pos, end_pos};
}

void PluginEngine::style_view(int view_idx, bool force_full) {
    auto& st = views_[view_idx];
    if (st.is_config_file) {
        style_config_view(view_idx, force_full);
        return;
    }

    const LexerConfig* global_lex = config_.has_global_rules() ? &config_.global_lexer : nullptr;
    const LexerConfig* lang_lex = (st.lexer && !st.lexer->rules.empty()) ? st.lexer : nullptr;
    if (!global_lex && !lang_lex) return;

    auto& view = view_at(view_idx);
    if (config_.global.max_file_size > 0) {
        const sci::Sci_Position doc_len = view.get_length();
        if (doc_len > static_cast<sci::Sci_Position>(config_.global.max_file_size)) {
            ++stats_.skipped_updates;
            return;
        }
    }

    const auto [start_pos, end_pos] = get_visible_range(view, config_.global.offset);
    if (end_pos <= start_pos) return;

    // Incremental viewport optimization
    if (!force_full && !st.dirty && st.styled_config_version == config_.version &&
        st.styled_start >= 0 && st.styled_end >= st.styled_start) {
        if (start_pos >= st.styled_start && end_pos <= st.styled_end) {
            ++stats_.skipped_updates;
            return;
        }

        if (start_pos < st.styled_end && end_pos > st.styled_start) {
            ++stats_.incremental_passes;
            if (start_pos < st.styled_start) {
                style_range(view, global_lex, lang_lex, start_pos, st.styled_start);
            }
            if (end_pos > st.styled_end) {
                const sci::Sci_Position next_line = view.line_from_position(st.styled_end) + 1;
                const sci::Sci_Position delta_start =
                    (next_line < view.get_line_count())
                        ? std::max(st.styled_end, view.position_from_line(next_line))
                        : st.styled_end;
                if (end_pos > delta_start) {
                    style_range(view, global_lex, lang_lex, delta_start, end_pos);
                }
            }
            st.styled_start = start_pos;
            st.styled_end = end_pos;
            return;
        }
    }

    style_range(view, global_lex, lang_lex, start_pos, end_pos);
    st.dirty = false;
    st.styled_start = start_pos;
    st.styled_end = end_pos;
    st.styled_config_version = config_.version;
}

void PluginEngine::style_range(IScintillaView& view, const LexerConfig* global_lexer,
                               const LexerConfig* lang_lexer,
                               sci::Sci_Position start_pos, sci::Sci_Position end_pos) {
    const sci::Sci_Position range_len = end_pos - start_pos;
    if (range_len <= 0) return;

    ++stats_.style_passes;

    // Set indicator current ONCE per styling pass
    view.set_indicator_current(indicator_id_);
    view.indicator_clear_range(start_pos, range_len);

    const bool any_fast = (global_lexer && global_lexer->has_fast_rules) ||
                          (lang_lexer && lang_lexer->has_fast_rules);
    const bool any_regex = (global_lexer && global_lexer->has_regex_rules) ||
                           (lang_lexer && lang_lexer->has_regex_rules);

    std::string_view buffer_sv;
    const bool use_fast = config_.global.fast_path && any_fast;
    if (use_fast) {
        if (const char* ptr = view.get_range_pointer(start_pos, range_len); ptr != nullptr) {
            buffer_sv = std::string_view(ptr, static_cast<std::size_t>(range_len));
        }
    }

    if (any_regex || !use_fast || buffer_sv.empty()) {
        view.set_search_flags(sci::SCFIND_REGEXP | sci::SCFIND_POSIX);
    }

    std::uint32_t last_color = 0xFFFFFFFFu;
    if (global_lexer) {
        apply_lexer_rules(view, *global_lexer, buffer_sv, use_fast, start_pos, end_pos, last_color);
    }
    if (lang_lexer) {
        apply_lexer_rules(view, *lang_lexer, buffer_sv, use_fast, start_pos, end_pos, last_color);
    }
}

void PluginEngine::apply_lexer_rules(IScintillaView& view, const LexerConfig& lexer,
                                     std::string_view buffer_sv, bool use_fast,
                                     sci::Sci_Position start_pos, sci::Sci_Position end_pos,
                                     std::uint32_t& last_color) {
    auto apply_color = [&](std::uint32_t bgr) {
        if (bgr != last_color) {
            view.set_indicator_value(bgr);
            last_color = bgr;
        }
    };

    for (const auto& rule : lexer.rules) {
        if (rule.skip_rule || rule.pattern.empty()) continue;

        const bool run_fast = use_fast && !buffer_sv.empty() && rule.kind != RuleKind::ScintillaRegex;
        if (run_fast) {
            match_scratch_.clear();
            if (rule.kind == RuleKind::Literal) {
                scan_literal(buffer_sv, rule, match_scratch_);
            } else {
                scan_word_list(buffer_sv, rule, match_scratch_);
            }

            if (match_scratch_.empty()) continue;
            apply_color(rule.bgr_color);

            for (const auto& m : match_scratch_) {
                const sci::Sci_Position match_pos = start_pos + static_cast<sci::Sci_Position>(m.offset);
                if (rule.allow_all_styles || rule.allowed_mask.test(view.get_style_at(match_pos))) {
                    view.indicator_fill_range(match_pos, static_cast<sci::Sci_Position>(m.length));
                    ++stats_.fast_matches;
                }
            }
            continue;
        }

        // Full Boost.Regex path via Scintilla (100% compatible with \K, lookbehinds, Unicode, etc.)
        sci::Sci_Position search_pos = start_pos;
        bool color_set = false;

        while (search_pos < end_pos) {
            sci::Sci_Position match_end = 0;
            const sci::Sci_Position found_pos = view.search_in_target(
                search_pos, end_pos, rule.pattern, match_end);

            if (found_pos < 0 || found_pos >= end_pos) break;

            if (match_end <= found_pos) {
                search_pos = found_pos + 1;
                continue;
            }

            const sci::Sci_Position clamped_end = std::min(match_end, end_pos);
            const sci::Sci_Position match_len = clamped_end - found_pos;
            if (match_len > 0) {
                if (rule.allow_all_styles || rule.allowed_mask.test(view.get_style_at(found_pos))) {
                    if (!color_set) {
                        apply_color(rule.bgr_color);
                        color_set = true;
                    }
                    view.indicator_fill_range(found_pos, match_len);
                    ++stats_.regex_matches;
                }
            }

            search_pos = clamped_end;
        }
    }
}

void PluginEngine::style_config_view(int view_idx, bool force_full) {
    auto& st = views_[view_idx];
    auto& view = view_at(view_idx);

    const auto [start_pos, end_pos] = get_visible_range(view, 0);
    if (end_pos <= start_pos) return;

    if (!force_full && !st.dirty && st.styled_config_version == config_.version &&
        start_pos == st.styled_start && end_pos == st.styled_end) {
        ++stats_.skipped_updates;
        return;
    }

    const sci::Sci_Position range_len = end_pos - start_pos;
    const char* ptr = view.get_range_pointer(start_pos, range_len);
    if (!ptr) return;

    ++stats_.style_passes;
    view.set_indicator_current(indicator_id_);
    view.indicator_clear_range(start_pos, range_len);

    color_scratch_.clear();
    scan_config_colors(std::string_view(ptr, static_cast<std::size_t>(range_len)),
                       config_.global.use_rgb_format, color_scratch_);

    for (const auto& cm : color_scratch_) {
        view.set_indicator_value(cm.bgr_color);
        view.indicator_fill_range(start_pos + static_cast<sci::Sci_Position>(cm.offset),
                                  static_cast<sci::Sci_Position>(cm.length));
    }

    st.dirty = false;
    st.styled_start = start_pos;
    st.styled_end = end_pos;
    st.styled_config_version = config_.version;
}

void PluginEngine::highlight_live_config_match(int config_view_idx, sci::Sci_Position position) {
    auto& cfg_view = view_at(config_view_idx);
    auto& target_view = view_at(1 - config_view_idx);

    const sci::Sci_Position line = cfg_view.line_from_position(position);
    const sci::Sci_Position line_start = cfg_view.position_from_line(line);
    const sci::Sci_Position line_len = cfg_view.line_length(line);

    const sci::Sci_Position target_len = target_view.get_length();
    target_view.set_indicator_current(indicator_id_);
    if (target_len > 0) {
        target_view.indicator_clear_range(0, target_len);
    }
    target_view.clear_annotations();
    cfg_view.clear_eol_annotations();

    if (line_len <= 0) return;
    const char* line_ptr = cfg_view.get_range_pointer(line_start, line_len);
    if (!line_ptr) return;

    ParsedRuleLine parsed{};
    if (!parse_rule_line(std::string_view(line_ptr, static_cast<std::size_t>(line_len)),
                         config_.global.use_rgb_format, parsed)) {
        return;
    }

    const auto [scan_start, scan_end] = get_visible_range(target_view, kLivePreviewLineMargin);
    if (scan_end <= scan_start) return;

    target_view.set_search_flags(sci::SCFIND_REGEXP | sci::SCFIND_POSIX);
    target_view.set_indicator_current(indicator_id_);
    target_view.set_indicator_value(parsed.bgr_color);

    sci::Sci_Position search_pos = scan_start;
    while (search_pos < scan_end) {
        sci::Sci_Position match_end = 0;
        const sci::Sci_Position found_pos = target_view.search_in_target(
            search_pos, scan_end, parsed.regex, match_end);

        if (found_pos == -2) {
            if (npp_version_ >= kNppVersionEolAnnotation) {
                const std::string err = target_view.get_boost_regex_error();
                if (!err.empty()) {
                    cfg_view.set_eol_annotation(line, config_.global.regex_error_style_id, err.c_str());
                }
            }
            return;
        }
        if (found_pos < 0 || found_pos >= scan_end) break;

        if (match_end <= found_pos) {
            search_pos = found_pos + 1;
            continue;
        }

        const sci::Sci_Position clamped_end = std::min(match_end, scan_end);
        target_view.indicator_fill_range(found_pos, clamped_end - found_pos);

        const int style_id = target_view.get_style_at(found_pos);
        if (style_id > 0 && !parsed.whitelist_mask.test(style_id)) {
            const sci::Sci_Position target_line = target_view.line_from_position(found_pos);
            char note[128];
            std::snprintf(note, sizeof(note),
                          "Style ID %d (excluded unless whitelisted or omitted from excluded_styles)",
                          style_id);
            target_view.set_annotation(target_line, config_.global.regex_error_style_id, note);
        }

        search_pos = clamped_end;
    }
}

void PluginEngine::clear_all_views() {
    for (int v = 0; v < 2; ++v) {
        auto& view = view_at(v);
        const sci::Sci_Position len = view.get_length();
        if (len > 0) {
            view.set_indicator_current(indicator_id_);
            view.indicator_clear_range(0, len);
        }
        views_[v].invalidate();
    }
}

void PluginEngine::cmd_open_config() {
    if (!npp_.path_exists(config_file_path_)) {
        npp_.show_message_box(L"EnhanceAnyLexer Error",
                              L"Configuration file not found:\n" + config_file_path_, true);
        return;
    }
    npp_.open_document(config_file_path_);
    npp_.move_to_other_view();
}

void PluginEngine::cmd_enhance_current_language() {
    const std::uintptr_t buf_id = npp_.get_current_buffer_id();
    const std::string current_lang = npp_.get_language_name(buf_id);

    if (!npp_.path_exists(config_file_path_)) {
        npp_.show_message_box(L"EnhanceAnyLexer Error",
                              L"Configuration file not found:\n" + config_file_path_, true);
        return;
    }

    const bool already_defined = (config_.find_lexer(current_lang) != nullptr);
    cmd_open_config();

    const std::uintptr_t active_buf = npp_.get_current_buffer_id();
    if (npp_.get_buffer_filename(active_buf) != config_file_path_) {
        npp_.show_message_box(L"EnhanceAnyLexer Error",
                              L"Unable to open configuration file:\n" + config_file_path_, true);
        return;
    }

    const int active_view_idx = npp_.get_current_view() == 1 ? 1 : 0;
    auto& active_view = view_at(active_view_idx);

    if (!already_defined) {
        std::string tmpl;
        tmpl.reserve(384);
        tmpl += "\n[";
        tmpl += current_lang;
        tmpl += "]\n"
                "; Each 3-digit number is styled with color 0xff0050 (recoloring style IDs 3 and 6).\n"
                "0xff0050[3, 6] = \\d{3}\n"
                "; Each word \"test\" is styled with color 0x00bb00 unless in excluded_styles.\n"
                "0x00bb00 = test\n"
                "; Check stylers.xml or your active theme XML for valid style IDs:\n"
                "excluded_styles = 1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,20,21,22,23\n";
        active_view.append_text(tmpl);
        const sci::Sci_Position last_line = std::max<sci::Sci_Position>(0, active_view.get_line_count() - 1);
        active_view.scroll_to_line(last_line);
    } else {
        const std::string needle = "[" + current_lang + "]";
        const sci::Sci_Position len = active_view.get_length();
        active_view.set_search_flags(0);
        sci::Sci_Position match_end = 0;
        const sci::Sci_Position found = active_view.search_in_target(0, len, needle, match_end);
        if (found >= 0) {
            active_view.scroll_to_line(active_view.line_from_position(found));
        }
    }
}

void PluginEngine::cmd_reload_config() {
    initialize_config();
}

void PluginEngine::cmd_toggle_enabled() {
    plugin_enabled_ = !plugin_enabled_;
    if (!plugin_enabled_) {
        clear_all_views();
        npp_.check_menu(disable_cmd_id_, true);
    } else {
        npp_.check_menu(disable_cmd_id_, false);
        refresh_view_lexers();
        style_view(0, true);
        if (!npp_.is_single_view()) {
            style_view(1, true);
        }
    }
}

void PluginEngine::cmd_about() {
    std::wstring text;
    text += utf8_to_wide_ascii(VER_PRODUCTNAME_STR);
    text += L" v";
    text += utf8_to_wide_ascii(VER_VERSION_STR);
    text += L"\n\nHigh-performance C++20 rewrite of EnhanceAnyLexer\n"
            L"Zero-GC | O(1) StyleBitmask | Incremental Viewport | Fast Direct-Memory Scanner\n\n"
            L"Original concept & plugin by Ekopalypse\n"
            L"Licensed under MIT";
    npp_.show_message_box(utf8_to_wide_ascii(VER_FILEDESCRIPTION_STR), text, false);
}

}  // namespace eal
