#pragma once

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace notedit {

/// Selection in Unicode character offsets. `anchor == head` is a caret.
struct Sel {
    std::size_t anchor{0};
    std::size_t head{0};
    std::optional<std::size_t> goal{};

    static constexpr Sel caret(std::size_t pos) noexcept { return Sel{pos, pos, std::nullopt}; }
    static constexpr Sel range(std::size_t a, std::size_t h) noexcept {
        return Sel{a, h, std::nullopt};
    }

    constexpr std::size_t start() const noexcept { return std::min(anchor, head); }
    constexpr std::size_t end() const noexcept { return std::max(anchor, head); }
    constexpr bool is_empty() const noexcept { return anchor == head; }

    constexpr bool operator==(const Sel& other) const noexcept = default;
};

/// Single text replacement in character offsets.
struct TextEdit {
    std::size_t start{0};
    std::size_t end{0};
    std::string replacement{};
};

/// Edit grouping classification for undo coalescing.
enum class EditKind {
    Insert,
    Delete,
    Replace,
    Other,
};

struct MarkdownListContinuation {
    std::string prefix{};
    bool item_is_empty{false};
};

struct VisualRow {
    std::size_t line{0};
    std::size_t char_start{0};
    std::size_t char_end{0};
    bool is_continuation{false};
};

/// Sort selections and merge overlapping ones. Returns the new primary index.
std::size_t normalize_selections(std::vector<Sel>& sels, std::size_t primary);

/// Detects Markdown list item continuation at end of line (unordered, ordered, task list).
std::optional<MarkdownListContinuation> markdown_list_next(std::string_view line);

/// Headless UTF-8 text buffer with O(log N) line lookup, multi-cursor edits,
/// transaction-based undo/redo, bracket matching, and word-wrap layout.
class TextBuffer {
  public:
    TextBuffer() = default;
    explicit TextBuffer(std::string content);

    const std::string& text() const noexcept { return content_; }
    std::size_t byte_length() const noexcept { return content_.size(); }
    std::size_t char_length() const noexcept;
    std::size_t line_count() const noexcept;

    /// Returns the 0-based line content (including trailing '\n' if present).
    std::string_view line_view(std::size_t line_index) const;
    /// Returns the 0-based line content without trailing '\n'.
    std::string_view line_text(std::size_t line_index) const;

    std::size_t line_to_char(std::size_t line_index) const;
    std::size_t char_to_line(std::size_t char_offset) const;

    /// Applies a batch of non-overlapping sorted edits as one undo transaction.
    void apply_edits(const std::vector<TextEdit>& edits, EditKind kind = EditKind::Other);

    /// Replaces the entire buffer content as one undo transaction.
    void set_text(std::string new_content, EditKind kind = EditKind::Replace);

    /// Inserts `str` at all current selections (multi-cursor aware).
    void insert_at_selections(std::string_view str);

    bool can_undo() const noexcept { return !undo_stack_.empty(); }
    bool can_redo() const noexcept { return !redo_stack_.empty(); }
    bool undo();
    bool redo();

    /// Tracks clean/dirty state relative to the last saved revision.
    void mark_saved() noexcept { saved_revision_ = revision_; }
    bool is_modified() const noexcept { return revision_ != saved_revision_; }

    const std::vector<Sel>& selections() const noexcept { return sels_; }
    std::size_t primary_selection() const noexcept { return primary_; }
    void set_selections(std::vector<Sel> sels, std::size_t primary = 0);

    /// Finds matching bracket for the character at `char_pos` ((), [], {}).
    std::optional<std::size_t> find_matching_bracket(std::size_t char_pos) const;

    /// Computes visual rows for word-wrapping at `max_cols` cells (0 = no wrap).
    std::vector<VisualRow> build_layout(std::size_t max_cols, std::size_t tab_width = 4) const;

    /// Detects foldable line ranges (start_line -> end_line) using brace depth.
    std::vector<std::pair<std::size_t, std::size_t>> detect_fold_ranges() const;

  private:
    struct UndoEntry {
        std::string before{};
        std::string after{};
        std::vector<Sel> sels_before{};
        std::vector<Sel> sels_after{};
        EditKind kind{EditKind::Other};
        std::uint64_t rev_before{0};
        std::uint64_t rev_after{0};
    };

    void rebuild_line_index();
    void apply_raw_edits(const std::vector<TextEdit>& edits);

    std::string content_{};
    std::vector<std::size_t> line_starts_{0};
    std::vector<Sel> sels_{Sel::caret(0)};
    std::size_t primary_{0};
    std::vector<UndoEntry> undo_stack_{};
    std::vector<UndoEntry> redo_stack_{};
    std::uint64_t revision_{0};
    std::uint64_t saved_revision_{0};
};

} // namespace notedit
