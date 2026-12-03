#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <regex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace notedit::search {

struct SearchOptions {
    bool match_case{false};
    bool whole_word{false};
    bool use_regex{false};
    /// Notepad++ "Extended" mode: the needle may contain \n \r \t \0 \ \xHH \uHHHH \oOOO \dDDD
    /// \bBBBBBBBB (see unescape_extended). Ignored when `use_regex` is set.
    bool extended{false};
    /// Regex mode only: `.` also matches line breaks ("dot matches newline").
    bool dot_matches_newline{false};
};

struct MatchSpan {
    std::size_t start{0};
    std::size_t end{0};

    constexpr bool operator==(const MatchSpan& other) const noexcept = default;
};

struct CompiledQuery {
    std::regex regex{};
    std::string pattern{};
    /// Variant of `regex` whose `.` consumes one whole UTF-8 character instead of one byte; used
    /// automatically for text that contains non-ASCII bytes. Only built for regex patterns that
    /// contain a `.` outside character classes.
    std::regex utf8_regex{};
    bool has_utf8_regex{false};
};

/// Result of a counted replacement.
struct ReplaceResult {
    std::string text{};          ///< the whole resulting text
    std::size_t replacements{0}; ///< number of matches replaced
    std::size_t range_end{0};    ///< byte offset where the replaced range now ends
};

struct FileHit {
    std::filesystem::path path{};
    std::size_t line{0}; // 1-based line number
    std::size_t col{0};  // 1-based column
    std::string preview{};
};

struct ReplaceInFilesReport {
    std::size_t files_scanned{0};
    std::size_t files_modified{0};
    std::size_t total_replacements{0};
    std::vector<std::pair<std::filesystem::path, std::filesystem::path>> backups{};
    std::vector<std::string> errors{};
};

/// Compiles a search query. Throws std::runtime_error on empty needle or invalid regex.
/// Regex semantics: ECMAScript, `^` / `$` match at every line start / end, and `.` does not
/// match line breaks unless `dot_matches_newline`. All offsets in this header are BYTE offsets
/// into UTF-8 text; matches never start or end inside a multi-byte character (so zero-length
/// matches such as `a*` are only reported on character boundaries).
CompiledQuery compile(std::string_view needle, const SearchOptions& options);

/// Notepad++ "Extended" escapes: \n \r \t \0 \ \xHH \uHHHH \oOOO (octal) \dDDD (decimal)
/// \bBBBBBBBB (binary). \x, \o, \d and \b produce one character of that value (values >= 0x80 are
/// emitted as the Unicode character U+0080..U+00FF, so the result stays valid UTF-8). Malformed
/// or unknown escapes (too few digits, value out of range, lone surrogate, "\q", a trailing
/// backslash) are kept literally. Also usable on a replacement string.
std::string unescape_extended(std::string_view text);

/// Finds next (forward) or previous (backward) match, wrapping around the ends of `text` unless
/// `wrap` is false. Forward search starts at `from_end`, backward search looks for a match that
/// starts before `from_start`; a zero-length match at `from_end` is skipped so repeated calls
/// advance.
std::optional<MatchSpan> find_next(const CompiledQuery& query, std::string_view text,
                                   std::size_t from_start, std::size_t from_end, bool forward,
                                   bool wrap = true);

/// Returns every match in order (zero-length matches included, each position at most once).
/// `max_matches` 0 means unlimited.
std::vector<MatchSpan> find_all(const CompiledQuery& query, std::string_view text,
                                std::size_t max_matches = 0);

/// Sorted, distinct 0-based indices of the lines that contain (any part of) a match, for
/// "Mark > Bookmark line". A match spanning several lines marks all of them. A text ending in
/// '\n' has a final empty line that can match `^` / `$`.
std::vector<std::size_t> matching_lines(const CompiledQuery& query, std::string_view text);

/// Counts matches that lie completely inside the byte range [begin, end) ("In selection").
std::size_t count_matches_in_range(const CompiledQuery& query, std::string_view text,
                                   std::size_t begin, std::size_t end);

/// Replaces every match inside the byte range [begin, end) and reports how many were replaced.
ReplaceResult replace_all_in_range(const CompiledQuery& query, std::string_view text,
                                   std::size_t begin, std::size_t end, std::string_view replacement,
                                   bool expand_groups = true);

/// Like replace_all but also reports the number of replacements.
ReplaceResult replace_all_counted(const CompiledQuery& query, std::string_view text,
                                  std::string_view replacement, bool expand_groups = true);

/// Counts all matches in `text`.
std::size_t count_matches(const CompiledQuery& query, std::string_view text);

/// Replaces all matches in `text`. Supports `$1`..`$9` group references when `expand_groups` is
/// true.
std::string replace_all(const CompiledQuery& query, std::string_view text,
                        std::string_view replacement, bool expand_groups = true);

/// Checks if `filename` matches semicolon-delimited glob filters (e.g. "*.cpp;*.hpp").
bool matches_glob_filter(std::string_view filename, std::string_view filter);

/// Searches files under `root` skipping `.git`, `target`, `node_modules`, and binary files.
/// Hidden folders (dot-prefixed or with the Windows hidden attribute) are skipped unless
/// `include_hidden` (also for replace_in_files).
std::vector<FileHit> find_in_files(const std::filesystem::path& root, const CompiledQuery& query,
                                   std::string_view glob_filter = "", bool recursive = true,
                                   std::size_t max_file_bytes = 64ULL * 1024ULL * 1024ULL,
                                   bool include_hidden = false);

/// Replaces matches across files under `root`, creating `.bak` backups before atomic writes.
ReplaceInFilesReport replace_in_files(const std::filesystem::path& root, const CompiledQuery& query,
                                      std::string_view replacement, bool expand_groups,
                                      std::string_view glob_filter = "", bool recursive = true,
                                      std::size_t max_file_bytes = 64ULL * 1024ULL * 1024ULL,
                                      bool include_hidden = false);

} // namespace notedit::search
