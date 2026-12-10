#include "color_utils.hpp"
#include "config.hpp"
#include "fast_scanner.hpp"
#include "mock_editor.hpp"
#include "plugin_engine.hpp"
#include "style_mask.hpp"

#include <cassert>
#include <cstdio>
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
        "excluded_styles = 1, 3, 6, 12\r\n";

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
    CHECK(py->rules.size() == 3);

    CHECK(py->rules[0].kind == eal::RuleKind::WordList);
    CHECK(py->rules[0].bgr_color == 0x332211u);
    CHECK(!py->rules[0].allowed_mask.test(1));
    CHECK(py->rules[0].allowed_mask.test(3));
    CHECK(py->rules[0].allowed_mask.test(6));
    CHECK(!py->rules[0].allowed_mask.test(12));
    CHECK(py->rules[0].allowed_mask.test(0));

    CHECK(py->rules[1].kind == eal::RuleKind::Literal);
    CHECK(py->rules[1].bgr_color == 0x00bb00u);
    CHECK(!py->rules[1].allowed_mask.test(3));

    CHECK(py->rules[2].kind == eal::RuleKind::ScintillaRegex);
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
    // Should match "quoted", {{user}}, * (and headings via regex)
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

    std::vector<eal::ColorMatch> cmatches;
    eal::scan_config_colors("; 0xff0000 = comment\n0xff0050[3,6] = \\d+\n#123456 = foo\n255 = bar\n",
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

    v0.first_visible_line = 5;
    const auto fills_before_scroll = v0.fill_calls;
    engine.on_update_ui(0, eal::sci::SC_UPDATE_V_SCROLL);
    CHECK(engine.stats().incremental_passes == 1);
    CHECK(v0.fill_calls - fills_before_scroll == 10);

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
    npp.buf_paths[2] = L"C:\\Npp\\config\\EnhanceAnyLexer\\EnhanceAnyLexerConfig.ini";
    npp.dirs[L"C:\\Npp\\config\\EnhanceAnyLexer"] = true;
    npp.files[L"C:\\Npp\\config\\EnhanceAnyLexer\\EnhanceAnyLexerConfig.ini"] =
        "[global]\nfast_path=0\n"
        "[text]\n"
        "0x00ff00 = a*\n";

    eal::PluginEngine engine(npp, v0, v1);
    engine.on_ready();
    CHECK(engine.stats().style_passes >= 1);

    v1.set_text("[text]\n0xff0050[3, 6] = [unclosed(\n");
    engine.on_modified(1, 10, eal::sci::SC_MOD_INSERTTEXT);
    CHECK(v1.eol_annotations.count(1) == 1);
    CHECK(!v1.eol_annotations[1].empty());
}

}  // namespace

int main() {
    test_color_and_mask();
    test_config_parser();
    test_global_rules_apply_everywhere();
    test_fast_scanner();
    test_engine_caching_and_incremental_scroll();
    test_zero_length_regex_guard_and_live_preview();

    std::printf("ALL %d ASSERTIONS PASSED!\n", g_passed);
    return 0;
}
