#pragma once

// Line-oriented editing commands (Notepad++ Edit > Line Operations / Comment / Column Editor).
//
// Every function is pure: it reads a `TextBuffer` and returns a `LineEditResult` describing what
// to do. The GUI applies `result.edits` with `TextBuffer::apply_edits` (one undo step) and then
// sets `result.selection` (offsets valid AFTER the edits are applied). All offsets are Unicode
// character offsets, as used by `TextBuffer`. Line numbers are 0-based. The edits are sorted,
// non-overlapping and expressed against the unmodified buffer. When nothing has to change
// `edits` is empty (`changed()` is false) and `selection` is the unchanged selection (functions
// that take a `Sel`) or the range of the input lines.
//
// "Phantom line": a text ending in '\n' has an empty last line that is not a real line. Commands
// never move text across it or join with it, so the final newline is always preserved.

#include "notedit/buffer.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace notedit::lineops {

/// Inclusive 0-based line range. Out-of-range / reversed values are clamped by every function.
struct LineRange {
    std::size_t first{0};
    std::size_t last{0};
};

/// Edits to apply plus the selection to set once they are applied.
struct LineEditResult {
    std::vector<TextEdit> edits{};
    Sel selection{};

    bool changed() const noexcept { return !edits.empty(); }
};

/// One indentation step: a tab, or `spaces` spaces.
struct IndentUnit {
    bool use_tab{true};
    std::size_t spaces{4};

    std::string text() const { return use_tab ? std::string("\t") : std::string(spaces, ' '); }
};

/// Comment delimiters of a language. Empty views mean "not supported".
struct CommentStyle {
    std::string_view line{};        ///< e.g. "//" or "#"
    std::string_view block_open{};  ///< e.g. "/*"
    std::string_view block_close{}; ///< e.g. "*/"

    constexpr bool empty() const noexcept { return line.empty() && block_open.empty(); }
    constexpr bool has_line() const noexcept { return !line.empty(); }
    constexpr bool has_block() const noexcept {
        return !block_open.empty() && !block_close.empty();
    }
};

enum class NumberPad {
    None,  ///< "1", "10"
    Zero,  ///< "01", "10"  (pad to the widest number of the sequence)
    Space, ///< " 1", "10"
};

/// Number sequence for the column editor.
struct NumberFill {
    std::int64_t start{0};
    std::int64_t step{1};
    std::size_t repeat{1}; ///< each value is used for `repeat` consecutive lines (0 acts as 1)
    NumberPad pad{NumberPad::None};
    int base{10};           ///< 2, 8, 10 or 16 (anything else acts as 10)
    bool uppercase{true};   ///< hex digits A-F instead of a-f
};

/// Lines touched by a selection: first line of the selection start to the line of its end. A
/// non-empty selection that ends exactly at column 0 of a later line does not include that line.
LineRange lines_of_selection(const TextBuffer& buf, const Sel& sel);

/// Swaps the block with the line above. `sel` is shifted so it stays on the moved text. No-op on
/// the first line.
LineEditResult move_lines_up(const TextBuffer& buf, LineRange range, const Sel& sel);
/// Swaps the block with the line below. No-op when the block ends on the last real line.
LineEditResult move_lines_down(const TextBuffer& buf, LineRange range, const Sel& sel);

/// Inserts a copy of the block below itself; `sel` is shifted onto the copy.
LineEditResult duplicate_lines(const TextBuffer& buf, LineRange range, const Sel& sel);

/// Notepad++ Ctrl+J. Joins the lines of the range into one (a single line is joined with the
/// next one). Leading spaces/tabs of every joined line are dropped; the pieces are separated by
/// exactly one space; lines that are empty after dropping whitespace add nothing. Selection =
/// the joined line.
LineEditResult join_lines(const TextBuffer& buf, LineRange range);

/// Splits lines wider than `max_width` display cells (CJK = 2 cells, tab = next tab stop). A
/// break replaces the last space/tab that still fits; with no such space the line is broken
/// hard at the limit (a character is never cut; every row keeps at least one character).
/// `max_width` 0 is a no-op. Selection = the affected lines after splitting.
LineEditResult split_lines(const TextBuffer& buf, LineRange range, std::size_t max_width,
                           std::size_t tab_width = 4);

/// Inserts an empty line above / below `line`; the caret (selection) goes onto the new line.
LineEditResult insert_blank_line_above(const TextBuffer& buf, std::size_t line);
LineEditResult insert_blank_line_below(const TextBuffer& buf, std::size_t line);

/// Inserts one indent unit at the start of every non-empty line of the range.
LineEditResult indent_lines(const TextBuffer& buf, LineRange range, const IndentUnit& unit);
/// Removes one indent step: a leading tab, or up to `unit.spaces` leading spaces.
LineEditResult unindent_lines(const TextBuffer& buf, LineRange range, const IndentUnit& unit);

/// Notepad++ Ctrl+Q. If every non-blank line of the range is commented, removes the comment of
/// each, otherwise comments every non-blank line (already commented lines get a second marker,
/// so toggling twice always restores the text). The marker goes after the indentation and is
/// followed by one space. Without a line delimiter but with a block delimiter (HTML, CSS) each
/// line is wrapped in its own block comment.
LineEditResult toggle_line_comment(const TextBuffer& buf, LineRange range,
                                   const CommentStyle& style);
/// Comments every non-blank line of the range.
LineEditResult set_line_comment(const TextBuffer& buf, LineRange range, const CommentStyle& style);
/// Uncomments every commented line of the range (others untouched).
LineEditResult remove_line_comment(const TextBuffer& buf, LineRange range,
                                   const CommentStyle& style);

/// Wraps the character range [char_start, char_end) in "open ... close" (with one space inside
/// each delimiter). An empty range inserts an empty comment with the caret inside. Selection =
/// the commented text. No-op when the style has no block delimiters.
LineEditResult block_comment(const TextBuffer& buf, std::size_t char_start, std::size_t char_end,
                             const CommentStyle& style);
/// If the range (ignoring surrounding whitespace) starts with the open and ends with the close
/// delimiter, removes both (and one adjacent space each). Otherwise a no-op.
LineEditResult block_uncomment(const TextBuffer& buf, std::size_t char_start,
                               std::size_t char_end, const CommentStyle& style);

/// Column editor, text mode: inserts `text` into every line of the range at 0-based display
/// column `display_column` (CJK = 2 cells, tabs expand to `tab_width` stops). Lines shorter than
/// the column are padded with spaces. If the column falls inside a wide character the text is
/// inserted after it. Selection = the affected lines.
LineEditResult column_fill_text(const TextBuffer& buf, LineRange range, std::size_t display_column,
                                std::string_view text, std::size_t tab_width = 4);
/// Column editor, number mode: like column_fill_text with the sequence `fill.start`,
/// start+step, ... (each repeated `fill.repeat` times). Negative numbers get a '-' prefix in
/// every base. Padding is relative to the widest number of the sequence.
LineEditResult column_fill_numbers(const TextBuffer& buf, LineRange range,
                                   std::size_t display_column, const NumberFill& fill,
                                   std::size_t tab_width = 4);

/// Comment delimiters for a language id ("cpp", "python", "html", ...). Unknown ids, and "diff"
/// (which has no comment syntax), give an empty style. "json" uses JSONC delimiters.
CommentStyle comment_style_for(std::string_view lang);

} // namespace notedit::lineops
