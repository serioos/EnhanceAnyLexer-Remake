#include "notepadpp_bridge.hpp"
#include "notepadpp_defs.hpp"
#include "plugin_engine.hpp"
#include "scintilla_bridge.hpp"
#include "scintilla_defs.hpp"
#include "version.h"

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <array>
#include <cwchar>
#include <memory>

namespace {

using namespace eal;

npp::NppData g_npp_data{};
Win32NotepadPP g_npp{};
DirectScintillaView g_view0{};
DirectScintillaView g_view1{};
std::unique_ptr<PluginEngine> g_engine;

constexpr int kFuncCount = 6;
constexpr int kDisableMenuIdx = 3;
std::array<npp::FuncItem, kFuncCount> g_funcs{};

void cmd_enhance_current_language() {
    try {
        if (g_engine) g_engine->cmd_enhance_current_language();
    } catch (...) {
    }
}

void cmd_open_config() {
    try {
        if (g_engine) g_engine->cmd_open_config();
    } catch (...) {
    }
}

void cmd_reload_config() {
    try {
        if (g_engine) g_engine->cmd_reload_config();
    } catch (...) {
    }
}

void cmd_toggle_enabled() {
    try {
        if (g_engine) g_engine->cmd_toggle_enabled();
    } catch (...) {
    }
}

void cmd_about() {
    try {
        if (g_engine) g_engine->cmd_about();
    } catch (...) {
    }
}

void set_menu_item(int idx, const wchar_t* name, npp::PFUNCPLUGINCMD fn) noexcept {
    auto& item = g_funcs[static_cast<std::size_t>(idx)];
    std::wcsncpy(item.itemName, name, npp::NB_CHAR - 1);
    item.itemName[npp::NB_CHAR - 1] = L'\0';
    item.pFunc = fn;
    item.cmdID = idx;
    item.init2Check = false;
    item.pShKey = nullptr;
}

void init_menu_items() noexcept {
    set_menu_item(0, L"Enhance current language", cmd_enhance_current_language);
    set_menu_item(1, L"Open configuration",       cmd_open_config);
    set_menu_item(2, L"Reload configuration",     cmd_reload_config);
    set_menu_item(3, L"Disable plugin",           cmd_toggle_enabled);
    set_menu_item(4, L"---",                      nullptr);
    set_menu_item(5, L"About",                    cmd_about);
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID lpReserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        ::DisableThreadLibraryCalls(hModule);
        init_menu_items();
    } else if (reason == DLL_PROCESS_DETACH) {
        // Only tear down heap objects on explicit FreeLibrary (lpReserved == nullptr),
        // not during process termination under the OS loader lock.
        if (lpReserved == nullptr) {
            g_engine.reset();
        }
    }
    return TRUE;
}

extern "C" {

__declspec(dllexport) BOOL isUnicode() {
    return TRUE;
}

__declspec(dllexport) const wchar_t* getName() {
    return L"EnhanceAnyLexer";
}

__declspec(dllexport) void setInfo(eal::npp::NppData nppData) {
    try {
        g_npp_data = nppData;
        g_npp.bind(nppData.nppHandle);

        auto bind_view = [](void* hwnd, DirectScintillaView& view) {
            if (!hwnd) return;
            const auto fn = reinterpret_cast<sci::SciFnDirect>(
                ::SendMessageW(static_cast<HWND>(hwnd), sci::SCI_GETDIRECTFUNCTION, 0, 0));
            const auto ptr = static_cast<sci::sptr_t>(
                ::SendMessageW(static_cast<HWND>(hwnd), sci::SCI_GETDIRECTPOINTER, 0, 0));
            view.bind(fn, ptr);
        };

        bind_view(nppData.scintillaMainHandle, g_view0);
        bind_view(nppData.scintillaSecondHandle, g_view1);

        g_engine = std::make_unique<PluginEngine>(g_npp, g_view0, g_view1);
        g_engine->set_disable_menu_cmd_id(g_funcs[kDisableMenuIdx].cmdID);
    } catch (...) {
        g_engine.reset();
    }
}

__declspec(dllexport) eal::npp::FuncItem* getFuncsArray(int* nbF) {
    if (nbF) *nbF = kFuncCount;
    return g_funcs.data();
}

__declspec(dllexport) void beNotified(eal::sci::SCNotification* notifyCode) {
    try {
        if (!notifyCode || !g_engine) return;

        void* const from = notifyCode->nmhdr.hwndFrom;
        if (from != g_npp_data.nppHandle &&
            from != g_npp_data.scintillaMainHandle &&
            from != g_npp_data.scintillaSecondHandle) {
            return;
        }

        const int view_idx = (from == g_npp_data.scintillaSecondHandle) ? 1 : 0;

        switch (notifyCode->nmhdr.code) {
            case npp::NPPN_READY:
                // Re-sync cmdID assigned by Notepad++ after getFuncsArray
                g_engine->set_disable_menu_cmd_id(g_funcs[kDisableMenuIdx].cmdID);
                g_engine->on_ready();
                break;
            case npp::NPPN_FILESAVED:
                g_engine->on_file_saved(notifyCode->nmhdr.idFrom);
                break;
            case npp::NPPN_BUFFERACTIVATED:
                g_engine->on_buffer_activated(notifyCode->nmhdr.idFrom);
                break;
            case npp::NPPN_LANGCHANGED:
                g_engine->on_language_changed(notifyCode->nmhdr.idFrom);
                break;
            case npp::NPPN_SHUTDOWN:
                g_engine->on_shutdown();
                break;
            case sci::SCN_UPDATEUI:
                g_engine->on_update_ui(view_idx, notifyCode->updated);
                break;
            case sci::SCN_MODIFIED:
                g_engine->on_modified(view_idx, notifyCode->position, notifyCode->modificationType);
                break;
            case sci::SCN_MARGINCLICK:
                g_engine->on_margin_click(view_idx);
                break;
            default:
                break;
        }
    } catch (...) {
    }
}

__declspec(dllexport) LRESULT messageProc(UINT message, WPARAM /*wParam*/, LPARAM lParam) {
    try {
        if (message == npp::NPPM_MSGTOPLUGIN && lParam != 0 && g_engine) {
            const auto* ci = reinterpret_cast<const npp::CommunicationInfo*>(lParam);
            if (ci->internalMsg == npp::EAL_MSG_CONFIG_SAVED) {
                g_engine->on_config_file_saved();
            }
            return 0;
        }
    } catch (...) {
    }
    return TRUE;
}

}  // extern "C"

#endif  // _WIN32
