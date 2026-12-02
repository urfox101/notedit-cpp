#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace notedit::recovery {

struct SessionTabEntry {
    std::string path{};
    std::size_t caret_pos{0};
    std::size_t top_line{0};
};

struct SessionState {
    std::vector<SessionTabEntry> tabs{};
    std::size_t active_tab{0};
    std::string workspace_root{};
    bool dark_mode{false};
    bool word_wrap{false};
    int font_size{15};
};

struct RecoveryEntry {
    std::string original_path{};
    std::string content{};
};

/// Returns the default per-user config directory (%APPDATA%/notedit or ~/.config/notedit).
std::filesystem::path default_config_dir();

/// Saves session state atomically to `session_file`.
void save_session(const std::filesystem::path& session_file, const SessionState& state);

/// Loads session state from `session_file` (returns default empty state if absent or malformed).
SessionState load_session(const std::filesystem::path& session_file);

/// Writes unsaved buffer snapshots for crash recovery into `recovery_dir`.
void write_recovery_snapshots(const std::filesystem::path& recovery_dir,
                              const std::vector<RecoveryEntry>& entries);

/// Loads any pending crash recovery snapshots from `recovery_dir`.
std::vector<RecoveryEntry> load_recovery_snapshots(const std::filesystem::path& recovery_dir);

/// Clears all crash recovery snapshots (called on clean shutdown or after user restore).
void clear_recovery_snapshots(const std::filesystem::path& recovery_dir);

} // namespace notedit::recovery
