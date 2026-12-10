#pragma once

#include <cstddef>
#include <cstdint>

namespace eal::sci {

using uptr_t = std::uintptr_t;
using sptr_t = std::intptr_t;
using Sci_Position = std::intptr_t;
using SciFnDirect = sptr_t (*)(sptr_t ptr, unsigned int iMessage, uptr_t wParam, sptr_t lParam);

struct NotifyHeader {
    void* hwndFrom;
    uptr_t idFrom;
    unsigned int code;
};

struct SCNotification {
    NotifyHeader nmhdr;
    Sci_Position position;
    int ch;
    int modifiers;
    int modificationType;
    const char* text;
    Sci_Position length;
    Sci_Position linesAdded;
    int message;
    uptr_t wParam;
    sptr_t lParam;
    Sci_Position line;
    int foldLevelNow;
    int foldLevelPrev;
    int margin;
    int listType;
    int x;
    int y;
    int token;
    Sci_Position annotationLinesAdded;
    int updated;
    int listCompletionMethod;
    int characterSource;
};

// Scintilla messages
inline constexpr unsigned int SCI_GETLENGTH                = 2006;
inline constexpr unsigned int SCI_GETSTYLEAT               = 2010;
inline constexpr unsigned int SCI_GOTOLINE                 = 2024;
inline constexpr unsigned int SCI_GETEOLMODE               = 2030;
inline constexpr unsigned int SCI_STYLESETFORE             = 2051;
inline constexpr unsigned int SCI_STYLESETITALIC           = 2054;
inline constexpr unsigned int SCI_INDICSETSTYLE            = 2080;
inline constexpr unsigned int SCI_INDICSETFORE             = 2082;
inline constexpr unsigned int SCI_GETLINEENDPOSITION       = 2136;
inline constexpr unsigned int SCI_GETFIRSTVISIBLELINE      = 2152;
inline constexpr unsigned int SCI_GETLINE                  = 2153;
inline constexpr unsigned int SCI_GETLINECOUNT             = 2154;
inline constexpr unsigned int SCI_LINEFROMPOSITION         = 2166;
inline constexpr unsigned int SCI_POSITIONFROMLINE         = 2167;
inline constexpr unsigned int SCI_GETDIRECTFUNCTION        = 2184;
inline constexpr unsigned int SCI_GETDIRECTPOINTER         = 2185;
inline constexpr unsigned int SCI_SETTARGETSTART           = 2190;
inline constexpr unsigned int SCI_SETTARGETEND             = 2192;
inline constexpr unsigned int SCI_GETTARGETEND             = 2193;
inline constexpr unsigned int SCI_SEARCHINTARGET           = 2197;
inline constexpr unsigned int SCI_SETSEARCHFLAGS           = 2198;
inline constexpr unsigned int SCI_VISIBLEFROMDOCLINE       = 2220;
inline constexpr unsigned int SCI_DOCLINEFROMVISIBLE       = 2221;
inline constexpr unsigned int SCI_ENSUREVISIBLEENFORCEPOLICY = 2234;
inline constexpr unsigned int SCI_APPENDTEXT               = 2282;
inline constexpr unsigned int SCI_LINELENGTH               = 2350;
inline constexpr unsigned int SCI_LINESONSCREEN            = 2370;
inline constexpr unsigned int SCI_SETVISIBLEPOLICY         = 2394;
inline constexpr unsigned int SCI_POSITIONAFTER            = 2418;
inline constexpr unsigned int SCI_SETINDICATORCURRENT      = 2500;
inline constexpr unsigned int SCI_SETINDICATORVALUE        = 2502;
inline constexpr unsigned int SCI_INDICATORFILLRANGE       = 2504;
inline constexpr unsigned int SCI_INDICATORCLEARRANGE      = 2505;
inline constexpr unsigned int SCI_INDICSETALPHA            = 2523;
inline constexpr unsigned int SCI_ANNOTATIONSETTEXT        = 2540;
inline constexpr unsigned int SCI_ANNOTATIONSETSTYLE       = 2542;
inline constexpr unsigned int SCI_ANNOTATIONSETVISIBLE     = 2548;
inline constexpr unsigned int SCI_ANNOTATIONCLEARALL       = 2547;
inline constexpr unsigned int SCI_INDICSETOUTLINEALPHA     = 2558;
inline constexpr unsigned int SCI_GETRANGEPOINTER          = 2643;
inline constexpr unsigned int SCI_INDICSETFLAGS            = 2684;
inline constexpr unsigned int SCI_EOLANNOTATIONSETTEXT     = 2740;
inline constexpr unsigned int SCI_EOLANNOTATIONSETSTYLE    = 2742;
inline constexpr unsigned int SCI_EOLANNOTATIONCLEARALL    = 2744;
inline constexpr unsigned int SCI_EOLANNOTATIONSETVISIBLE  = 2745;
inline constexpr unsigned int SCI_GETBOOSTREGEXERRMSG      = 5000;

// EOL modes
inline constexpr int SC_EOL_CRLF = 0;
inline constexpr int SC_EOL_CR   = 1;
inline constexpr int SC_EOL_LF   = 2;

// Search flags
inline constexpr int SCFIND_MATCHCASE = 0x00000004;
inline constexpr int SCFIND_REGEXP    = 0x00200000;
inline constexpr int SCFIND_POSIX     = 0x00400000;

// Indicator constants
inline constexpr int INDIC_ROUNDBOX           = 7;
inline constexpr int INDIC_TEXTFORE           = 17;
inline constexpr int SC_INDICVALUEBIT         = 0x01000000;
inline constexpr int SC_INDICFLAG_VALUEFORE   = 1;

// Caret / visibility constants
inline constexpr int CARET_EVEN               = 0x08;
inline constexpr int CARET_JUMPS              = 0x10;

// Annotation constants
inline constexpr int ANNOTATION_BOXED           = 2;
inline constexpr int EOLANNOTATION_ANGLE_CIRCLE = 0x102;

// Notifications
inline constexpr unsigned int SCN_UPDATEUI    = 2007;
inline constexpr unsigned int SCN_MODIFIED    = 2008;
inline constexpr unsigned int SCN_MARGINCLICK = 2010;

// Modification & update flags
inline constexpr int SC_MOD_INSERTTEXT        = 0x01;
inline constexpr int SC_MOD_DELETETEXT        = 0x02;
inline constexpr int SC_MOD_CHANGEFOLD        = 0x08;
inline constexpr int SC_UPDATE_CONTENT        = 0x01;
inline constexpr int SC_UPDATE_SELECTION      = 0x02;
inline constexpr int SC_UPDATE_V_SCROLL       = 0x04;
inline constexpr int SC_UPDATE_H_SCROLL       = 0x08;

}  // namespace eal::sci
