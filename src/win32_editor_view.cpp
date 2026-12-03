#ifdef _WIN32

#include "notedit/win32_editor_view.hpp"

#include <functional>
#include <string_view>

namespace notedit::editor {

namespace {

constexpr highlight::Rgb rgb(std::uint8_t r, std::uint8_t g, std::uint8_t b) noexcept {
    return highlight::Rgb{r, g, b};
}

EditorChromeColors npp_light() {
    EditorChromeColors c{};
    c.palette = notepadpp_light_tokens();
    c.bold_keywords = true;
    c.bold_operators = true;
    c.is_dark = false;
    c.caret = RGB(0x00, 0x00, 0x00);
    c.current_line = RGB(0xE8, 0xE8, 0xFF);
    c.selection = RGB(0xC0, 0xC0, 0xC0);
    c.gutter_bg = RGB(0xE4, 0xE4, 0xE4);
    c.gutter_fg = RGB(0x80, 0x80, 0x80);
    c.gutter_active_fg = RGB(0x40, 0x40, 0x40);
    c.symbol_margin_bg = RGB(0xEE, 0xEE, 0xEE);
    c.fold_margin_bg = RGB(0xF3, 0xF3, 0xF3);
    c.fold_margin_bg2 = RGB(0xFF, 0xFF, 0xFF);
    c.fold_marker_fg = RGB(0x80, 0x80, 0x80);
    c.fold_marker_bg = RGB(0xFF, 0xFF, 0xFF);
    c.fold_marker_active = RGB(0xFF, 0x00, 0x00);
    c.fold_rule = RGB(0x80, 0x80, 0x80);
    c.border = RGB(0xA0, 0xA0, 0xA0);
    c.bookmark_fill = RGB(0x3C, 0x8C, 0xE6);
    c.bookmark_edge = RGB(0x1E, 0x50, 0xA0);
    c.hidden_marker = RGB(0x22, 0xA0, 0x22);
    c.smart_hl = RGB(0x9C, 0xF0, 0x9C);
    c.brace_fg = RGB(0xFF, 0x00, 0x00);
    c.brace_bad_fg = RGB(0x80, 0x00, 0x80);
    c.indent_guide = RGB(0xC0, 0xC0, 0xC0);
    c.indent_guide_active = RGB(0x40, 0x40, 0xFF);
    c.edge_line = RGB(0x80, 0xFF, 0xFF);
    c.whitespace_fg = RGB(0xFF, 0xB5, 0x6A);
    c.eol_box_bg = RGB(0x60, 0x60, 0x60);
    c.eol_box_fg = RGB(0xFF, 0xFF, 0xFF);
    c.diff_add = RGB(0xD4, 0xF8, 0xD4);
    c.diff_del = RGB(0xFF, 0xD7, 0xD7);
    c.diff_chg = RGB(0xFF, 0xF3, 0xC4);
    c.hex_active = RGB(0xC0, 0xC0, 0xC0);
    c.hex_companion = RGB(0xE8, 0xE8, 0xFF);
    c.spell = RGB(0xD1, 0x24, 0x2F);
    c.mark_styles = {RGB(0x80, 0xFF, 0xFF), RGB(0xFF, 0xC0, 0x80), RGB(0xFF, 0xFF, 0x80),
                     RGB(0xD0, 0xA0, 0xFF), RGB(0x80, 0xD0, 0x80)};
    return c;
}

EditorChromeColors npp_dark() {
    EditorChromeColors c{};
    c.palette = notepadpp_dark_tokens();
    c.bold_keywords = true;
    c.bold_operators = true;
    c.is_dark = true;
    c.caret = RGB(0xE0, 0xE0, 0xE0);
    c.current_line = RGB(0x2E, 0x2E, 0x40);
    c.selection = RGB(0x58, 0x58, 0x58);
    c.gutter_bg = RGB(0x2B, 0x2B, 0x2B);
    c.gutter_fg = RGB(0x8A, 0x8A, 0x8A);
    c.gutter_active_fg = RGB(0xE0, 0xE0, 0xE0);
    c.symbol_margin_bg = RGB(0x26, 0x26, 0x26);
    c.fold_margin_bg = RGB(0x24, 0x24, 0x24);
    c.fold_margin_bg2 = RGB(0x2A, 0x2A, 0x2A);
    c.fold_marker_fg = RGB(0x90, 0x90, 0x90);
    c.fold_marker_bg = RGB(0x1E, 0x1E, 0x1E);
    c.fold_marker_active = RGB(0xFF, 0x60, 0x60);
    c.fold_rule = RGB(0x90, 0x90, 0x90);
    c.border = RGB(0x3C, 0x3C, 0x3C);
    c.bookmark_fill = RGB(0x4C, 0x9C, 0xF6);
    c.bookmark_edge = RGB(0x2A, 0x60, 0xB0);
    c.hidden_marker = RGB(0x40, 0xC0, 0x40);
    c.smart_hl = RGB(0x2E, 0x6A, 0x2E);
    c.brace_fg = RGB(0xFF, 0x50, 0x50);
    c.brace_bad_fg = RGB(0xD0, 0x70, 0xFF);
    c.indent_guide = RGB(0x50, 0x50, 0x50);
    c.indent_guide_active = RGB(0x80, 0x80, 0xFF);
    c.edge_line = RGB(0x30, 0x60, 0x60);
    c.whitespace_fg = RGB(0x80, 0x68, 0x50);
    c.eol_box_bg = RGB(0x50, 0x50, 0x50);
    c.eol_box_fg = RGB(0xE0, 0xE0, 0xE0);
    c.diff_add = RGB(0x1F, 0x4A, 0x2A);
    c.diff_del = RGB(0x5A, 0x2A, 0x2A);
    c.diff_chg = RGB(0x4A, 0x45, 0x20);
    c.hex_active = RGB(0x58, 0x58, 0x58);
    c.hex_companion = RGB(0x2E, 0x2E, 0x40);
    c.spell = RGB(0xF8, 0x51, 0x49);
    c.mark_styles = {RGB(0x1E, 0x6E, 0x6E), RGB(0x80, 0x50, 0x20), RGB(0x6E, 0x6E, 0x1E),
                     RGB(0x5A, 0x3C, 0x80), RGB(0x2A, 0x5A, 0x2A)};
    return c;
}

/// Today's (v0.8.0) light chrome, kept for the GitHub Light theme.
EditorChromeColors github_light() {
    EditorChromeColors c = npp_light();
    c.palette = highlight::github_light_palette();
    c.bold_keywords = false;
    c.bold_operators = false;
    c.caret = RGB(0x24, 0x29, 0x2F);
    c.current_line = RGB(0xEE, 0xF4, 0xFC);
    c.selection = RGB(0xB6, 0xD7, 0xFF);
    c.gutter_bg = RGB(0xF6, 0xF8, 0xFA);
    c.gutter_fg = RGB(0x6E, 0x77, 0x81);
    c.gutter_active_fg = RGB(0x24, 0x29, 0x2F);
    c.symbol_margin_bg = RGB(0xF6, 0xF8, 0xFA);
    c.fold_margin_bg = RGB(0xF6, 0xF8, 0xFA);
    c.fold_margin_bg2 = RGB(0xF6, 0xF8, 0xFA);
    c.fold_marker_fg = RGB(0x8C, 0x95, 0x9F);
    c.border = RGB(0xD0, 0xD7, 0xDE);
    c.bookmark_fill = RGB(0x2F, 0x81, 0xF7);
    c.bookmark_edge = RGB(0x2F, 0x81, 0xF7);
    c.smart_hl = RGB(0xB4, 0xF0, 0xB4);
    c.brace_fg = RGB(0xCF, 0x22, 0x2E);
    c.indent_guide = RGB(0xD8, 0xDE, 0xE4);
    c.hex_active = RGB(0xB6, 0xD7, 0xFF);
    c.hex_companion = RGB(0xE2, 0xEC, 0xF8);
    return c;
}

EditorChromeColors one_dark() {
    EditorChromeColors c = npp_dark();
    c.palette = highlight::one_dark_palette();
    c.bold_keywords = false;
    c.bold_operators = false;
    c.caret = RGB(0xE6, 0xED, 0xF3);
    c.current_line = RGB(0x2A, 0x2D, 0x2E);
    c.selection = RGB(0x26, 0x4F, 0x78);
    c.gutter_bg = RGB(0x1E, 0x1E, 0x1E);
    c.gutter_fg = RGB(0x85, 0x85, 0x85);
    c.gutter_active_fg = RGB(0xE6, 0xED, 0xF3);
    c.symbol_margin_bg = RGB(0x1E, 0x1E, 0x1E);
    c.fold_margin_bg = RGB(0x1E, 0x1E, 0x1E);
    c.fold_margin_bg2 = RGB(0x1E, 0x1E, 0x1E);
    c.border = RGB(0x3C, 0x3C, 0x3C);
    c.bookmark_fill = RGB(0x2F, 0x81, 0xF7);
    c.bookmark_edge = RGB(0x2F, 0x81, 0xF7);
    c.smart_hl = RGB(0x3A, 0x5A, 0x3A);
    c.hex_active = RGB(0x26, 0x4F, 0x78);
    c.hex_companion = RGB(0x3A, 0x4A, 0x3A);
    return c;
}

const std::vector<EditorTheme>& table() {
    static const std::vector<EditorTheme> t{
        EditorTheme{L"Notepad++ 預設", 1, npp_light()},
        EditorTheme{L"Notepad++ 深色", 1, npp_dark()},
        EditorTheme{L"GitHub Light", 3, github_light()},
        EditorTheme{L"One Dark", 3, one_dark()},
    };
    return t;
}

}  // namespace

// ===== Notepad++-like token colours (single table; replace with
// highlight::notepadpp_default_palette() once available) =====
highlight::Palette notepadpp_light_tokens() noexcept {
    highlight::Palette p{};
    p.background = rgb(0xFF, 0xFF, 0xFF);
    p.plain = rgb(0x00, 0x00, 0x00);
    p.keyword = rgb(0x00, 0x00, 0xFF);       // blue, bold
    p.type = rgb(0x80, 0x00, 0xFF);          // purple
    p.string_lit = rgb(0x80, 0x80, 0x80);    // grey
    p.comment = rgb(0x00, 0x80, 0x00);       // green
    p.number = rgb(0xFF, 0x80, 0x00);        // orange
    p.preprocessor = rgb(0x80, 0x40, 0x00);  // brown
    p.op = rgb(0x00, 0x00, 0x80);            // dark blue, bold
    return p;
}

highlight::Palette notepadpp_dark_tokens() noexcept {
    highlight::Palette p{};
    p.background = rgb(0x1E, 0x1E, 0x1E);
    p.plain = rgb(0xDC, 0xDC, 0xDC);
    p.keyword = rgb(0x56, 0x9C, 0xD6);
    p.type = rgb(0xC5, 0x86, 0xC0);
    p.string_lit = rgb(0xA8, 0xA8, 0xA8);
    p.comment = rgb(0x6A, 0xA9, 0x55);
    p.number = rgb(0xF0, 0xA0, 0x50);
    p.preprocessor = rgb(0xC8, 0x96, 0x64);
    p.op = rgb(0x9C, 0xDC, 0xFE);
    return p;
}

int theme_count() noexcept { return static_cast<int>(table().size()); }

const EditorTheme& theme_at(int index) noexcept {
    const auto& t = table();
    if (index < 0 || index >= static_cast<int>(t.size())) {
        index = 0;
    }
    return t[static_cast<std::size_t>(index)];
}

const EditorChromeColors& resolve_theme(int index, bool dark_mode) noexcept {
    const EditorTheme& th = theme_at(index);
    if (dark_mode && !th.colors.is_dark) {
        return theme_at(th.dark_variant).colors;
    }
    return th.colors;
}

DocKey make_doc_key(const TextBuffer& buf) noexcept {
    DocKey k{};
    k.bytes = buf.byte_length();
    k.lines = buf.line_count();
    const std::string& s = buf.text();
    if (s.size() <= (std::size_t{1} << 20)) {
        k.hash = std::hash<std::string_view>{}(std::string_view{s});
    } else {
        // Very large documents: sample 64 KiB windows so per-paint cost stays bounded.
        std::size_t h = 0;
        const std::size_t step = s.size() / 32;
        for (std::size_t i = 0; i < 32; ++i) {
            const std::string_view w = std::string_view{s}.substr(i * step, 2048);
            h = h * 1000003U ^ std::hash<std::string_view>{}(w);
        }
        k.hash = h;
    }
    return k;
}

std::string_view leading_ws(std::string_view line) noexcept {
    std::size_t i = 0;
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) {
        ++i;
    }
    return line.substr(0, i);
}

}  // namespace notedit::editor

#endif  // _WIN32
