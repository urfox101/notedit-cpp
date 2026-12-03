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
