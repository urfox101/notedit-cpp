// NotEdit - self-contained Win32 dialogs (Notepad++ style, zh-TW UI).
//
// Everything here is built in code (no .rc templates), is per-monitor-DPI aware
// (layout is authored in 96-dpi units and scaled by the owner window's DPI),
// keyboard friendly and supports a dark colour scheme through a `bool dark`
// argument / setter.  No dialog searches, saves or executes anything by itself:
// they exchange plain structs with std::wstring (UTF-16) fields with the host
// and report user intent through host callbacks.
//
// Modal dialogs are free functions that block until closed.
// The Find/Replace dialog is a modeless single-instance class: the host must call
// `FindReplaceDialog::pre_translate(&msg)` at the top of its message loop.
#pragma once
#ifdef _WIN32

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace notedit::win32::dialogs {

// ---------------------------------------------------------------------------
// 1. Find / Replace / Find in Files / Mark (modeless)
// ---------------------------------------------------------------------------
enum class FindTab { Find = 0, Replace = 1, FindInFiles = 2, Mark = 3 };

enum class FindAction {
    FindNext,
    Count,
    FindAllCurrent,
    FindAllOpenDocs,
    Replace,
    ReplaceAll,
    ReplaceAllOpenDocs,
    FindInFiles,
    ReplaceInFiles,
    MarkAll,
    ClearMarks,
    CopyMarked,
};

enum class SearchMode { Normal, Extended, Regex };
enum class StatusKind { Info, Success, NotFound };

// Delivered to the host callback each time the user presses an action button
// (or F3 / Shift+F3, which map to FindNext with `backward` toggled for Shift+F3).
struct FindRequest {
    FindAction action = FindAction::FindNext;
    std::wstring find_what;
    std::wstring replace_with;
    bool backward = false;
    bool whole_word = false;
    bool match_case = false;
    bool wrap = true;
    SearchMode mode = SearchMode::Normal;
    bool dot_matches_newline = false;
    bool in_selection = false;   // Replace tab: "選取範圍內"
    bool bookmark_line = false;  // Mark tab: "標記行 (書籤)"
    bool purge_first = false;    // Mark tab: "清除之前的標記"
    std::wstring filters;        // Find in Files: "*.cpp;*.hpp"
    std::wstring directory;      // Find in Files
    bool recursive = true;       // Find in Files: "包含子資料夾"
    bool include_hidden = false; // Find in Files: "包含隱藏資料夾"
};

// Persistent option state (what the checkboxes/radios show).
struct FindOptions {
    bool backward = false;
    bool whole_word = false;
    bool match_case = false;
    bool wrap = true;
    SearchMode mode = SearchMode::Normal;
    bool dot_matches_newline = false;
    bool in_selection = false;
    bool bookmark_line = false;
    bool purge_first = true;
    bool follow_current_doc = true;  // Find in Files: "跟隨目前文件" (host feeds set_directory)
    bool recursive = true;
    bool include_hidden = false;
    bool transparent_on_blur = false; // "失去焦點時透明"
    int transparency = 150;           // layered alpha 30..255 used while unfocused
};

class FindReplaceDialog {
public:
    FindReplaceDialog();
    ~FindReplaceDialog();
    FindReplaceDialog(const FindReplaceDialog&) = delete;
    FindReplaceDialog& operator=(const FindReplaceDialog&) = delete;

    // Creates the (hidden) window. Safe to call again after the owner changed; no-op when created.
    bool create(HWND owner);
    // Shows (creating if needed) and activates the dialog on `tab`. A non-empty
    // `initial_find_text` replaces the 尋找目標 text; the text is selected for typing.
    void show(FindTab tab = FindTab::Find, const std::wstring& initial_find_text = {});
    void hide();
    HWND hwnd() const noexcept { return hwnd_; }
    bool is_visible() const noexcept;
    FindTab current_tab() const noexcept;

    // Call from the host message loop before TranslateMessage/DispatchMessage.
    // Returns true when the message was consumed (IsDialogMessage, Ctrl+Tab, and
    // F3 / Shift+F3 -> FindNext, which also work while the main window has focus
    // if the host forwards them here regardless of focus).
    bool pre_translate(MSG* msg);

    void set_callback(std::function<void(const FindRequest&)> cb) { callback_ = std::move(cb); }
    void set_status(const std::wstring& text, StatusKind kind = StatusKind::Info);
    void set_dark(bool dark);   // also call after the host theme changes
    void set_dpi_changed();     // optional: re-reads DPI from the window (WM_DPICHANGED is handled internally)

    // Find in Files directory (used while 跟隨目前文件 is ticked, or as default).
    void set_directory(const std::wstring& dir);
    std::wstring directory() const;
    void set_filters(const std::wstring& filters);
    std::wstring filters() const;
    void set_find_text(const std::wstring& text);
    std::wstring find_text() const;
    void set_replace_text(const std::wstring& text);
    std::wstring replace_text() const;

    void set_options(const FindOptions& o);
    FindOptions options() const;

    // Histories, most recent first. Set before show() / read back when persisting.
    void set_find_history(std::vector<std::wstring> h);
    void set_replace_history(std::vector<std::wstring> h);
    void set_filter_history(std::vector<std::wstring> h);
    void set_directory_history(std::vector<std::wstring> h);
    std::vector<std::wstring> find_history() const;
    std::vector<std::wstring> replace_history() const;
    std::vector<std::wstring> filter_history() const;
    std::vector<std::wstring> directory_history() const;

    struct Impl;

private:
    HWND hwnd_ = nullptr;
    std::function<void(const FindRequest&)> callback_;
    Impl* impl_ = nullptr;
};

// ---------------------------------------------------------------------------
// 2. Go To (modal)
// ---------------------------------------------------------------------------
enum class GoToMode { Line, Offset };
struct GoToRequest {
    GoToMode mode = GoToMode::Line;
    std::uint64_t current_line = 1;    // 1-based
    std::uint64_t current_offset = 0;  // 0-based
    std::uint64_t max_line = 1;        // last line number (1-based)
    std::uint64_t max_offset = 0;      // last valid offset
};
struct GoToResult {
    GoToMode mode = GoToMode::Line;
    std::uint64_t value = 0;
};
std::optional<GoToResult> show_goto(HWND owner, const GoToRequest& req, bool dark);

// ---------------------------------------------------------------------------
// 3. Generic input box (modal)
// ---------------------------------------------------------------------------
struct InputBoxOptions {
    std::wstring title;
    std::wstring prompt;
    std::wstring initial;
    // Optional. Return an empty string when the text is acceptable, else an error
    // message that is shown in red and keeps 確定 disabled. Called while typing.
    std::function<std::wstring(const std::wstring&)> validate;
};
std::optional<std::wstring> show_input_box(HWND owner, const InputBoxOptions& opt, bool dark);

// ---------------------------------------------------------------------------
// 4. Column editor (modal)
// ---------------------------------------------------------------------------
enum class ColumnPad { None, Zeros, Spaces };
enum class ColumnNumberFormat { Decimal, Hex, Octal, Binary };
struct ColumnEditorResult {
    bool numeric = false;          // false: insert `text`; true: insert numbers
    std::wstring text;
    std::int64_t initial = 0;
    std::int64_t increment = 1;
    int repeat = 1;                // each number is repeated this many lines
    ColumnPad pad = ColumnPad::None;
    ColumnNumberFormat format = ColumnNumberFormat::Decimal;
    bool hex_uppercase = false;
};
// `initial` supplies the starting values (e.g. the last used ones).
std::optional<ColumnEditorResult> show_column_editor(HWND owner, const ColumnEditorResult& initial, bool dark);
// Pure helper: the string to insert on each of `line_count` lines (padded to equal width as requested).
std::vector<std::wstring> format_column_numbers(const ColumnEditorResult& r, std::size_t line_count);

// ---------------------------------------------------------------------------
// 5. Preferences (modal)
// ---------------------------------------------------------------------------
enum class NewDocEol { Windows, Unix, Mac };
enum class NewDocEncoding { Utf8, Utf8Bom, Utf16Le, Utf16Be, Ansi };
enum class AutoIndent { None, Basic, Advanced };

struct PreferencesModel {
    // 一般
    bool show_toolbar = true;
    bool large_icons = false;
    bool show_statusbar = true;
    bool tab_close_button = true;
    bool tab_double_click_close = false;
    // 編輯
    int caret_width = 1;           // 1..3 px
    int caret_blink_ms = 500;      // 0 = no blinking
    bool highlight_current_line = true;
    bool multi_edit = true;
    bool scroll_beyond_last_line = false;
    int line_spacing = 0;          // extra pixels 0..8
    // 深色模式
    bool dark_mode = false;
    std::wstring theme;            // one of PreferencesHost::theme_names
    // 邊界/框線
    bool show_line_numbers = true;
    bool show_bookmark_margin = true;
    bool show_fold_margin = true;
    int vertical_edge_column = 0;  // 0 = off
    // 新文件預設
    NewDocEol new_doc_eol = NewDocEol::Windows;
    NewDocEncoding new_doc_encoding = NewDocEncoding::Utf8;
    std::wstring new_doc_language; // one of PreferencesHost::languages ("" = first entry)
    // 縮排
    int tab_width = 4;
    bool tab_to_spaces = false;
    AutoIndent auto_indent = AutoIndent::Basic;
    // 醒目提示
    bool smart_highlight = true;
    bool match_brace_highlight = true;
    // 自動完成
    bool autocomplete = false;
    int autocomplete_from_char = 3;
    bool auto_close_paren = false;    // ()
    bool auto_close_bracket = false;  // []
    bool auto_close_brace = false;    // {}
    bool auto_close_dquote = false;   // ""
    bool auto_close_squote = false;   // ''
    // 備份
    bool remember_session = true;
    int backup_interval_seconds = 7;  // 0 = off
    // 最近開啟的檔案歷程
    int recent_files_max = 15;
    // 其他
    bool auto_detect_file_status = true;
    bool single_instance = false;
    std::wstring font_name = L"Consolas";
    int font_points = 10;
};

struct PreferencesHost {
    std::vector<std::wstring> theme_names;
    std::vector<std::wstring> languages;
    // Live preview: invoked on every change with the current model (may be null).
    std::function<void(const PreferencesModel&)> on_apply;
    // 檔案關聯 page buttons: install == true -> 安裝 shell menu, false -> 移除.
    std::function<void(bool install)> on_shell_integration;
    int initial_page = 0;
};
// Returns true when the model was changed (it is left untouched when nothing changed).
// 關閉 keeps all changes made (like Notepad++); the host persists the model if true.
bool show_preferences(HWND owner, PreferencesModel& model, const PreferencesHost& host, bool dark);

// ---------------------------------------------------------------------------
// 6. Windows list (modal)
// ---------------------------------------------------------------------------
struct WindowEntry {
    std::uintptr_t id = 0;   // host cookie, handed back in the callbacks
    std::wstring name;
    std::wstring path;
    std::wstring type;       // e.g. L"C++ source file"
    std::uint64_t size = 0;  // bytes
    bool modified = false;   // shown as a '*' after the name
    bool is_active{false};   // the current document: selected when the dialog opens
};
enum class WindowsSortKey { Name, Path, Type, Size };
struct WindowsDialogHost {
    // Re-queried after every action and in the beginning. Required.
    std::function<std::vector<WindowEntry>()> list_documents;
    std::function<void(std::uintptr_t id)> activate;                       // 啟動 (also closes the dialog)
    std::function<void(const std::vector<std::uintptr_t>& ids)> save;      // 儲存
    std::function<void(const std::vector<std::uintptr_t>& ids)> close;     // 關閉視窗
    std::function<void(WindowsSortKey key, bool ascending)> sort_tabs;     // 排序分頁 (menu of 8 choices)
};
void show_windows_dialog(HWND owner, const WindowsDialogHost& host, bool dark);

// ---------------------------------------------------------------------------
// 7. About (modal)
// ---------------------------------------------------------------------------
struct AboutInfo {
    HICON icon = nullptr;       // not owned
    std::wstring app_name;
    std::wstring version;
    std::wstring build_info;
    std::wstring license_text;
    std::wstring url;           // clickable, opened with ShellExecuteW
};
void show_about(HWND owner, const AboutInfo& info, bool dark);

// ---------------------------------------------------------------------------
// 8. Run (modal) + variable expansion
// ---------------------------------------------------------------------------
struct RunVariables {
    std::wstring full_current_path;   // $(FULL_CURRENT_PATH); the others of the path family are derived
    std::wstring current_word;        // $(CURRENT_WORD)
    std::uint64_t current_line = 1;   // $(CURRENT_LINE)
    std::uint64_t current_column = 1; // $(CURRENT_COLUMN)
    std::wstring notedit_directory;   // $(NOTEDIT_DIRECTORY)
};
// $(FULL_CURRENT_PATH) $(CURRENT_DIRECTORY) $(FILE_NAME) $(NAME_PART) $(EXT_PART)
// $(CURRENT_WORD) $(CURRENT_LINE) $(CURRENT_COLUMN) $(NOTEDIT_DIRECTORY) $(SYS.<envvar>).
// Names are case-insensitive; unknown variables are left unchanged.
std::wstring expand_run_variables(const std::wstring& command, const RunVariables& vars);
// `command` is in/out (initial text / chosen text, not expanded). `history` (most
// recent first) is updated on 執行. Returns true when the user pressed 執行.
bool show_run_dialog(HWND owner, std::wstring& command, std::vector<std::wstring>& history, bool dark);

// ---------------------------------------------------------------------------
// 9. Run a macro multiple times (modal)
// ---------------------------------------------------------------------------
struct RunMacroChoice {
    std::size_t macro_index = 0;
    int times = 1;
    bool until_end_of_file = false;
};
std::optional<RunMacroChoice> show_run_macro_dialog(HWND owner, const std::vector<std::wstring>& macro_names,
                                                    const RunMacroChoice& initial, bool dark);

// ---------------------------------------------------------------------------
// 10. Shortcut mapper (modal, read-only)
// ---------------------------------------------------------------------------
struct ShortcutRow {
    std::wstring category;
    std::wstring command;
    std::wstring shortcut;
};
void show_shortcut_mapper(HWND owner, const std::vector<ShortcutRow>& rows, bool dark);

// ---------------------------------------------------------------------------
// 11. Summary (modal)
// ---------------------------------------------------------------------------
struct SummaryRow {
    std::wstring label;
    std::wstring value;
};
// 複製 puts "label: value" lines on the clipboard.
void show_summary(HWND owner, const std::vector<SummaryRow>& rows, bool dark);

}  // namespace notedit::win32::dialogs

#endif  // _WIN32
