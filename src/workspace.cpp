#include "notedit/workspace.hpp"

#include <algorithm>
#include <cctype>
#include <regex>
#include <set>
#include <utility>

namespace notedit::workspace {

namespace {

const std::set<std::string_view>& skip_dirs() {
    static const std::set<std::string_view> kSkip = {
        ".git", "target", "node_modules", ".hg", ".svn", "__pycache__", ".idea", ".vs",
    };
    return kSkip;
}

std::string to_lower_ascii(std::string_view s) {
    std::string out(s);
    for (char& ch : out) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return out;
}

void walk_dir(const std::filesystem::path& dir, std::size_t depth,
              const std::set<std::filesystem::path>& expanded, std::vector<TreeRow>& out,
              std::size_t limit) {
    std::error_code ec;
    std::vector<std::pair<std::filesystem::path, bool>> entries;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        const std::string name = entry.path().filename().string();
        const bool is_dir = entry.is_directory(ec);
        if (is_dir && skip_dirs().contains(name)) {
            continue;
        }
        entries.emplace_back(entry.path(), is_dir);
    }

    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) {
        if (a.second != b.second) {
            return a.second > b.second; // directories first
        }
        return to_lower_ascii(a.first.filename().string()) <
               to_lower_ascii(b.first.filename().string());
    });

    for (const auto& [path, is_dir] : entries) {
        if (out.size() >= limit) {
            return;
        }
        const bool is_open = is_dir && expanded.contains(path);
        out.push_back(TreeRow{path, depth, is_dir, is_open});
        if (is_open && depth < 32) {
            walk_dir(path, depth + 1, expanded, out, limit);
        }
    }
}

std::vector<std::string_view> split_lines(std::string_view text) {
    std::vector<std::string_view> lines;
    std::size_t start = 0;
    while (true) {
        const std::size_t nl = text.find('\n', start);
        if (nl == std::string_view::npos) {
            lines.push_back(text.substr(start));
            break;
        }
        lines.push_back(text.substr(start, nl - start));
        start = nl + 1;
    }
    return lines;
}

} // namespace

std::vector<TreeRow> flatten_tree(const std::filesystem::path& root,
                                  const std::set<std::filesystem::path>& expanded,
                                  std::size_t limit) {
    std::vector<TreeRow> out;
    if (std::filesystem::is_directory(root)) {
        walk_dir(root, 0, expanded, out, limit);
    }
    return out;
}

std::vector<Symbol> extract_symbols(std::string_view lang, std::string_view text) {
    std::vector<std::regex> patterns;
    if (lang == "rust") {
        patterns.emplace_back(
            R"(^\s*(?:pub(?:\([^)]*\))?\s+)?(?:const\s+|async\s+|unsafe\s+)?fn\s+([A-Za-z_]\w*))");
        patterns.emplace_back(
            R"(^\s*(?:pub(?:\([^)]*\))?\s+)?(?:struct|enum|trait|mod)\s+([A-Za-z_]\w*))");
    } else if (lang == "python") {
        patterns.emplace_back(R"(^\s*(?:async\s+)?def\s+([A-Za-z_]\w*))");
        patterns.emplace_back(R"(^\s*class\s+([A-Za-z_]\w*))");
    } else if (lang == "javascript" || lang == "typescript") {
        patterns.emplace_back(
            R"(^\s*(?:export\s+)?(?:default\s+)?(?:async\s+)?function\s*\*?\s*([A-Za-z_$][\w$]*))");
        patterns.emplace_back(R"(^\s*(?:export\s+)?(?:default\s+)?class\s+([A-Za-z_$][\w$]*))");
    } else if (lang == "c" || lang == "cpp" || lang == "cs" || lang == "java") {
        patterns.emplace_back(
            R"(^\s*(?:(?:public|private|protected|static|virtual|inline|extern|const|constexpr)\s+)*[A-Za-z_][\w:<>,\*&\[\]\s]*?[\s\*&]([A-Za-z_~][\w:~]*)\s*\([^;{]*\)\s*(?:const\s*)?(?:noexcept\s*)?(?:override\s*)?\{?\s*$)");
        patterns.emplace_back(
            R"(^\s*(?:class|struct|enum(?:\s+class)?|namespace|interface)\s+([A-Za-z_]\w*))");
    } else if (lang == "markdown") {
        patterns.emplace_back(R"(^(#{1,6})\s+(.+?)\s*#*\s*$)");
    } else if (lang == "toml" || lang == "ini") {
        patterns.emplace_back(R"(^\s*\[+([^\]]+)\]+)");
    } else if (lang == "powershell") {
        patterns.emplace_back(R"(^\s*(?:function|filter|class)\s+([A-Za-z_][\w-]*))",
                              std::regex_constants::ECMAScript | std::regex_constants::icase);
    } else if (lang == "shell") {
        patterns.emplace_back(R"(^\s*(?:function\s+)?([A-Za-z_][\w-]*)\s*\(\)\s*\{?)");
    } else if (lang == "sql") {
        patterns.emplace_back(
            R"(^\s*create\s+(?:or\s+replace\s+)?(?:function|procedure|table|view)\s+([\w\.\"]+))",
            std::regex_constants::ECMAScript | std::regex_constants::icase);
    } else if (lang == "yaml") {
        patterns.emplace_back(R"(^([A-Za-z_][\w-]*):)");
    }

    if (patterns.empty()) {
        return {};
    }

    static const std::set<std::string_view> kSkipKeywords = {
        "if", "for", "while", "switch", "return", "else", "catch", "sizeof", "new", "delete", "do",
    };

    std::vector<Symbol> out;
    const auto lines = split_lines(text);
    bool in_fence = false;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const std::string line(lines[i]);
        if (line.size() > 2000) {
            continue;
        }
        if (lang == "markdown") {
            std::string_view trimmed = lines[i];
            while (!trimmed.empty() && (trimmed.front() == ' ' || trimmed.front() == '\t')) {
                trimmed.remove_prefix(1);
            }
            if (trimmed.starts_with("```")) {
                in_fence = !in_fence;
                continue;
            }
            if (in_fence) {
                continue;
            }
            std::smatch m;
            if (std::regex_search(line, m, patterns[0])) {
                out.push_back(Symbol{m[2].str(), i, m[1].str().size() - 1});
            }
            continue;
        }
        for (const auto& re : patterns) {
            std::smatch m;
            if (std::regex_search(line, m, re) && m.size() >= 2) {
                const std::string name = m[1].str();
                if (name.empty() || kSkipKeywords.contains(name)) {
                    continue;
                }
                std::size_t indent = 0;
                while (indent < line.size() && (line[indent] == ' ' || line[indent] == '\t')) {
                    ++indent;
                }
                out.push_back(Symbol{name, i, std::min<std::size_t>(indent / 4, 6)});
                break;
            }
        }
    }
    return out;
}

std::vector<DiffRow> diff_lines(std::string_view left_text, std::string_view right_text) {
    const auto a = split_lines(left_text);
    const auto b = split_lines(right_text);
    const std::size_t n = a.size();
    const std::size_t m = b.size();

    // Standard DP LCS table (bounded for interactive file comparison).
    std::vector<std::vector<std::size_t>> dp(n + 1, std::vector<std::size_t>(m + 1, 0));
    for (std::size_t i = n; i > 0; --i) {
        for (std::size_t j = m; j > 0; --j) {
            if (a[i - 1] == b[j - 1]) {
                dp[i - 1][j - 1] = dp[i][j] + 1;
            } else {
                dp[i - 1][j - 1] = std::max(dp[i][j - 1], dp[i - 1][j]);
            }
        }
    }

    std::vector<DiffRow> raw;
    std::size_t i = 0;
    std::size_t j = 0;
    while (i < n || j < m) {
        if (i < n && j < m && a[i] == b[j]) {
            raw.push_back(
                DiffRow{DiffTag::Equal, i + 1, j + 1, std::string(a[i]), std::string(b[j])});
            ++i;
            ++j;
        } else if (i < n && (j == m || dp[i + 1][j] >= dp[i][j + 1])) {
            raw.push_back(DiffRow{DiffTag::Deleted, i + 1, 0, std::string(a[i]), {}});
            ++i;
        } else {
            raw.push_back(DiffRow{DiffTag::Added, 0, j + 1, {}, std::string(b[j])});
            ++j;
        }
    }

    // Coalesce adjacent Delete + Add pairs into Changed rows for side-by-side readability.
    std::vector<DiffRow> out;
    out.reserve(raw.size());
    for (std::size_t k = 0; k < raw.size(); ++k) {
        if (raw[k].tag == DiffTag::Deleted && k + 1 < raw.size() &&
            raw[k + 1].tag == DiffTag::Added) {
            out.push_back(DiffRow{DiffTag::Changed, raw[k].left_line, raw[k + 1].right_line,
                                  raw[k].left_text, raw[k + 1].right_text});
            ++k;
        } else {
            out.push_back(std::move(raw[k]));
        }
    }
    return out;
}

} // namespace notedit::workspace
