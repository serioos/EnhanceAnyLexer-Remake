#pragma once

#include "config.hpp"
#include "fast_scanner.hpp"
#include "notepadpp_bridge.hpp"
#include "scintilla_bridge.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace eal {

// Per-view state for incremental viewport styling and zero-copy lexer binding.
struct ViewState {
    std::uintptr_t buffer_id = 0;
    const LexerConfig* lexer = nullptr;
    bool is_config_file = false;
    bool dirty = true;
    sci::Sci_Position styled_start = -1;
    sci::Sci_Position styled_end = -1;
    std::uint64_t styled_config_version = 0;

    void invalidate() noexcept {
        dirty = true;
        styled_start = -1;
        styled_end = -1;
    }
};

struct EngineStats {
    std::uint64_t style_passes = 0;
    std::uint64_t skipped_updates = 0;
    std::uint64_t incremental_passes = 0;
    std::uint64_t fast_matches = 0;
    std::uint64_t regex_matches = 0;
};

class PluginEngine {
public:
    PluginEngine(INotepadPP& npp, IScintillaView& view0, IScintillaView& view1);

    void set_disable_menu_cmd_id(int cmd_id) noexcept { disable_cmd_id_ = cmd_id; }

    // Lifecycle & Notification Handlers
    void on_ready();
    void on_shutdown();
    void on_file_saved(std::uintptr_t buffer_id);
    void on_config_file_saved();
    void on_buffer_activated(std::uintptr_t buffer_id);
    void on_language_changed(std::uintptr_t buffer_id);
    void on_update_ui(int view_idx, int updated_flags);
    void on_modified(int view_idx, sci::Sci_Position position, int modification_type);
    void on_margin_click(int view_idx);

    // Menu Commands
    void cmd_enhance_current_language();
    void cmd_open_config();
    void cmd_reload_config();
    void cmd_toggle_enabled();
    void cmd_about();

    // Accessors for testing / diagnostics
    [[nodiscard]] bool is_enabled() const noexcept { return plugin_enabled_; }
    [[nodiscard]] int indicator_id() const noexcept { return indicator_id_; }
    [[nodiscard]] const PluginConfig& config() const noexcept { return config_; }
    [[nodiscard]] const EngineStats& stats() const noexcept { return stats_; }
    [[nodiscard]] const ViewState& view_state(int idx) const noexcept { return views_[idx & 1]; }

    // Version helper exposed for unit testing
    [[nodiscard]] static bool supports_eol_annotations(std::uintptr_t npp_version) noexcept;
    [[nodiscard]] static bool supports_allocate_indicator(std::uintptr_t npp_version) noexcept;

private:
    void initialize_config();
    void refresh_view_lexers();
    void style_view(int view_idx, bool force_full);
    void style_range(IScintillaView& view, const LexerConfig* global_lexer,
                     const LexerConfig* lang_lexer,
                     sci::Sci_Position start_pos, sci::Sci_Position end_pos);
    void apply_lexer_rules(IScintillaView& view, const LexerConfig& lexer,
                           std::string_view buffer_sv, bool use_fast, bool text_is_ascii,
                           sci::Sci_Position start_pos, sci::Sci_Position end_pos,
                           std::uint32_t& last_color, bool& search_flags_set);
    void style_config_view(int view_idx, bool force_full);
    void highlight_live_config_match(int config_view_idx, sci::Sci_Position position);
    void clear_all_views();

    [[nodiscard]] std::pair<sci::Sci_Position, sci::Sci_Position>
    get_visible_range(const IScintillaView& view, int offset) const;

    [[nodiscard]] IScintillaView& view_at(int idx) noexcept { return idx == 0 ? view0_ : view1_; }
    [[nodiscard]] const IScintillaView& view_at(int idx) const noexcept { return idx == 0 ? view0_ : view1_; }

    INotepadPP& npp_;
    IScintillaView& view0_;
    IScintillaView& view1_;

    PluginConfig config_{};
    std::array<ViewState, 2> views_{};
    EngineStats stats_{};

    std::wstring plugin_config_dir_;
    std::wstring config_file_path_;
    std::wstring disable_flag_path_;

    std::uintptr_t npp_version_ = 0;
    int allocated_indicator_id_ = -1;
    int indicator_id_ = 0;
    bool indicator_initialized_ = false;
    int disable_cmd_id_ = 0;
    bool plugin_enabled_ = true;
    bool same_document_in_both_views_ = false;
    bool has_live_preview_annotations_ = false;

    // Track last live-preview target range so keystrokes don't clear entire 50 MB documents
    int live_preview_target_view_ = -1;
    sci::Sci_Position live_preview_start_ = 0;
    sci::Sci_Position live_preview_end_ = 0;

    // Reusable scratch buffers (zero heap allocations during hot styling passes)
    std::vector<MatchSpan> match_scratch_;
    std::vector<RuleMatchSpan> group_match_scratch_;
    std::vector<ColorMatch> color_scratch_;
};

}  // namespace eal
