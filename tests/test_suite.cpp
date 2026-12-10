#include "color_utils.hpp"
#include "config.hpp"
#include "fast_scanner.hpp"
#include "mock_editor.hpp"
#include "plugin_engine.hpp"
#include "style_mask.hpp"

#include <cassert>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

namespace {

int g_passed = 0;

#define CHECK(cond)                                                                      \
    do {                                                                                 \
        if (!(cond)) {                                                                   \
            std::fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #cond);       \
            std::exit(1);                                                                \
        }                                                                                \
        ++g_passed;                                                                      \
    } while (0)

void test_color_and_mask() {
    CHECK(eal::parse_color("0xff0050") == 0xff0050u);
    CHECK(eal::parse_color("#ff0050") == 0xff0050u);
    CHECK(eal::parse_color("#f0a") == 0xff00aau);
    CHECK(eal::parse_color("2550") == 2550u);
    CHECK(eal::parse_color("0") == 0u);
    CHECK(!eal::parse_color("0x1000000").has_value());
    CHECK(!eal::parse_color("16777216").has_value());
    CHECK(!eal::parse_color("notacolor").has_value());
    CHECK(eal::rgb_to_bgr(0x112233u) == 0x332211u);

    CHECK(eal::parse_int("-2147483648") == std::numeric_limits<int>::min());
    CHECK(eal::parse_int("2147483647") == std::numeric_limits<int>::max());
    CHECK(!eal::parse_int("2147483648").has_value());
    CHECK(eal::parse_uint64("5000000000") == 5000000000ULL);

    eal::StyleMask m;
    CHECK(m.none_set());
    m.set(0);
    m.set(63);
    m.set(64);
    m.set(255);
    CHECK(m.test(0) && m.test(63) && m.test(64) && m.test(255));
    CHECK(!m.test(1) && !m.test(128));
    CHECK((~m).test(1));
    CHECK(!(~m).test(64));
    m.set_all();
    CHECK(m.all_set());
}

void test_config_parser() {
    const std::string ini =
        "\xEF\xBB\xBF"  // UTF-8 BOM
        "; comment\r\n"
        "indicator_id = 9\r\n"  // outside any section -> must be ignored!
        "[global]\r\n"
        "indicator_id = 5\r\n"
        "offset = 10\r\n"
        "regex_error_style_id = 31\r\n"
        "regex_error_color = #112233\r\n"
        "use_rgb_format = 1\r\n"
        "fast_path = 1\r\n"
        "max_file_size = 5000000\r\n"
        "\r\n"
        "[Python]\r\n"
        "0x112233[3, 6] = \\b(self|cls)\\b\r\n"
        "#00bb00 = TODO\r\n"
        "0x445566 = (?:def)\\s+\\K\\w+\r\n"
        "0xff0000[1,2]junk = invalid_trailing\r\n"
        "excluded_styles = 1, 3, 6, 12\r\n"
        "[python]\r\n"  // duplicate section -> rules must be merged, not dropped!
        "0xabcdef = \\bNone\\b\r\n"
        "excluded_styles = 15\r\n";

    eal::PluginConfig cfg;
    eal::parse_config_text(ini, cfg);

    CHECK(cfg.global.indicator_id == 5);
    CHECK(cfg.global.offset == 10);
    CHECK(cfg.global.regex_error_style_id == 31);
    CHECK(cfg.global.use_rgb_format == true);
    CHECK(cfg.global.regex_error_color == 0x332211u);
    CHECK(cfg.global.max_file_size == 5000000u);

    const auto* py = cfg.find_lexer("python");
    CHECK(py != nullptr);
    CHECK(py->rules.size() == 4);

    CHECK(py->rules[0].kind == eal::RuleKind::WordList);
    CHECK(py->rules[0].bgr_color == 0x332211u);
    CHECK(!py->rules[0].allowed_mask.test(1));
    CHECK(py->rules[0].allowed_mask.test(3));
    CHECK(py->rules[0].allowed_mask.test(6));
    CHECK(!py->rules[0].allowed_mask.test(12));
    CHECK(!py->rules[0].allowed_mask.test(15));
    CHECK(py->rules[0].allowed_mask.test(0));

    CHECK(py->rules[1].kind == eal::RuleKind::Literal);
    CHECK(py->rules[1].bgr_color == 0x00bb00u);
    CHECK(!py->rules[1].allowed_mask.test(3));

    CHECK(py->rules[2].kind == eal::RuleKind::ScintillaRegex);
    CHECK(py->rules[3].kind == eal::RuleKind::WordList);
    CHECK(py->rules[3].bgr_color == 0xefcdabu);

    // Default regex_error_color must NOT be byte-swapped when use_rgb_format=1 without override
    eal::PluginConfig cfg2;
    eal::parse_config_text("[global]\nuse_rgb_format=1\n", cfg2);
    CHECK(cfg2.global.regex_error_color == 0x756ce0u);
}

void test_global_rules_apply_everywhere() {
    eal::test::MockNotepadPP npp;
    eal::test::MockScintillaView v0, v1;

    v0.set_text("# Heading 1\n## Heading 2\nHello \"quoted\" {{user}} *\n");
    v0.first_visible_line = 0;
    v0.lines_on_screen = 20;

    // Document has "normal text" language, which has NO [normal text] section in config!
    npp.buf_langs[1] = "normal text";
    npp.buf_paths[1] = L"C:\\work\\notes.txt";
    npp.dirs[L"C:\\Npp\\config\\EnhanceAnyLexer"] = true;
    npp.files[L"C:\\Npp\\config\\EnhanceAnyLexer\\EnhanceAnyLexerConfig.ini"] =
        "[global]\n"
        "use_rgb_format=1\n"
        "#8100FF = ^#\\s.*$\n"
        "#FF7AD4 = ^##\\s.*$\n"
        "#AA99EE = \"[^\"\\r\\n]*\"\n"
        "#FFAAAA = \\{\\{user\\}\\}\n"
        "#8100FF  = \\*\n";

    eal::PluginEngine engine(npp, v0, v1);
    engine.on_ready();

    CHECK(engine.config().has_global_rules());
    CHECK(engine.config().global_lexer.rules.size() == 5);
    CHECK(engine.stats().style_passes == 1);
    CHECK(v0.fills.size() >= 3);
}

void test_fast_scanner() {
    eal::RegexRule r_lit;
    r_lit.pattern = "TODO";
    eal::classify_rule(r_lit);
    CHECK(r_lit.kind == eal::RuleKind::Literal);
    CHECK(!r_lit.case_sensitive);

    std::vector<eal::MatchSpan> out;
    eal::scan_literal("todo: fix TODO and ToDo!", r_lit, out);
    CHECK(out.size() == 3);
    CHECK(out[0].offset == 0 && out[0].length == 4);
    CHECK(out[1].offset == 10 && out[1].length == 4);
    CHECK(out[2].offset == 19 && out[2].length == 4);

    eal::RegexRule r_cs;
    r_cs.pattern = "(?-i)TODO";
    eal::classify_rule(r_cs);
    CHECK(r_cs.kind == eal::RuleKind::Literal);
    CHECK(r_cs.case_sensitive);
    out.clear();
    eal::scan_literal("todo: fix TODO and ToDo!", r_cs, out);
    CHECK(out.size() == 1 && out[0].offset == 10);

    eal::RegexRule r_words;
    r_words.pattern = "\\b(self|cls)\\b";
    eal::classify_rule(r_words);
    CHECK(r_words.kind == eal::RuleKind::WordList);
    out.clear();
    eal::scan_word_list("def foo(self, myself, CLS, cls_name): return self.x", r_words, out);
    CHECK(out.size() == 3);
    CHECK(out[0].offset == 8 && out[0].length == 4);
    CHECK(out[1].offset == 22 && out[1].length == 3);
    CHECK(out[2].offset == 45 && out[2].length == 4);

    // UTF-8 non-ASCII adjacency must not falsely match inside "üself" or "selfü"
    out.clear();
    eal::scan_word_list("\xC3\xBCself self\xC3\xBC self", r_words, out);
    CHECK(out.size() == 1);
    CHECK(out[0].offset == 14 && out[0].length == 4);
    CHECK(eal::has_non_ascii("\xC3\xBCself"));
    CHECK(!eal::has_non_ascii("pure ascii 1234567890"));

    // scan_config_colors must reject malformed lines with junk before '='
    std::vector<eal::ColorMatch> cmatches;
    eal::scan_config_colors(
        "; 0xff0000 = comment\n"
        "0xff0050[3,6] = \\d+\n"
        "0xff0050!junk = \\d+\n"
        "#123456 = foo\n"
        "255 = bar\n",
        true, cmatches);
    CHECK(cmatches.size() == 3);
    CHECK(cmatches[0].bgr_color == 0x5000ffu);
    CHECK(cmatches[1].bgr_color == 0x563412u);
    CHECK(cmatches[2].bgr_color == eal::rgb_to_bgr(255u));
}

void test_engine_caching_and_incremental_scroll() {
    eal::test::MockNotepadPP npp;
    eal::test::MockScintillaView v0, v1;

    std::string doc;
    for (int i = 0; i < 100; ++i) {
        doc += "def func_" + std::to_string(i) + "(self): return TODO\n";
    }
    v0.set_text(doc);
    v0.first_visible_line = 0;
    v0.lines_on_screen = 20;

    npp.buf_langs[1] = "python";
    npp.buf_paths[1] = L"C:\\work\\test.py";
    npp.dirs[L"C:\\Npp\\config\\EnhanceAnyLexer"] = true;
    npp.files[L"C:\\Npp\\config\\EnhanceAnyLexer\\EnhanceAnyLexerConfig.ini"] =
        "[global]\nindicator_id=0\nfast_path=1\n"
        "[python]\n"
        "0x00ff00 = \\b(self|cls)\\b\n"
        "0xff0000 = TODO\n";

    eal::PluginEngine engine(npp, v0, v1);
    engine.on_ready();

    CHECK(engine.indicator_id() == 12);
    CHECK(engine.stats().style_passes == 1);
    CHECK(v0.fills.size() == 42);

    const auto passes_before = engine.stats().style_passes;
    engine.on_update_ui(0, eal::sci::SC_UPDATE_SELECTION);
    engine.on_update_ui(0, eal::sci::SC_UPDATE_H_SCROLL);
    CHECK(engine.stats().style_passes == passes_before);
    CHECK(engine.stats().skipped_updates >= 2);

    // Scroll down 5 lines -> incremental delta styles only the 5 new lines
    v0.first_visible_line = 5;
    const auto fills_before_scroll = v0.fill_calls;
    engine.on_update_ui(0, eal::sci::SC_UPDATE_V_SCROLL);
    CHECK(engine.stats().incremental_passes == 1);
    CHECK(v0.fill_calls - fills_before_scroll == 10);

    // Scroll back up to line 0 -> covered by union [styled_start, styled_end], so 0 work!
    v0.first_visible_line = 0;
    const auto passes_before_back = engine.stats().style_passes;
    engine.on_update_ui(0, eal::sci::SC_UPDATE_V_SCROLL);
    CHECK(engine.stats().style_passes == passes_before_back);

    // Fold change via keyboard/menu (SC_MOD_CHANGEFOLD) must invalidate cached viewport
    engine.on_modified(0, 0, eal::sci::SC_MOD_CHANGEFOLD);
    CHECK(engine.view_state(0).dirty);
    engine.on_update_ui(0, eal::sci::SC_UPDATE_V_SCROLL);
    CHECK(engine.stats().style_passes == passes_before_back + 1);

    engine.cmd_toggle_enabled();
    CHECK(!engine.is_enabled());
    CHECK(v0.fills.empty());

    engine.cmd_toggle_enabled();
    CHECK(engine.is_enabled());
    CHECK(!v0.fills.empty());
}

void test_zero_length_regex_guard_and_live_preview() {
    eal::test::MockNotepadPP npp;
    eal::test::MockScintillaView v0, v1;

    v0.set_text("hello world\nfoo bar\n");
    v0.styles[0] = 5;

    npp.single_view = false;
    npp.buf_langs[1] = "text";
    npp.buf_paths[1] = L"C:\\work\\notes.txt";
    // Test case-insensitive path matching (lowercase drive + filename casing)
    npp.buf_paths[2] = L"c:\\npp\\config\\enhanceanylexer\\enhanceanylexerconfig.ini";
    npp.dirs[L"C:\\Npp\\config\\EnhanceAnyLexer"] = true;
    npp.files[L"C:\\Npp\\config\\EnhanceAnyLexer\\EnhanceAnyLexerConfig.ini"] =
        "[global]\nfast_path=0\n"
        "[text]\n"
        "0x00ff00 = a*\n"
        "excluded_styles = 5\n";

    eal::PluginEngine engine(npp, v0, v1);
    engine.on_ready();
    CHECK(engine.stats().style_passes >= 1);
    CHECK(engine.view_state(1).is_config_file);

    // 1. Live preview of a VALID rule on a CRLF line must match "hello" (not "hello\r\n")!
    v1.set_text("[text]\r\n0x00ff00 = hello\r\n0xff0050 = bar\r\n");
    engine.on_modified(1, 12, eal::sci::SC_MOD_INSERTTEXT);
    CHECK(v0.fills.size() == 1);
    CHECK(v0.fills[0].start == 0 && v0.fills[0].length == 5);
    CHECK(v0.annotations.count(0) == 1);  // style 5 is in excluded_styles
    CHECK(engine.view_state(0).dirty);    // target view invalidated after preview

    // 2. Live preview of an INVALID regex must show EOL annotation
    v1.set_text("[text]\r\n0xff0050[3, 6] = [unclosed(\r\n");
    engine.on_modified(1, 12, eal::sci::SC_MOD_INSERTTEXT);
    CHECK(v1.eol_annotations.count(1) == 1);
    CHECK(!v1.eol_annotations[1].empty());
}

void test_version_checks_and_merged_word_groups() {
    // Notepad++ version checks (pre-8.4.1 unpadded and 8.4.1+ zero-padded)
    CHECK(!eal::PluginEngine::supports_eol_annotations((8u << 16) | 20u));   // 8.2.0
    CHECK(eal::PluginEngine::supports_eol_annotations((8u << 16) | 21u));    // 8.2.1 (unpadded)
    CHECK(eal::PluginEngine::supports_eol_annotations((8u << 16) | 33u));    // 8.3.3 (unpadded)
    CHECK(eal::PluginEngine::supports_eol_annotations((8u << 16) | 4u));     // 8.4.0 (unpadded)
    CHECK(eal::PluginEngine::supports_eol_annotations((8u << 16) | 410u));   // 8.4.1 (padded)
    CHECK(eal::PluginEngine::supports_eol_annotations((8u << 16) | 560u));   // 8.5.6 (padded)
    CHECK(eal::PluginEngine::supports_eol_annotations((9u << 16) | 0u));     // 9.0

    CHECK(!eal::PluginEngine::supports_allocate_indicator((8u << 16) | 550u));  // 8.5.5
    CHECK(eal::PluginEngine::supports_allocate_indicator((8u << 16) | 560u));   // 8.5.6
    CHECK(eal::PluginEngine::supports_allocate_indicator((9u << 16) | 0u));     // 9.0

    // Merged WordList group single-pass scanning with later-rule precedence
    eal::PluginConfig cfg;
    eal::parse_config_text(
        "[global]\nfast_path=1\n"
        "[py]\n"
        "0x111111 = \\b(alpha|beta)\\b\n"
        "0x222222 = \\b(beta|gamma)\\b\n",
        cfg);
    const auto* py = cfg.find_lexer("py");
    CHECK(py != nullptr);
    CHECK(py->word_groups.size() == 1);

    std::vector<eal::RuleMatchSpan> gm;
    eal::scan_merged_word_group("alpha beta gamma", py->word_groups[0], gm);
    CHECK(gm.size() == 3);
    CHECK(gm[0].rule_idx == 0);
    CHECK(gm[1].rule_idx == 1);  // later rule wins for "beta"
    CHECK(gm[2].rule_idx == 1);
}

void test_enhance_current_language_avoids_comment() {
    eal::test::MockNotepadPP npp;
    eal::test::MockScintillaView v0, v1;

    npp.single_view = false;
    npp.current_view = 0;
    npp.buf_langs[1] = "python";
    npp.buf_paths[1] = L"C:\\work\\app.py";
    npp.dirs[L"C:\\Npp\\config\\EnhanceAnyLexer"] = true;
    const std::string cfg_text =
        "; Example:\r\n"
        "; [python]\r\n"
        "[global]\r\n"
        "fast_path=1\r\n"
        "[python]\r\n"
        "0x00ff00 = self\r\n";
    npp.files[L"C:\\Npp\\config\\EnhanceAnyLexer\\EnhanceAnyLexerConfig.ini"] = cfg_text;

    eal::PluginEngine engine(npp, v0, v1);
    engine.on_ready();

    // Put config text in active view (simulating open_document)
    v0.set_text(cfg_text);
    engine.cmd_enhance_current_language();
    // Must scroll to line 4 ("[python]"), NOT line 1 ("; [python]")!
    CHECK(v0.first_visible_line == 4);
}

}  // namespace

int main() {
    test_color_and_mask();
    test_config_parser();
    test_global_rules_apply_everywhere();
    test_fast_scanner();
    test_engine_caching_and_incremental_scroll();
    test_zero_length_regex_guard_and_live_preview();
    test_version_checks_and_merged_word_groups();
    test_enhance_current_language_avoids_comment();

    std::printf("ALL %d ASSERTIONS PASSED!\n", g_passed);
    return 0;
}
