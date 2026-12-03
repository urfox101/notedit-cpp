#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace notedit::icons {

enum class IconId : std::uint16_t {
    App = 0,
    FileNew,
    FileOpen,
    FolderOpen,
    FileSave,
    ExportHtml,
    Undo,
    Redo,
    Cut,
    Copy,
    Paste,
    Search,
    Replace,
    FindInFiles,
    Bookmark,
    SidebarWorkspace,
    SidebarFunctions,
    SplitView,
    HexMode,
    WordWrap,
    ThemeDark,
    ThemeLight,
    DiffCompare,
    FormatCode,
    ZhConvert,
    AiAssistant,
    ZoomIn,
    ZoomOut,
    SaveAll,
    FileClose,
    CloseAll,
    Print,
    SyncVertical,
    SyncHorizontal,
    ShowAllChars,
    IndentGuide,
    DocMap,
    MacroRecord,
    MacroStop,
    MacroPlay,
    MacroRunMulti,
    MacroSave,
    Count,
};

inline constexpr std::size_t kIconCount = static_cast<std::size_t>(IconId::Count);

struct IconSpec {
    IconId id{};
    std::string_view key{};
    std::string_view filename{};
    int resource_id{0};
};

struct IconPack {
    std::string name{};
    std::string version{};
    std::filesystem::path source_dir{};
    std::array<std::string, kIconCount> svgs{};
};

struct ValidationResult {
    bool ok{false};
    std::string error{};

    explicit operator bool() const noexcept { return ok; }
};

/// Returns the fixed 28-icon catalog ordered by IconId.
const std::array<IconSpec, kIconCount>& icon_catalog() noexcept;

/// Returns the metadata spec for `id` (throws std::out_of_range if id >= IconId::Count).
const IconSpec& icon_spec(IconId id);

/// Looks up an icon spec by its stable snake_case key (e.g. "file_save").
std::optional<IconSpec> find_icon_by_key(std::string_view key) noexcept;

/// Validates an SVG icon against NotEdit's strict vector subset contract.
ValidationResult validate_svg_document(std::string_view svg_text);

/// Loads and validates all 42 SVG icon files from `dir` (and optional `manifest.json`).
std::optional<IconPack> load_icon_pack_from_dir(const std::filesystem::path& dir,
                                                std::string* error_out = nullptr);

/// Validates and atomically exports all 42 SVG icon files (plus `manifest.json`) to `dest_dir`.
bool export_icon_pack(const IconPack& pack, const std::filesystem::path& dest_dir,
                      std::string* error_out = nullptr);

} // namespace notedit::icons
