#include "notedit/search.hpp"
#include "notedit/file_io.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <set>
#include <stdexcept>

namespace notedit::search {

namespace {

std::string escape_regex(std::string_view input) {
    static constexpr std::string_view kSpecial = R"(\.^$|()[]{}*+?)";
    std::string out;
    out.reserve(input.size() * 2);
    for (const char ch : input) {
        if (kSpecial.find(ch) != std::string_view::npos) {
            out.push_back('\\');
        }
        out.push_back(ch);
    }
    return out;
}

bool wildcard_match(std::string_view text, std::string_view pattern) {
    std::size_t ti = 0;
    std::size_t pi = 0;
    std::size_t star = std::string_view::npos;
    std::size_t match = 0;
    while (ti < text.size()) {
        if (pi < pattern.size() &&
            (pattern[pi] == '?' || std::tolower(static_cast<unsigned char>(pattern[pi])) ==
                                       std::tolower(static_cast<unsigned char>(text[ti])))) {
            ++ti;
            ++pi;
        } else if (pi < pattern.size() && pattern[pi] == '*') {
            star = pi++;
            match = ti;
        } else if (star != std::string_view::npos) {
            pi = star + 1;
            ti = ++match;
        } else {
            return false;
        }
    }
    while (pi < pattern.size() && pattern[pi] == '*') {
        ++pi;
    }
    return pi == pattern.size();
}

const std::set<std::string_view>& skipped_dirs() {
    static const std::set<std::string_view> kDirs = {
        ".git", "target", "node_modules", ".hg", ".svn", "__pycache__", ".idea", ".vs", "build",
    };
    return kDirs;
}

std::string expand_replacement(const std::cmatch& m, std::string_view rep, bool expand_groups) {
    if (!expand_groups) {
        return std::string(rep);
    }
    std::string out;
    out.reserve(rep.size());
    for (std::size_t i = 0; i < rep.size(); ++i) {
        if (rep[i] == '$' && i + 1 < rep.size()) {
            const char next = rep[i + 1];
            if (next == '$') {
                out.push_back('$');
                ++i;
                continue;
            }
            if (std::isdigit(static_cast<unsigned char>(next)) != 0) {
                const auto idx = static_cast<std::size_t>(next - '0');
                if (idx < m.size() && m[idx].matched) {
                    out.append(m[idx].first, static_cast<std::size_t>(m[idx].length()));
                }
                ++i;
                continue;
            }
        }
        out.push_back(rep[i]);
    }
    return out;
}

} // namespace

CompiledQuery compile(std::string_view needle, const SearchOptions& options) {
    if (needle.empty()) {
        throw std::runtime_error("請輸入搜尋字串");
    }
    std::string pat = options.use_regex ? std::string(needle) : escape_regex(needle);
    if (options.whole_word) {
        pat = "\\b(?:" + pat + ")\\b";
    }
    auto flags = std::regex_constants::ECMAScript;
    if (!options.match_case) {
        flags |= std::regex_constants::icase;
    }
    try {
        return CompiledQuery{std::regex(pat, flags), pat};
    } catch (const std::regex_error& e) {
        throw std::runtime_error(std::string("規則運算式錯誤：") + e.what());
    }
}

std::optional<MatchSpan> find_next(const CompiledQuery& query, std::string_view text,
                                   std::size_t from_start, std::size_t from_end, bool forward) {
    std::vector<MatchSpan> matches;
    const char* begin = text.data();
    const char* end = text.data() + text.size();
    for (std::cregex_iterator it(begin, end, query.regex), stop; it != stop; ++it) {
        const auto pos = static_cast<std::size_t>(it->position());
        const auto len = static_cast<std::size_t>(it->length());
        matches.push_back(MatchSpan{pos, pos + len});
    }
    if (matches.empty()) {
        return std::nullopt;
    }
    if (forward) {
        for (const auto& m : matches) {
            if (m.start >= from_end && !(m.start == m.end && m.start == from_end)) {
                return m;
            }
        }
        return matches.front();
    }
    for (auto it = matches.rbegin(); it != matches.rend(); ++it) {
        if (it->start < from_start) {
            return *it;
        }
    }
    return matches.back();
}

std::size_t count_matches(const CompiledQuery& query, std::string_view text) {
    const char* begin = text.data();
    const char* end = text.data() + text.size();
    return static_cast<std::size_t>(
        std::distance(std::cregex_iterator(begin, end, query.regex), std::cregex_iterator()));
}

std::string replace_all(const CompiledQuery& query, std::string_view text,
                        std::string_view replacement, bool expand_groups) {
    std::string out;
    out.reserve(text.size());
    const char* begin = text.data();
    const char* end = text.data() + text.size();
    const char* last = begin;

    for (std::cregex_iterator it(begin, end, query.regex), stop; it != stop; ++it) {
        const auto& m = *it;
        out.append(last, static_cast<std::size_t>(m[0].first - last));
        out.append(expand_replacement(m, replacement, expand_groups));
        last = m[0].second;
    }
    out.append(last, static_cast<std::size_t>(end - last));
    return out;
}

bool matches_glob_filter(std::string_view filename, std::string_view filter) {
    if (filter.empty()) {
        return true;
    }
    std::size_t start = 0;
    while (start <= filter.size()) {
        const std::size_t sep = filter.find(';', start);
        std::string_view pat = (sep == std::string_view::npos) ? filter.substr(start)
                                                               : filter.substr(start, sep - start);
        while (!pat.empty() && std::isspace(static_cast<unsigned char>(pat.front())) != 0) {
            pat.remove_prefix(1);
        }
        while (!pat.empty() && std::isspace(static_cast<unsigned char>(pat.back())) != 0) {
            pat.remove_suffix(1);
        }
        if (!pat.empty() && wildcard_match(filename, pat)) {
            return true;
        }
        if (sep == std::string_view::npos) {
            break;
        }
        start = sep + 1;
    }
    return false;
}

std::vector<FileHit> find_in_files(const std::filesystem::path& root, const CompiledQuery& query,
                                   std::string_view glob_filter, bool recursive,
                                   std::size_t max_file_bytes) {
    std::vector<FileHit> hits;
    if (!std::filesystem::exists(root)) {
        return hits;
    }

    auto process_file = [&](const std::filesystem::path& path) {
        std::error_code ec;
        const auto fsize = std::filesystem::file_size(path, ec);
        if (ec || fsize > max_file_bytes) {
            return;
        }
        if (!matches_glob_filter(path.filename().string(), glob_filter)) {
            return;
        }
        const auto doc = file_io::load_document(path);
        if (doc.is_binary) {
            return;
        }
        std::size_t line_no = 1;
        std::size_t pos = 0;
        while (pos <= doc.text.size()) {
            const std::size_t nl = doc.text.find('\n', pos);
            const std::string_view line = (nl == std::string::npos)
                                              ? std::string_view{doc.text}.substr(pos)
                                              : std::string_view{doc.text}.substr(pos, nl - pos);
            const auto found = find_next(query, line, 0, 0, true);
            if (found.has_value()) {
                hits.push_back(FileHit{path, line_no, found->start + 1, std::string(line)});
            }
            if (nl == std::string::npos) {
                break;
            }
            pos = nl + 1;
            ++line_no;
        }
    };

    if (recursive) {
        std::error_code ec;
        for (auto it = std::filesystem::recursive_directory_iterator(root, ec);
             !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
            if (it->is_directory(ec)) {
                if (skipped_dirs().contains(it->path().filename().string())) {
                    it.disable_recursion_pending();
                }
                continue;
            }
            if (it->is_regular_file(ec)) {
                process_file(it->path());
            }
        }
    } else {
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(root, ec)) {
            if (entry.is_regular_file(ec)) {
                process_file(entry.path());
            }
        }
    }
    return hits;
}

ReplaceInFilesReport replace_in_files(const std::filesystem::path& root, const CompiledQuery& query,
                                      std::string_view replacement, bool expand_groups,
                                      std::string_view glob_filter, bool recursive,
                                      std::size_t max_file_bytes) {
    ReplaceInFilesReport report;
    if (!std::filesystem::exists(root)) {
        return report;
    }

    auto process_file = [&](const std::filesystem::path& path) {
        std::error_code ec;
        const auto fsize = std::filesystem::file_size(path, ec);
        if (ec || fsize > max_file_bytes) {
            return;
        }
        if (!matches_glob_filter(path.filename().string(), glob_filter)) {
            return;
        }
        ++report.files_scanned;
        try {
            const auto doc = file_io::load_document(path);
            if (doc.is_binary) {
                return;
            }
            const std::size_t hits = count_matches(query, doc.text);
            if (hits == 0) {
                return;
            }
            const std::string updated = replace_all(query, doc.text, replacement, expand_groups);
            if (updated == doc.text) {
                return;
            }
            std::filesystem::path bak_path = path;
            bak_path += ".bak";
            std::filesystem::copy_file(path, bak_path,
                                       std::filesystem::copy_options::overwrite_existing);
            const auto encoded = file_io::encode_document(updated, doc.encoding, doc.eol);
            file_io::durable_write(path, encoded);
            ++report.files_modified;
            report.total_replacements += hits;
            report.backups.emplace_back(path, bak_path);
        } catch (const std::exception& e) {
            report.errors.push_back(path.string() + ": " + e.what());
        }
    };

    if (recursive) {
        std::error_code ec;
        for (auto it = std::filesystem::recursive_directory_iterator(root, ec);
             !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
            if (it->is_directory(ec)) {
                if (skipped_dirs().contains(it->path().filename().string())) {
                    it.disable_recursion_pending();
                }
                continue;
            }
            if (it->is_regular_file(ec)) {
                process_file(it->path());
            }
        }
    } else {
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(root, ec)) {
            if (entry.is_regular_file(ec)) {
                process_file(entry.path());
            }
        }
    }
    return report;
}

} // namespace notedit::search
