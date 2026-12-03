#pragma once
// Editor canvas view model for the Win32 GUI: view options, chrome colour themes and
// per-document view state (folds, hidden lines, marks). Pure data + small helpers; the
// painting itself lives in MainWindow (src/win32_gui.cpp).

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "notedit/buffer.hpp"
#include "notedit/folding.hpp"
#include "notedit/highlight.hpp"

namespace notedit::editor {

/// All editor-surface toggles. Defaults mirror Notepad++'s out-of-the-box behaviour.
struct EditorViewOptions {
    // --- show symbols ---
    bool show_whitespace{false};      ///< space dots + tab arrows
    bool show_eol{false};             ///< CR LF / LF / CR boxes at line ends
    bool show_indent_guides{true};    ///< dotted vertical indent guides
    bool show_wrap_symbol{false};     ///< hook arrow at the end of wrapped rows
    // --- margins ---
    bool show_bookmark_margin{true};  ///< symbol margin (bookmarks, hidden-line arrows)
    bool show_fold_margin{true};      ///< folder margin with boxed +/- markers
    // --- highlighting ---
    bool highlight_current_line{true};
    bool smart_highlight{true};       ///< green box on other occurrences of the selected word
    bool brace_highlight{true};       ///< matching brace red bold + active indent guide
    int edge_column{0};               ///< vertical edge line at this column; 0 = off
    // --- layout ---
    double line_spacing{1.0};         ///< row height multiplier (1.0 = font height + 2 px)
    // --- caret ---
    int caret_width{1};               ///< insert-caret width in px at 96 DPI (1..3)
    bool overwrite_caret_underline{false};  ///< false = block caret in overwrite mode
    // --- editing ---
    int auto_indent{1};               ///< 0 = off, 1 = basic (copy), 2 = advanced (+indent after { or :)
    bool auto_close_brackets{false};  ///< () [] {}
    bool auto_close_quotes{false};    ///< "" ''
    bool smart_home{true};            ///< Home -> first non-blank, then column 0
    bool scroll_beyond_last_line{false};
    bool tab_inserts_spaces{false};   ///< Tab key inserts spaces (JSON always uses spaces)
    bool multi_edit{true};            ///< Ctrl+click adds a caret
};

/// Chrome colours of one editor theme. Token colours are in `palette`.
struct EditorChromeColors {
    highlight::Palette palette{};
    /// Font-weight rules passed to highlight::style_for (bold keywords, italic emphasis...).
    highlight::ThemeId token_theme{highlight::ThemeId::Standard};
    bool is_dark{false};
    COLORREF caret{};
    COLORREF current_line{};
    COLORREF selection{};
    COLORREF gutter_bg{};         ///< line-number margin
    COLORREF gutter_fg{};
    COLORREF gutter_active_fg{};
    COLORREF symbol_margin_bg{};  ///< bookmark margin
    COLORREF fold_margin_bg{};
    COLORREF fold_margin_bg2{};   ///< checkerboard second colour
    COLORREF fold_marker_fg{};    ///< box outline + connector lines
    COLORREF fold_marker_bg{};    ///< box fill
    COLORREF fold_marker_active{};///< connector lines of the fold containing the caret
    COLORREF fold_rule{};         ///< horizontal rule under a collapsed line
    COLORREF border{};
    COLORREF bookmark_fill{};
    COLORREF bookmark_edge{};
    COLORREF hidden_marker{};     ///< green hide-lines arrows
    COLORREF smart_hl{};
    COLORREF brace_fg{};
    COLORREF brace_bad_fg{};
    COLORREF indent_guide{};
    COLORREF indent_guide_active{};
    COLORREF edge_line{};
    COLORREF whitespace_fg{};
    COLORREF eol_box_bg{};
    COLORREF eol_box_fg{};
    COLORREF diff_add{};
    COLORREF diff_del{};
    COLORREF diff_chg{};
    COLORREF hex_active{};
    COLORREF hex_companion{};
    COLORREF spell{};
    std::array<COLORREF, 5> mark_styles{};  ///< Mark styles 1..5 (cyan, orange, yellow, purple, green)
};

struct EditorTheme {
    const wchar_t* name;
    int dark_variant;  ///< theme index used when the app is in dark mode (self for dark themes)
    EditorChromeColors colors;
};

/// Theme table: 0 "Notepad++ 預設", 1 "Notepad++ 深色", 2 "GitHub Light", 3 "One Dark".
int theme_count() noexcept;
const EditorTheme& theme_at(int index) noexcept;
/// Resolves the theme actually used: dark_mode switches to the dark variant of the family.
const EditorChromeColors& resolve_theme(int index, bool dark_mode) noexcept;

/// Fold/hidden-line/mark cache key: changes whenever the document text changes.
struct DocKey {
    std::size_t bytes{static_cast<std::size_t>(-1)};
    std::size_t lines{0};
    std::size_t hash{0};
    bool operator==(const DocKey&) const noexcept = default;
};
DocKey make_doc_key(const TextBuffer& buf) noexcept;

/// Per-document editor state (lives in DocumentTab::ed).
struct EditorDocState {
    // folding
    std::set<std::size_t> collapsed{};  ///< header lines of collapsed folds
    std::vector<std::pair<std::size_t, std::size_t>> hidden_ranges{};  ///< hide-lines, inclusive
    std::vector<std::pair<std::size_t, std::size_t>> fold_ranges{};    ///< header -> last line
    std::vector<std::size_t> fold_levels{};   ///< nesting level of fold_ranges[i] (0 = outermost)
    std::vector<std::uint16_t> fold_depth{};  ///< ranges covering line (start < line <= end)
    std::vector<std::uint8_t> fold_flags{};   ///< bit0 header, bit1 range end
    std::vector<std::uint8_t> hidden{};       ///< 1 = line not displayed
    bool any_hidden{false};
    DocKey fold_key{};
    std::size_t fold_version{0};       ///< bumped when collapsed / hidden_ranges change
    std::size_t fold_version_built{static_cast<std::size_t>(-1)};
    std::size_t last_line_count{0};
    std::size_t last_caret_line{0};
    // visual rows cache (wrap and/or hidden lines)
    std::vector<VisualRow> rows{};
    bool rows_identity{true};
    DocKey rows_key{};
    std::size_t rows_wrap{static_cast<std::size_t>(-1)};
    std::size_t rows_tab{0};
    std::size_t rows_fold_version{static_cast<std::size_t>(-1)};
    // rectangular selection
    bool rect_active{false};
    std::size_t rect_anchor_line{0};
    std::size_t rect_anchor_col{0};  ///< cell column
    std::size_t rect_head_line{0};
    std::size_t rect_head_col{0};
    // mark styles 1..5: needles and computed char ranges
    std::array<std::vector<std::string>, 5> mark_needles{};
    std::array<std::vector<std::pair<std::size_t, std::size_t>>, 5> mark_ranges{};
    DocKey marks_key{};
    // edit tracking: copy of the text as last seen, used to diff any edit (by anyone)
    std::string snapshot{};
    bool snap_valid{false};
    std::size_t text_version{0};
    std::string built_lang{};  ///< language the lexer/fold caches were built for
    // stateful lexing: lex_states[l] = lexer state at the start of line l
    std::vector<highlight::LineState> lex_states{};
    std::size_t lex_valid{1};     ///< states [0, lex_valid) are exact
    std::size_t lex_hint_end{1};  ///< states [lex_valid, lex_hint_end) are pre-edit hints
    std::size_t lex_conv_min{0};  ///< hints are only trusted at lines >= this
    // auto-close type-over: position of an auto-inserted closing char
    std::size_t typeover_pos{static_cast<std::size_t>(-1)};
};

/// Leading whitespace of a line.
std::string_view leading_ws(std::string_view line) noexcept;

/// Notepad++-style "文件地圖" (document map): a miniature of the document with a viewport box.
/// Self-contained child window; the host supplies data through callbacks and docks it.
class DocumentMapView {
  public:
    struct Source {
        std::function<std::size_t()> line_count{};
        /// UTF-8 line text without the newline.
        std::function<std::string(std::size_t line)> line_text{};
        /// Optional syntax tokens for a line (byte offsets into line_text).
        std::function<std::vector<highlight::Token>(std::size_t line, std::string_view text)>
            line_tokens{};
        std::function<std::size_t()> first_visible_line{};
        std::function<std::size_t()> visible_line_count{};
        /// Called on click/drag with the line that should become the editor's first visible line.
        std::function<void(std::size_t top_line)> scroll_to{};
    };

    DocumentMapView() = default;
    DocumentMapView(const DocumentMapView&) = delete;
    DocumentMapView& operator=(const DocumentMapView&) = delete;
    ~DocumentMapView();

    /// Creates the child window (initially visible, zero-size until the host moves it).
    bool create(HWND parent, HINSTANCE hinst);
    HWND hwnd() const noexcept { return hwnd_; }
    void set_source(Source src) { src_ = std::move(src); }
    /// Copies the colours used for background, text tokens and the viewport box.
    void set_colors(const EditorChromeColors& colors) { colors_ = colors; }
    /// Repaints (call after edits, scrolling or theme changes).
    void refresh() const noexcept;

  private:
    static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    void paint(HDC hdc, const RECT& rc) const;
    std::size_t map_first_line(int height) const;
    void scroll_from_y(int y);
    int row_h() const noexcept;

    HWND hwnd_{nullptr};
    Source src_{};
    EditorChromeColors colors_{};
    bool dragging_{false};
};

}  // namespace notedit::editor
