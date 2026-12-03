#include "notedit/icon_pack.hpp"
#include "notedit/file_io.hpp"
#include "notedit/resource_ids.hpp"
#include "notedit/svg_parser.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <span>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace notedit::icons {

namespace {

constexpr std::size_t kMaxSvgBytes = 1024ULL * 1024ULL;

constexpr std::array<IconSpec, kIconCount> kCatalog = {{
    {IconId::App, "app", "app.svg", IDR_SVG_APP},
    {IconId::FileNew, "file_new", "file_new.svg", IDR_SVG_FILE_NEW},
    {IconId::FileOpen, "file_open", "file_open.svg", IDR_SVG_FILE_OPEN},
    {IconId::FolderOpen, "folder_open", "folder_open.svg", IDR_SVG_FOLDER_OPEN},
    {IconId::FileSave, "file_save", "file_save.svg", IDR_SVG_FILE_SAVE},
    {IconId::ExportHtml, "export_html", "export_html.svg", IDR_SVG_EXPORT_HTML},
    {IconId::Undo, "undo", "undo.svg", IDR_SVG_UNDO},
    {IconId::Redo, "redo", "redo.svg", IDR_SVG_REDO},
    {IconId::Cut, "cut", "cut.svg", IDR_SVG_CUT},
    {IconId::Copy, "copy", "copy.svg", IDR_SVG_COPY},
    {IconId::Paste, "paste", "paste.svg", IDR_SVG_PASTE},
    {IconId::Search, "search", "search.svg", IDR_SVG_SEARCH},
    {IconId::Replace, "replace", "replace.svg", IDR_SVG_REPLACE},
    {IconId::FindInFiles, "find_in_files", "find_in_files.svg", IDR_SVG_FIND_IN_FILES},
    {IconId::Bookmark, "bookmark", "bookmark.svg", IDR_SVG_BOOKMARK},
    {IconId::SidebarWorkspace, "sidebar_workspace", "sidebar_workspace.svg",
     IDR_SVG_SIDEBAR_WORKSPACE},
    {IconId::SidebarFunctions, "sidebar_functions", "sidebar_functions.svg",
     IDR_SVG_SIDEBAR_FUNCTIONS},
    {IconId::SplitView, "split_view", "split_view.svg", IDR_SVG_SPLIT_VIEW},
    {IconId::HexMode, "hex_mode", "hex_mode.svg", IDR_SVG_HEX_MODE},
    {IconId::WordWrap, "word_wrap", "word_wrap.svg", IDR_SVG_WORD_WRAP},
    {IconId::ThemeDark, "theme_dark", "theme_dark.svg", IDR_SVG_THEME_DARK},
    {IconId::ThemeLight, "theme_light", "theme_light.svg", IDR_SVG_THEME_LIGHT},
    {IconId::DiffCompare, "diff_compare", "diff_compare.svg", IDR_SVG_DIFF_COMPARE},
    {IconId::FormatCode, "format_code", "format_code.svg", IDR_SVG_FORMAT_CODE},
    {IconId::ZhConvert, "zh_convert", "zh_convert.svg", IDR_SVG_ZH_CONVERT},
    {IconId::AiAssistant, "ai_assistant", "ai_assistant.svg", IDR_SVG_AI_ASSISTANT},
    {IconId::ZoomIn, "zoom_in", "zoom_in.svg", IDR_SVG_ZOOM_IN},
    {IconId::ZoomOut, "zoom_out", "zoom_out.svg", IDR_SVG_ZOOM_OUT},
    {IconId::SaveAll, "save_all", "save_all.svg", IDR_SVG_SAVE_ALL},
    {IconId::FileClose, "file_close", "file_close.svg", IDR_SVG_FILE_CLOSE},
    {IconId::CloseAll, "close_all", "close_all.svg", IDR_SVG_CLOSE_ALL},
    {IconId::Print, "print", "print.svg", IDR_SVG_PRINT},
    {IconId::SyncVertical, "sync_vertical", "sync_vertical.svg", IDR_SVG_SYNC_VERTICAL},
    {IconId::SyncHorizontal, "sync_horizontal", "sync_horizontal.svg", IDR_SVG_SYNC_HORIZONTAL},
    {IconId::ShowAllChars, "show_all_chars", "show_all_chars.svg", IDR_SVG_SHOW_ALL_CHARS},
    {IconId::IndentGuide, "indent_guide", "indent_guide.svg", IDR_SVG_INDENT_GUIDE},
    {IconId::DocMap, "doc_map", "doc_map.svg", IDR_SVG_DOC_MAP},
    {IconId::MacroRecord, "macro_record", "macro_record.svg", IDR_SVG_MACRO_RECORD},
    {IconId::MacroStop, "macro_stop", "macro_stop.svg", IDR_SVG_MACRO_STOP},
    {IconId::MacroPlay, "macro_play", "macro_play.svg", IDR_SVG_MACRO_PLAY},
    {IconId::MacroRunMulti, "macro_run_multi", "macro_run_multi.svg", IDR_SVG_MACRO_RUN_MULTI},
    {IconId::MacroSave, "macro_save", "macro_save.svg", IDR_SVG_MACRO_SAVE},
}};

bool iequals_ascii(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

bool contains_icase(std::string_view haystack, std::string_view needle) noexcept {
    if (needle.empty() || haystack.size() < needle.size()) {
        return false;
    }
    for (std::size_t i = 0; i + needle.size() <= haystack.size(); ++i) {
        if (iequals_ascii(haystack.substr(i, needle.size()), needle)) {
            return true;
        }
    }
    return false;
}

std::optional<std::string> find_forbidden_tag(std::string_view svg_text) {
    static constexpr std::array<std::string_view, 10> kForbidden = {
        "style", "defs",  "linearGradient", "radialGradient", "filter",
        "text",  "use",   "image",          "clipPath",       "mask",
    };

    for (std::size_t i = 0; i < svg_text.size(); ++i) {
        if (svg_text[i] != '<') {
            continue;
        }
        const std::size_t next = i + 1;
        if (next >= svg_text.size()) {
            break;
        }
        const char ch = svg_text[next];
        if (ch == '!' || ch == '?') {
            if (svg_text.substr(i, 4) == "<!--") {
                const std::size_t end = svg_text.find("-->", i + 4);
                if (end != std::string_view::npos) {
                    i = end + 2;
                }
            }
            continue;
        }

        std::size_t name_start = (ch == '/') ? (next + 1) : next;
        std::size_t name_end = name_start;
        while (name_end < svg_text.size()) {
            const char c = svg_text[name_end];
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                c == '_' || c == '-' || c == ':' || c == '.') {
                ++name_end;
            } else {
                break;
            }
        }
        std::string_view tag_name = svg_text.substr(name_start, name_end - name_start);
        const std::size_t colon = tag_name.rfind(':');
        if (colon != std::string_view::npos) {
            tag_name = tag_name.substr(colon + 1);
        }
        for (const std::string_view forbidden : kForbidden) {
            if (iequals_ascii(tag_name, forbidden)) {
                return std::string(forbidden);
            }
        }
    }
    return std::nullopt;
}

std::optional<std::string> read_text_file(const std::filesystem::path& path, std::string& err) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) {
        err = "Failed to open file: " + path.string();
        return std::nullopt;
    }
    std::string content((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    if (ifs.bad()) {
        err = "Failed to read file: " + path.string();
        return std::nullopt;
    }
    return content;
}

/// Extracts a top-level JSON string field (`"key": "value"`) cleanly at object depth 1.
std::optional<std::string> extract_top_level_json_string(std::string_view json,
                                                         std::string_view key) {
    int depth = 0;
    bool in_string = false;
    bool escape = false;
    std::string current_string;
    std::optional<std::string> pending_key;

    for (std::size_t i = 0; i < json.size(); ++i) {
        const char ch = json[i];
        if (in_string) {
            if (escape) {
                current_string.push_back(ch);
                escape = false;
            } else if (ch == '\\') {
                escape = true;
            } else if (ch == '"') {
                in_string = false;
                if (depth == 1) {
                    if (pending_key.has_value()) {
                        if (*pending_key == key) {
                            return current_string;
                        }
                        pending_key.reset();
                    } else {
                        std::size_t j = i + 1;
                        while (j < json.size() &&
                               (json[j] == ' ' || json[j] == '\t' || json[j] == '\r' ||
                                json[j] == '\n')) {
                            ++j;
                        }
                        if (j < json.size() && json[j] == ':') {
                            pending_key = current_string;
                        }
                    }
                }
            } else {
                current_string.push_back(ch);
            }
            continue;
        }

        if (ch == '"') {
            in_string = true;
            current_string.clear();
        } else if (ch == '{' || ch == '[') {
            pending_key.reset();
            ++depth;
        } else if (ch == '}' || ch == ']') {
            pending_key.reset();
            if (depth > 0) {
                --depth;
            }
        } else if (ch == ',') {
            pending_key.reset();
        }
    }
    return std::nullopt;
}

std::string json_escape(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 2);
    out.push_back('"');
    for (const char ch : s) {
        switch (ch) {
        case '"':
            out.append("\\\"");
            break;
        case '\\':
            out.append("\\\\");
            break;
        case '\n':
            out.append("\\n");
            break;
        case '\r':
            out.append("\\r");
            break;
        case '\t':
            out.append("\\t");
            break;
        default:
            out.push_back(ch);
            break;
        }
    }
    out.push_back('"');
    return out;
}

void set_error(std::string* error_out, std::string msg) {
    if (error_out != nullptr) {
        *error_out = std::move(msg);
    }
}

} // namespace

const std::array<IconSpec, kIconCount>& icon_catalog() noexcept {
    return kCatalog;
}

const IconSpec& icon_spec(IconId id) {
    const auto idx = static_cast<std::size_t>(id);
    if (idx >= kIconCount) {
        throw std::out_of_range("IconId out of range");
    }
    return kCatalog[idx];
}

std::optional<IconSpec> find_icon_by_key(std::string_view key) noexcept {
    for (const auto& spec : kCatalog) {
        if (spec.key == key) {
            return spec;
        }
    }
    return std::nullopt;
}

ValidationResult validate_svg_document(std::string_view svg_text) {
    if (svg_text.empty()) {
        return ValidationResult{false, "SVG document is empty"};
    }
    if (svg_text.size() >= kMaxSvgBytes) {
        return ValidationResult{false, "SVG document exceeds 1 MiB limit"};
    }
    if (contains_icase(svg_text, "currentcolor")) {
        return ValidationResult{false, "SVG document contains forbidden 'currentColor'"};
    }
    if (const auto tag = find_forbidden_tag(svg_text)) {
        return ValidationResult{false, "SVG document contains forbidden tag <" + *tag + ">"};
    }

    const auto parsed = svg::parse_svg(svg_text);
    if (!parsed.ok) {
        return ValidationResult{false, "SVG parse failed: " + parsed.error};
    }
    if (parsed.document.elements.empty()) {
        return ValidationResult{false, "SVG document contains no drawable elements"};
    }
    return ValidationResult{true, {}};
}

std::optional<IconPack> load_icon_pack_from_dir(const std::filesystem::path& dir,
                                                std::string* error_out) {
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) {
        set_error(error_out, "Icon pack directory does not exist: " + dir.string());
        return std::nullopt;
    }

    IconPack pack;
    pack.name = "notedit-icons";
    pack.version = NOTEDIT_VERSION;
    pack.source_dir = dir;

    const std::filesystem::path manifest_path = dir / "manifest.json";
    if (std::filesystem::is_regular_file(manifest_path, ec)) {
        std::string read_err;
        if (const auto manifest_text = read_text_file(manifest_path, read_err)) {
            if (const auto n = extract_top_level_json_string(*manifest_text, "name")) {
                pack.name = *n;
            }
            if (const auto v = extract_top_level_json_string(*manifest_text, "version")) {
                pack.version = *v;
            }
        }
    }

    for (const auto& spec : kCatalog) {
        const std::filesystem::path icon_path = dir / spec.filename;
        std::string read_err;
        auto content = read_text_file(icon_path, read_err);
        if (!content.has_value()) {
            set_error(error_out, std::move(read_err));
            return std::nullopt;
        }
        const ValidationResult vr = validate_svg_document(*content);
        if (!vr.ok) {
            set_error(error_out,
                      "Icon '" + std::string(spec.filename) + "' failed validation: " + vr.error);
            return std::nullopt;
        }
        pack.svgs[static_cast<std::size_t>(spec.id)] = std::move(*content);
    }

    return pack;
}

bool export_icon_pack(const IconPack& pack, const std::filesystem::path& dest_dir,
                      std::string* error_out) {
    for (const auto& spec : kCatalog) {
        const std::string& svg_text = pack.svgs[static_cast<std::size_t>(spec.id)];
        const ValidationResult vr = validate_svg_document(svg_text);
        if (!vr.ok) {
            set_error(error_out,
                      "Cannot export invalid icon '" + std::string(spec.filename) + "': " + vr.error);
            return false;
        }
    }

    std::error_code ec;
    std::filesystem::create_directories(dest_dir, ec);
    if (ec) {
        set_error(error_out, "Failed to create export directory: " + dest_dir.string());
        return false;
    }

    try {
        for (const auto& spec : kCatalog) {
            const std::string& svg_text = pack.svgs[static_cast<std::size_t>(spec.id)];
            const std::span<const std::uint8_t> bytes(
                reinterpret_cast<const std::uint8_t*>(svg_text.data()), svg_text.size());
            file_io::durable_write(dest_dir / spec.filename, bytes);
        }

        const std::string pack_name = pack.name.empty() ? "notedit-icons" : pack.name;
        const std::string pack_version = pack.version.empty() ? std::string(NOTEDIT_VERSION) : pack.version;

        std::ostringstream oss;
        oss << "{\n"
            << "  \"name\": " << json_escape(pack_name) << ",\n"
            << "  \"version\": " << json_escape(pack_version) << ",\n"
            << "  \"icon_count\": " << kIconCount << ",\n"
            << "  \"icons\": [\n";
        for (std::size_t i = 0; i < kIconCount; ++i) {
            const auto& spec = kCatalog[i];
            oss << "    {\"id\": " << static_cast<unsigned>(spec.id)
                << ", \"key\": " << json_escape(spec.key)
                << ", \"resource_id\": " << spec.resource_id
                << ", \"filename\": " << json_escape(spec.filename) << "}";
            if (i + 1 < kIconCount) {
                oss << ',';
            }
            oss << '\n';
        }
        oss << "  ]\n}\n";
        const std::string manifest = oss.str();
        const std::span<const std::uint8_t> mbytes(
            reinterpret_cast<const std::uint8_t*>(manifest.data()), manifest.size());
        file_io::durable_write(dest_dir / "manifest.json", mbytes);
    } catch (const std::exception& ex) {
        set_error(error_out, std::string("Export failed: ") + ex.what());
        return false;
    }

    return true;
}

} // namespace notedit::icons
