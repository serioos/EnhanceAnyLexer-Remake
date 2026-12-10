#include "notepadpp_bridge.hpp"

#ifdef _WIN32

#include "notepadpp_defs.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cwchar>
#include <limits>
#include <string>

namespace eal {

namespace {

[[nodiscard]] std::string wide_to_utf8_lower(const wchar_t* wstr, int len) {
    if (!wstr || len <= 0) return {};
    const int needed = ::WideCharToMultiByte(CP_UTF8, 0, wstr, len, nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<std::size_t>(needed), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, wstr, len, out.data(), needed, nullptr, nullptr);
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c | 0x20);
    }
    return out;
}

}  // namespace

void Win32NotepadPP::bind(void* npp_hwnd) noexcept {
    npp_hwnd_ = npp_hwnd;
}

int Win32NotepadPP::get_current_view() const {
    return static_cast<int>(::SendMessageW(
        static_cast<HWND>(npp_hwnd_), npp::NPPM_GETCURRENTVIEW, 0, 0));
}

std::uintptr_t Win32NotepadPP::get_current_buffer_id() const {
    return static_cast<std::uintptr_t>(::SendMessageW(
        static_cast<HWND>(npp_hwnd_), npp::NPPM_GETCURRENTBUFFERID, 0, 0));
}

std::pair<std::uintptr_t, std::uintptr_t> Win32NotepadPP::get_active_buffer_ids() const {
    const LRESULT idx0 = ::SendMessageW(static_cast<HWND>(npp_hwnd_), npp::NPPM_GETCURRENTDOCINDEX, 0, 0);
    const LRESULT idx1 = ::SendMessageW(static_cast<HWND>(npp_hwnd_), npp::NPPM_GETCURRENTDOCINDEX, 0, 1);
    const std::uintptr_t id0 = (idx0 >= 0)
        ? static_cast<std::uintptr_t>(::SendMessageW(
              static_cast<HWND>(npp_hwnd_), npp::NPPM_GETBUFFERIDFROMPOS, static_cast<WPARAM>(idx0), 0))
        : 0;
    const std::uintptr_t id1 = (idx1 >= 0)
        ? static_cast<std::uintptr_t>(::SendMessageW(
              static_cast<HWND>(npp_hwnd_), npp::NPPM_GETBUFFERIDFROMPOS, static_cast<WPARAM>(idx1), 1))
        : 0;
    return {id0, id1};
}

std::string Win32NotepadPP::get_language_name(std::uintptr_t buffer_id) const {
    const LRESULT lang_type = ::SendMessageW(
        static_cast<HWND>(npp_hwnd_), npp::NPPM_GETBUFFERLANGTYPE, static_cast<WPARAM>(buffer_id), 0);
    if (lang_type < 0) return {};

    const LRESULT len = ::SendMessageW(
        static_cast<HWND>(npp_hwnd_), npp::NPPM_GETLANGUAGENAME, static_cast<WPARAM>(lang_type), 0);
    if (len <= 0) return {};

    wchar_t stack_buf[128];
    std::wstring heap_buf;
    wchar_t* dst = stack_buf;
    if (static_cast<std::size_t>(len) + 1 > sizeof(stack_buf) / sizeof(wchar_t)) {
        heap_buf.resize(static_cast<std::size_t>(len) + 1);
        dst = heap_buf.data();
    }
    ::SendMessageW(static_cast<HWND>(npp_hwnd_), npp::NPPM_GETLANGUAGENAME,
                   static_cast<WPARAM>(lang_type), reinterpret_cast<LPARAM>(dst));

    std::string lower = wide_to_utf8_lower(dst, static_cast<int>(len));
    // Strip "udf - " prefix for User Defined Languages (matches original EnhanceAnyLexer convention)
    constexpr std::string_view kUdfPrefix = "udf - ";
    if (lower.size() >= kUdfPrefix.size() &&
        lower.compare(0, kUdfPrefix.size(), kUdfPrefix) == 0) {
        lower.erase(0, kUdfPrefix.size());
    }
    return lower;
}

std::wstring Win32NotepadPP::get_buffer_filename(std::uintptr_t buffer_id) const {
    const LRESULT len = ::SendMessageW(
        static_cast<HWND>(npp_hwnd_), npp::NPPM_GETFULLPATHFROMBUFFERID,
        static_cast<WPARAM>(buffer_id), 0);
    if (len <= 0) return {};
    std::wstring out(static_cast<std::size_t>(len) + 1, L'\0');
    ::SendMessageW(static_cast<HWND>(npp_hwnd_), npp::NPPM_GETFULLPATHFROMBUFFERID,
                   static_cast<WPARAM>(buffer_id), reinterpret_cast<LPARAM>(out.data()));
    out.resize(std::wcslen(out.c_str()));
    return out;
}

std::wstring Win32NotepadPP::get_plugin_config_dir() const {
    const LRESULT len = ::SendMessageW(
        static_cast<HWND>(npp_hwnd_), npp::NPPM_GETPLUGINSCONFIGDIR, 0, 0);
    if (len <= 0) return {};
    std::wstring out(static_cast<std::size_t>(len) + 1, L'\0');
    ::SendMessageW(static_cast<HWND>(npp_hwnd_), npp::NPPM_GETPLUGINSCONFIGDIR,
                   static_cast<WPARAM>(out.size()), reinterpret_cast<LPARAM>(out.data()));
    out.resize(std::wcslen(out.c_str()));
    return out;
}

std::uintptr_t Win32NotepadPP::get_notepad_version() const {
    return static_cast<std::uintptr_t>(::SendMessageW(
        static_cast<HWND>(npp_hwnd_), npp::NPPM_GETNPPVERSION, 1, 0));
}

bool Win32NotepadPP::is_single_view() const {
    const LRESULT idx1 = ::SendMessageW(
        static_cast<HWND>(npp_hwnd_), npp::NPPM_GETCURRENTDOCINDEX, 0, 1);
    return idx1 < 0;
}

bool Win32NotepadPP::allocate_indicator(int& out_indicator_id) const {
    int id = -1;
    const LRESULT ok = ::SendMessageW(
        static_cast<HWND>(npp_hwnd_), npp::NPPM_ALLOCATEINDICATOR,
        1, reinterpret_cast<LPARAM>(&id));
    if (ok > 0 && id >= 0) {
        out_indicator_id = id;
        return true;
    }
    return false;
}

void Win32NotepadPP::open_document(const std::wstring& path) const {
    ::SendMessageW(static_cast<HWND>(npp_hwnd_), npp::NPPM_DOOPEN,
                   0, reinterpret_cast<LPARAM>(path.c_str()));
}

void Win32NotepadPP::move_to_other_view() const {
    ::SendMessageW(static_cast<HWND>(npp_hwnd_), npp::NPPM_MENUCOMMAND,
                   0, npp::IDM_VIEW_GOTO_ANOTHER_VIEW);
}

void Win32NotepadPP::check_menu(int cmd_id, bool checked) const {
    ::SendMessageW(static_cast<HWND>(npp_hwnd_), npp::NPPM_SETMENUITEMCHECK,
                   static_cast<WPARAM>(cmd_id), checked ? 1 : 0);
}

void Win32NotepadPP::show_message_box(const std::wstring& title, const std::wstring& text, bool is_error) const {
    ::MessageBoxW(static_cast<HWND>(npp_hwnd_), text.c_str(), title.c_str(),
                  MB_OK | (is_error ? MB_ICONERROR : MB_ICONINFORMATION));
}

bool Win32NotepadPP::path_exists(const std::wstring& path) const {
    const DWORD attrs = ::GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES;
}

bool Win32NotepadPP::create_directory(const std::wstring& path) const {
    return ::CreateDirectoryW(path.c_str(), nullptr) != FALSE ||
           ::GetLastError() == ERROR_ALREADY_EXISTS;
}

bool Win32NotepadPP::read_file_utf8(const std::wstring& path, std::string& out) const {
    HANDLE h = ::CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                             nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
                             nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER size{};
    if (!::GetFileSizeEx(h, &size) || size.QuadPart < 0 || size.QuadPart > (64LL * 1024 * 1024)) {
        ::CloseHandle(h);
        return false;
    }

    out.resize(static_cast<std::size_t>(size.QuadPart));
    DWORD total_read = 0;
    const DWORD to_read = static_cast<DWORD>(size.QuadPart);
    while (total_read < to_read) {
        DWORD chunk = 0;
        if (!::ReadFile(h, out.data() + total_read, to_read - total_read, &chunk, nullptr) || chunk == 0) {
            ::CloseHandle(h);
            return false;
        }
        total_read += chunk;
    }

    ::CloseHandle(h);
    return true;
}

bool Win32NotepadPP::write_file_utf8(const std::wstring& path, std::string_view content) const {
    HANDLE h = ::CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                             CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;

    std::size_t total_written = 0;
    const std::size_t total_size = content.size();
    while (total_written < total_size) {
        const std::size_t remaining = total_size - total_written;
        const DWORD to_write = static_cast<DWORD>(
            (std::min<std::size_t>)(remaining, (std::numeric_limits<DWORD>::max)()));
        DWORD chunk = 0;
        if (!::WriteFile(h, content.data() + total_written, to_write, &chunk, nullptr) || chunk == 0) {
            ::CloseHandle(h);
            return false;
        }
        total_written += chunk;
    }

    ::CloseHandle(h);
    return true;
}

bool Win32NotepadPP::remove_file(const std::wstring& path) const {
    return ::DeleteFileW(path.c_str()) != FALSE;
}

}  // namespace eal

#endif  // _WIN32
