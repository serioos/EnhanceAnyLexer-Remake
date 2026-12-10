#pragma once

#include <cstdint>

namespace eal::npp {

inline constexpr int NB_CHAR = 64;

using PFUNCPLUGINCMD = void (*)();

struct ShortcutKey {
    bool isCtrl;
    bool isAlt;
    bool isShift;
    unsigned char key;
};

struct FuncItem {
    wchar_t itemName[NB_CHAR];
    PFUNCPLUGINCMD pFunc;
    int cmdID;
    bool init2Check;
    ShortcutKey* pShKey;
};

struct NppData {
    void* nppHandle;
    void* scintillaMainHandle;
    void* scintillaSecondHandle;
};

struct CommunicationInfo {
    long internalMsg;
    const wchar_t* srcModuleName;
    void* info;
};

// WM_USER = 0x0400 = 1024
inline constexpr unsigned int WM_USER_VAL = 0x0400;
inline constexpr unsigned int NPPMSG = WM_USER_VAL + 1000;

inline constexpr unsigned int NPPM_GETCURRENTDOCINDEX      = NPPMSG + 23;
inline constexpr unsigned int NPPM_SETMENUITEMCHECK        = NPPMSG + 40;
inline constexpr unsigned int NPPM_GETPLUGINSCONFIGDIR     = NPPMSG + 46;
inline constexpr unsigned int NPPM_MSGTOPLUGIN             = NPPMSG + 47;
inline constexpr unsigned int NPPM_MENUCOMMAND             = NPPMSG + 48;
inline constexpr unsigned int NPPM_GETNPPVERSION           = NPPMSG + 50;
inline constexpr unsigned int NPPM_GETFULLPATHFROMBUFFERID = NPPMSG + 58;
inline constexpr unsigned int NPPM_GETBUFFERIDFROMPOS      = NPPMSG + 59;
inline constexpr unsigned int NPPM_GETCURRENTBUFFERID      = NPPMSG + 60;
inline constexpr unsigned int NPPM_GETBUFFERLANGTYPE       = NPPMSG + 64;
inline constexpr unsigned int NPPM_DOOPEN                  = NPPMSG + 77;
inline constexpr unsigned int NPPM_GETLANGUAGENAME         = NPPMSG + 83;
inline constexpr unsigned int NPPM_GETCURRENTVIEW          = NPPMSG + 88;
inline constexpr unsigned int NPPM_ALLOCATEINDICATOR       = NPPMSG + 113;

// Notepad++ menu command IDs
inline constexpr std::intptr_t IDM_VIEW_GOTO_ANOTHER_VIEW  = 10001;

// Notepad++ notifications
inline constexpr unsigned int NPPN_FIRST           = 1000;
inline constexpr unsigned int NPPN_READY           = NPPN_FIRST + 1;
inline constexpr unsigned int NPPN_FILESAVED       = NPPN_FIRST + 8;
inline constexpr unsigned int NPPN_SHUTDOWN        = NPPN_FIRST + 9;
inline constexpr unsigned int NPPN_BUFFERACTIVATED = NPPN_FIRST + 10;
inline constexpr unsigned int NPPN_LANGCHANGED     = NPPN_FIRST + 11;

// Inter-plugin communication message IDs
inline constexpr long EAL_MSG_CONFIG_SAVED = 1;

}  // namespace eal::npp
