#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace eal {

// Platform-independent interface to Notepad++ host services and filesystem persistence.
class INotepadPP {
public:
    virtual ~INotepadPP() = default;

    [[nodiscard]] virtual int get_current_view() const = 0;
    [[nodiscard]] virtual std::uintptr_t get_current_buffer_id() const = 0;
    [[nodiscard]] virtual std::pair<std::uintptr_t, std::uintptr_t> get_active_buffer_ids() const = 0;
    [[nodiscard]] virtual std::string get_language_name(std::uintptr_t buffer_id) const = 0;
    [[nodiscard]] virtual std::wstring get_buffer_filename(std::uintptr_t buffer_id) const = 0;
    [[nodiscard]] virtual std::wstring get_plugin_config_dir() const = 0;
    [[nodiscard]] virtual std::uintptr_t get_notepad_version() const = 0;
    [[nodiscard]] virtual bool is_single_view() const = 0;
    [[nodiscard]] virtual bool allocate_indicator(int& out_indicator_id) const = 0;

    virtual void open_document(const std::wstring& path) const = 0;
    virtual void move_to_other_view() const = 0;
    virtual void check_menu(int cmd_id, bool checked) const = 0;
    virtual void show_message_box(const std::wstring& title, const std::wstring& text, bool is_error) const = 0;

    // Filesystem helpers (abstracted for deterministic unit testing)
    [[nodiscard]] virtual bool path_exists(const std::wstring& path) const = 0;
    [[nodiscard]] virtual bool create_directory(const std::wstring& path) const = 0;
    [[nodiscard]] virtual bool read_file_utf8(const std::wstring& path, std::string& out) const = 0;
    [[nodiscard]] virtual bool write_file_utf8(const std::wstring& path, std::string_view content) const = 0;
    virtual bool remove_file(const std::wstring& path) const = 0;
};

#ifdef _WIN32
class Win32NotepadPP final : public INotepadPP {
public:
    void bind(void* npp_hwnd) noexcept;

    [[nodiscard]] int get_current_view() const override;
    [[nodiscard]] std::uintptr_t get_current_buffer_id() const override;
    [[nodiscard]] std::pair<std::uintptr_t, std::uintptr_t> get_active_buffer_ids() const override;
    [[nodiscard]] std::string get_language_name(std::uintptr_t buffer_id) const override;
    [[nodiscard]] std::wstring get_buffer_filename(std::uintptr_t buffer_id) const override;
    [[nodiscard]] std::wstring get_plugin_config_dir() const override;
    [[nodiscard]] std::uintptr_t get_notepad_version() const override;
    [[nodiscard]] bool is_single_view() const override;
    [[nodiscard]] bool allocate_indicator(int& out_indicator_id) const override;

    void open_document(const std::wstring& path) const override;
    void move_to_other_view() const override;
    void check_menu(int cmd_id, bool checked) const override;
    void show_message_box(const std::wstring& title, const std::wstring& text, bool is_error) const override;

    [[nodiscard]] bool path_exists(const std::wstring& path) const override;
    [[nodiscard]] bool create_directory(const std::wstring& path) const override;
    [[nodiscard]] bool read_file_utf8(const std::wstring& path, std::string& out) const override;
    [[nodiscard]] bool write_file_utf8(const std::wstring& path, std::string_view content) const override;
    bool remove_file(const std::wstring& path) const override;

private:
    void* npp_hwnd_ = nullptr;
    void* splitter_hwnd_ = nullptr;
};
#endif

}  // namespace eal
