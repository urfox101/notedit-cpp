#pragma once

#include <cstddef>
#include <optional>
#include <set>
#include <string_view>
#include <utility>
#include <vector>

namespace notedit::folding {

/// A foldable region. Collapsing it hides the lines `(start_line, end_line]`, i.e. the
/// header line `start_line` stays visible and `end_line` (the closing brace / `end` /
/// `</tag>` line, or the last line of an indented block) is hidden. Exception: for a
/// `} else {` style line that closes one range and opens the next, the first range ends
/// one line earlier so the `} else {` header stays visible.
///
/// Line numbers are 0-based. `level` is the nesting depth (0 = outermost).
struct FoldRange {
    std::size_t start_line{0};
    std::size_t end_line{0};
    std::size_t level{0};

    friend bool operator==(const FoldRange&, const FoldRange&) = default;
};

/// Computes fold ranges for `text` in language `lang` (a registry id such as "cpp").
///
/// Strategies, combined per language and merged:
///   * braces `{}` (C-like, JSON also `[]`, Lisp `()`), ignoring braces in comments/strings
///   * indentation (python, yaml)
///   * tags (html, xml; void elements such as `<br>` are not foldable)
///   * headings (markdown `#`, LaTeX `\section`..), sections (ini/toml/registry/inno),
///     diff hunks
///   * keywords (`begin/end`, `if/fi`, `function/end`, `Sub/End Sub`, `#if/#endif`,
///     `#region/#endregion`, LaTeX `\begin/\end`, CMake `if/endif`, ...)
///   * multi-line comments, multi-line strings, heredocs, Markdown fences
///
/// The result is sorted by `start_line`, has at most one range per start line (the
/// outermost one), and every range has `end_line > start_line`.
/// Runs in O(total length * nesting depth) and is safe on 50k+ line files.
std::vector<FoldRange> compute_fold_ranges(std::string_view lang, std::string_view text);

/// Finds the range whose header is `line` (ranges must come from compute_fold_ranges).
std::optional<FoldRange> range_starting_at(const std::vector<FoldRange>& ranges, std::size_t line);

/// Maps between document lines and visible rows given the set of collapsed header lines.
/// Collapsed lines that are not the start of any range are ignored. Memory and lookup
/// cost depend on the number of collapsed regions, not on the document length.
class FoldView {
public:
    FoldView() = default;
    FoldView(const std::vector<FoldRange>& ranges, const std::set<std::size_t>& collapsed_starts,
             std::size_t line_count);

    [[nodiscard]] std::size_t line_count() const noexcept { return line_count_; }
    [[nodiscard]] std::size_t visible_count() const noexcept { return line_count_ - hidden_total_; }

    /// True if the document line is hidden inside a collapsed range.
    [[nodiscard]] bool is_hidden(std::size_t doc_line) const noexcept;

    /// Doc line -> visible row; std::nullopt when the line is hidden.
    [[nodiscard]] std::optional<std::size_t> visible_row(std::size_t doc_line) const noexcept;

    /// Doc line -> visible row, mapping hidden lines to the row of their collapsed header.
    [[nodiscard]] std::size_t row_for_line(std::size_t doc_line) const noexcept;

    /// Visible row -> doc line. Rows >= visible_count() map past the end
    /// (`line_count() + (row - visible_count())`).
    [[nodiscard]] std::size_t doc_line(std::size_t row) const noexcept;

    /// Merged hidden intervals, inclusive `[first, last]` doc lines, sorted.
    [[nodiscard]] const std::vector<std::pair<std::size_t, std::size_t>>& hidden_intervals()
        const noexcept {
        return hidden_;
    }

private:
    std::size_t line_count_{0};
    std::size_t hidden_total_{0};
    std::vector<std::pair<std::size_t, std::size_t>> hidden_{};
    std::vector<std::size_t> hidden_prefix_{}; // hidden lines in intervals [0, k)
    std::vector<std::size_t> visible_before_{}; // visible lines before interval k
};

} // namespace notedit::folding
