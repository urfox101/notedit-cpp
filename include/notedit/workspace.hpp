#pragma once

#include <cstddef>
#include <filesystem>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace notedit::workspace {

struct TreeRow {
    std::filesystem::path path{};
    std::size_t depth{0};
    bool is_dir{false};
    bool is_open{false};
};

struct Symbol {
    std::string name{};
    std::size_t line{0}; // 0-based line index
    std::size_t depth{0};
};

enum class DiffTag {
    Equal,
    Added,
    Deleted,
    Changed,
};

struct DiffRow {
    DiffTag tag{DiffTag::Equal};
    std::size_t left_line{0};  // 1-based, 0 if absent
    std::size_t right_line{0}; // 1-based, 0 if absent
    std::string left_text{};
    std::string right_text{};
};

/// Flattens a folder workspace tree (folders first, skipping .git/target/node_modules).
std::vector<TreeRow> flatten_tree(const std::filesystem::path& root,
                                  const std::set<std::filesystem::path>& expanded,
                                  std::size_t limit = 5000);

/// Extracts function/class/heading symbols for the Function List sidebar.
std::vector<Symbol> extract_symbols(std::string_view lang, std::string_view text);

/// Computes a side-by-side line diff between `left_text` and `right_text`.
std::vector<DiffRow> diff_lines(std::string_view left_text, std::string_view right_text);

} // namespace notedit::workspace
