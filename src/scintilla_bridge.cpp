#include "scintilla_bridge.hpp"

namespace eal {

sci::Sci_Position DirectScintillaView::get_length() const {
    return static_cast<sci::Sci_Position>(call(sci::SCI_GETLENGTH));
}

sci::Sci_Position DirectScintillaView::get_line_count() const {
    return static_cast<sci::Sci_Position>(call(sci::SCI_GETLINECOUNT));
}

sci::Sci_Position DirectScintillaView::get_first_visible_line() const {
    return static_cast<sci::Sci_Position>(call(sci::SCI_GETFIRSTVISIBLELINE));
}

sci::Sci_Position DirectScintillaView::get_lines_on_screen() const {
    return static_cast<sci::Sci_Position>(call(sci::SCI_LINESONSCREEN));
}

sci::Sci_Position DirectScintillaView::doc_line_from_visible(sci::Sci_Position display_line) const {
    return static_cast<sci::Sci_Position>(
        call(sci::SCI_DOCLINEFROMVISIBLE, static_cast<sci::uptr_t>(display_line)));
}

sci::Sci_Position DirectScintillaView::position_from_line(sci::Sci_Position doc_line) const {
    return static_cast<sci::Sci_Position>(
        call(sci::SCI_POSITIONFROMLINE, static_cast<sci::uptr_t>(doc_line)));
}

sci::Sci_Position DirectScintillaView::get_line_end_position(sci::Sci_Position doc_line) const {
    return static_cast<sci::Sci_Position>(
        call(sci::SCI_GETLINEENDPOSITION, static_cast<sci::uptr_t>(doc_line)));
}

sci::Sci_Position DirectScintillaView::line_from_position(sci::Sci_Position pos) const {
    return static_cast<sci::Sci_Position>(
        call(sci::SCI_LINEFROMPOSITION, static_cast<sci::uptr_t>(pos)));
}

sci::Sci_Position DirectScintillaView::line_length(sci::Sci_Position doc_line) const {
    return static_cast<sci::Sci_Position>(
        call(sci::SCI_LINELENGTH, static_cast<sci::uptr_t>(doc_line)));
}

sci::Sci_Position DirectScintillaView::position_after(sci::Sci_Position pos) const {
    const sci::Sci_Position next = static_cast<sci::Sci_Position>(
        call(sci::SCI_POSITIONAFTER, static_cast<sci::uptr_t>(pos)));
    return (next > pos) ? next : (pos + 1);
}

int DirectScintillaView::get_eol_mode() const {
    return static_cast<int>(call(sci::SCI_GETEOLMODE));
}

int DirectScintillaView::get_style_at(sci::Sci_Position pos) const {
    return static_cast<int>(call(sci::SCI_GETSTYLEAT, static_cast<sci::uptr_t>(pos))) & 0xFF;
}

const char* DirectScintillaView::get_range_pointer(sci::Sci_Position start, sci::Sci_Position length) const {
    if (length <= 0) return nullptr;
    return reinterpret_cast<const char*>(
        call(sci::SCI_GETRANGEPOINTER,
             static_cast<sci::uptr_t>(start),
             static_cast<sci::sptr_t>(length)));
}

void DirectScintillaView::init_textfore_indicator(int indicator_id) {
    call(sci::SCI_INDICSETSTYLE, static_cast<sci::uptr_t>(indicator_id), sci::INDIC_TEXTFORE);
    call(sci::SCI_INDICSETFLAGS, static_cast<sci::uptr_t>(indicator_id), sci::SC_INDICFLAG_VALUEFORE);
}

void DirectScintillaView::set_indicator_current(int indicator_id) {
    call(sci::SCI_SETINDICATORCURRENT, static_cast<sci::uptr_t>(indicator_id));
}

void DirectScintillaView::set_indicator_value(std::uint32_t bgr_color) {
    call(sci::SCI_SETINDICATORVALUE,
         static_cast<sci::uptr_t>((bgr_color & 0xFFFFFFu) | static_cast<std::uint32_t>(sci::SC_INDICVALUEBIT)));
}

void DirectScintillaView::indicator_clear_range(sci::Sci_Position start, sci::Sci_Position length) {
    if (length <= 0) return;
    call(sci::SCI_INDICATORCLEARRANGE,
         static_cast<sci::uptr_t>(start),
         static_cast<sci::sptr_t>(length));
}

void DirectScintillaView::indicator_fill_range(sci::Sci_Position start, sci::Sci_Position length) {
    if (length <= 0) return;
    call(sci::SCI_INDICATORFILLRANGE,
         static_cast<sci::uptr_t>(start),
         static_cast<sci::sptr_t>(length));
}

void DirectScintillaView::set_search_flags(int flags) {
    call(sci::SCI_SETSEARCHFLAGS, static_cast<sci::uptr_t>(flags));
}

sci::Sci_Position DirectScintillaView::search_in_target(
    sci::Sci_Position start, sci::Sci_Position end, std::string_view pattern,
    sci::Sci_Position& match_end_out) {
    call(sci::SCI_SETTARGETSTART, static_cast<sci::uptr_t>(start));
    call(sci::SCI_SETTARGETEND, static_cast<sci::uptr_t>(end));
    const sci::Sci_Position found = static_cast<sci::Sci_Position>(
        call(sci::SCI_SEARCHINTARGET,
             static_cast<sci::uptr_t>(pattern.size()),
             reinterpret_cast<sci::sptr_t>(pattern.data())));
    if (found >= 0) {
        match_end_out = static_cast<sci::Sci_Position>(call(sci::SCI_GETTARGETEND));
    } else {
        match_end_out = -1;
    }
    return found;
}

std::string DirectScintillaView::get_boost_regex_error() const {
    char buf[512]{};
    call(sci::SCI_GETBOOSTREGEXERRMSG, sizeof(buf) - 1, reinterpret_cast<sci::sptr_t>(buf));
    buf[sizeof(buf) - 1] = '\0';
    return std::string(buf);
}

void DirectScintillaView::set_style_fore_italic(int style_id, std::uint32_t bgr_color) {
    call(sci::SCI_STYLESETFORE, static_cast<sci::uptr_t>(style_id),
         static_cast<sci::sptr_t>(bgr_color & 0xFFFFFFu));
    call(sci::SCI_STYLESETITALIC, static_cast<sci::uptr_t>(style_id), 1);
}

void DirectScintillaView::clear_annotations() {
    call(sci::SCI_ANNOTATIONCLEARALL);
}

void DirectScintillaView::set_annotation(sci::Sci_Position line, int style_id, const char* text) {
    call(sci::SCI_ANNOTATIONSETTEXT, static_cast<sci::uptr_t>(line), reinterpret_cast<sci::sptr_t>(text));
    call(sci::SCI_ANNOTATIONSETSTYLE, static_cast<sci::uptr_t>(line), style_id);
    call(sci::SCI_ANNOTATIONSETVISIBLE, sci::ANNOTATION_BOXED);
}

void DirectScintillaView::clear_eol_annotations() {
    call(sci::SCI_EOLANNOTATIONCLEARALL);
}

void DirectScintillaView::set_eol_annotation(sci::Sci_Position line, int style_id, const char* text) {
    call(sci::SCI_EOLANNOTATIONSETTEXT, static_cast<sci::uptr_t>(line), reinterpret_cast<sci::sptr_t>(text));
    call(sci::SCI_EOLANNOTATIONSETSTYLE, static_cast<sci::uptr_t>(line), style_id);
    call(sci::SCI_EOLANNOTATIONSETVISIBLE, sci::EOLANNOTATION_ANGLE_CIRCLE);
}

void DirectScintillaView::append_text(std::string_view text) {
    if (text.empty()) return;
    call(sci::SCI_APPENDTEXT,
         static_cast<sci::uptr_t>(text.size()),
         reinterpret_cast<sci::sptr_t>(text.data()));
}

void DirectScintillaView::scroll_to_line(sci::Sci_Position doc_line) {
    call(sci::SCI_SETVISIBLEPOLICY, sci::CARET_JUMPS | sci::CARET_EVEN);
    call(sci::SCI_ENSUREVISIBLEENFORCEPOLICY, static_cast<sci::uptr_t>(doc_line));
    call(sci::SCI_GOTOLINE, static_cast<sci::uptr_t>(doc_line));
}

}  // namespace eal
