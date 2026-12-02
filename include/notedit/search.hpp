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
};

struct MatchSpan {
    std::size_t start{0};
    std::size_t end{0};

    constexpr bool operator==(const MatchSpan& other) const noexcept = default;
};

struct CompiledQuery {
    std::regex regex{};
    std::string pattern{};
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
CompiledQuery compile(std::string_view needle, const SearchOptions& options);

/// Finds next (forward) or previous (backward) match with wrap-around.
std::optional<MatchSpan> find_next(const CompiledQuery& query, std::string_view text,
                                   std::size_t from_start, std::size_t from_end, bool forward);

/// Counts all matches in `text`.
std::size_t count_matches(const CompiledQuery& query, std::string_view text);

/// Replaces all matches in `text`. Supports `$1`..`$9` group references when `expand_groups` is
/// true.
std::string replace_all(const CompiledQuery& query, std::string_view text,
                        std::string_view replacement, bool expand_groups = true);

/// Checks if `filename` matches semicolon-delimited glob filters (e.g. "*.cpp;*.hpp").
bool matches_glob_filter(std::string_view filename, std::string_view filter);

/// Searches files under `root` skipping `.git`, `target`, `node_modules`, and binary files.
std::vector<FileHit> find_in_files(const std::filesystem::path& root, const CompiledQuery& query,
                                   std::string_view glob_filter = "", bool recursive = true,
                                   std::size_t max_file_bytes = 64ULL * 1024ULL * 1024ULL);

/// Replaces matches across files under `root`, creating `.bak` backups before atomic writes.
ReplaceInFilesReport replace_in_files(const std::filesystem::path& root, const CompiledQuery& query,
                                      std::string_view replacement, bool expand_groups,
                                      std::string_view glob_filter = "", bool recursive = true,
                                      std::size_t max_file_bytes = 64ULL * 1024ULL * 1024ULL);

} // namespace notedit::search
