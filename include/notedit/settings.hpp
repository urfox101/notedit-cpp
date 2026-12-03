#pragma once

#include <cstddef>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace notedit {

struct Settings {
    int font_size{15};
    double line_spacing{1.4};
    std::size_t tab_width{4};
    bool ligatures{false};
    bool dark_mode{false};
    bool word_wrap{false};
    bool show_line_numbers{true};
    bool typewriter_mode{false};
    std::map<std::string, std::string> theme_light{};
    std::map<std::string, std::string> theme_dark{};
    std::map<std::string, std::string> keys{};
    std::vector<std::string> recent_files{};
    // Frame (Notepad++-style shell) preferences. All optional in JSON.
    bool toolbar_visible{true};
    bool toolbar_large{false};
    bool always_on_top{false};
    /// Most recent first; entries of 執行… (F5).
    std::vector<std::string> run_history{};
    /// Saved macros, each encoded as "<name>\t<steps>".
    std::vector<std::string> macros{};
    /// Editor theme index: 0 Notepad++ 預設, 1 Notepad++ 深色, 2 GitHub Light, 3 One Dark.
    int editor_theme{0};
    bool show_doc_map{false};
    // Editor view options (mirrors editor::EditorViewOptions; JSON keys "view_*").
    bool view_show_whitespace{false};
    bool view_show_eol{false};
    bool view_show_indent_guides{true};
    bool view_show_wrap_symbol{false};
    bool view_show_bookmark_margin{true};
    bool view_show_fold_margin{true};
    bool view_highlight_current_line{true};
    bool view_smart_highlight{true};
    bool view_brace_highlight{true};
    int view_edge_column{0};
    int view_caret_width{1};
    bool view_overwrite_caret_underline{false};
    int view_auto_indent{1};
    bool view_auto_close_brackets{false};
    bool view_auto_close_quotes{false};
    bool view_smart_home{true};
    bool view_scroll_beyond_last_line{false};
    bool view_tab_inserts_spaces{false};
    bool view_multi_edit{true};
    /// Row height multiplier (EditorViewOptions::line_spacing). The legacy "line_spacing"
    /// key is still parsed into `line_spacing` but no longer drives the editor.
    double view_line_spacing{1.0};
    // Find/Replace dialog state (most recent first) and option bits (see win32_gui.cpp).
    std::vector<std::string> find_history{};
    std::vector<std::string> replace_history{};
    std::vector<std::string> filter_history{};
    std::vector<std::string> directory_history{};
    int find_options{-1};
    // Word completion (Preferences > 自動完成).
    bool autocomplete{false};
    int autocomplete_from_char{3};

    /// Serializes settings to formatted JSON.
    std::string to_json() const;

    /// Parses settings from JSON text, preserving defaults for omitted keys.
    static Settings from_json(std::string_view json_text);

    /// Loads from disk (returns defaults if file does not exist).
    static Settings load(const std::filesystem::path& path);

    /// Atomically saves settings to disk via `file_io::durable_write`.
    void save(const std::filesystem::path& path) const;
};

} // namespace notedit
