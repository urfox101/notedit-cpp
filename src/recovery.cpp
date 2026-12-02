#include "notedit/recovery.hpp"
#include "notedit/file_io.hpp"

#include <cstdlib>
#include <fstream>
#include <sstream>

namespace notedit::recovery {

namespace {

std::string escape_field(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (const char ch : s) {
        if (ch == '\\') {
            out.append("\\\\");
        } else if (ch == '\t') {
            out.append("\\t");
        } else if (ch == '\n') {
            out.append("\\n");
        } else if (ch == '\r') {
            out.append("\\r");
        } else {
            out.push_back(ch);
        }
    }
    return out;
}

std::string unescape_field(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            ++i;
            if (s[i] == 't') {
                out.push_back('\t');
            } else if (s[i] == 'n') {
                out.push_back('\n');
            } else if (s[i] == 'r') {
                out.push_back('\r');
            } else {
                out.push_back(s[i]);
            }
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

} // namespace

std::filesystem::path default_config_dir() {
#ifdef _WIN32
    if (const char* appdata = std::getenv("APPDATA"); appdata != nullptr && appdata[0] != '\0') {
        return std::filesystem::path(appdata) / "notedit";
    }
    return std::filesystem::temp_directory_path() / "notedit";
#else
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg != nullptr && xdg[0] != '\0') {
        return std::filesystem::path(xdg) / "notedit";
    }
    if (const char* home = std::getenv("HOME"); home != nullptr && home[0] != '\0') {
        return std::filesystem::path(home) / ".config" / "notedit";
    }
    return std::filesystem::temp_directory_path() / "notedit";
#endif
}

void save_session(const std::filesystem::path& session_file, const SessionState& state) {
    if (session_file.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(session_file.parent_path(), ec);
    }
    std::ostringstream oss;
    oss << "active=" << state.active_tab << '\n'
        << "dark=" << (state.dark_mode ? 1 : 0) << '\n'
        << "wrap=" << (state.word_wrap ? 1 : 0) << '\n'
        << "font=" << state.font_size << '\n'
        << "workspace=" << escape_field(state.workspace_root) << '\n';
    for (const auto& t : state.tabs) {
        oss << "tab=" << t.caret_pos << '\t' << t.top_line << '\t' << escape_field(t.path) << '\n';
    }
    const std::string data = oss.str();
    const std::vector<std::uint8_t> bytes(data.begin(), data.end());
    file_io::durable_write(session_file, bytes);
}

SessionState load_session(const std::filesystem::path& session_file) {
    SessionState st;
    std::ifstream ifs(session_file);
    if (!ifs) {
        return st;
    }
    std::string line;
    while (std::getline(ifs, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const std::string_view key = std::string_view{line}.substr(0, eq);
        const std::string_view val = std::string_view{line}.substr(eq + 1);
        try {
            if (key == "active") {
                st.active_tab = std::stoull(std::string(val));
            } else if (key == "dark") {
                st.dark_mode = (val == "1");
            } else if (key == "wrap") {
                st.word_wrap = (val == "1");
            } else if (key == "font") {
                st.font_size = std::stoi(std::string(val));
            } else if (key == "workspace") {
                st.workspace_root = unescape_field(val);
            } else if (key == "tab") {
                const std::size_t t1 = val.find('\t');
                const std::size_t t2 = (t1 == std::string_view::npos) ? std::string_view::npos
                                                                      : val.find('\t', t1 + 1);
                if (t1 != std::string_view::npos && t2 != std::string_view::npos) {
                    SessionTabEntry entry;
                    entry.caret_pos = std::stoull(std::string(val.substr(0, t1)));
                    entry.top_line = std::stoull(std::string(val.substr(t1 + 1, t2 - t1 - 1)));
                    entry.path = unescape_field(val.substr(t2 + 1));
                    st.tabs.push_back(std::move(entry));
                }
            }
        } catch (...) {
        }
    }
    return st;
}

void write_recovery_snapshots(const std::filesystem::path& recovery_dir,
                              const std::vector<RecoveryEntry>& entries) {
    clear_recovery_snapshots(recovery_dir);
    if (entries.empty()) {
        return;
    }
    std::error_code ec;
    std::filesystem::create_directories(recovery_dir, ec);

    std::ostringstream idx;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const std::string fname = "snap_" + std::to_string(i) + ".bak";
        const std::vector<std::uint8_t> bytes(entries[i].content.begin(), entries[i].content.end());
        file_io::durable_write(recovery_dir / fname, bytes);
        idx << fname << '\t' << escape_field(entries[i].original_path) << '\n';
    }
    const std::string idx_str = idx.str();
    const std::vector<std::uint8_t> idx_bytes(idx_str.begin(), idx_str.end());
    file_io::durable_write(recovery_dir / "recovery.index", idx_bytes);
}

std::vector<RecoveryEntry> load_recovery_snapshots(const std::filesystem::path& recovery_dir) {
    std::vector<RecoveryEntry> out;
    const auto idx_path = recovery_dir / "recovery.index";
    std::ifstream ifs(idx_path);
    if (!ifs) {
        return out;
    }
    std::string line;
    while (std::getline(ifs, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        const std::size_t tab = line.find('\t');
        if (tab == std::string::npos) {
            continue;
        }
        const std::filesystem::path snap_path = recovery_dir / line.substr(0, tab);
        if (!std::filesystem::is_regular_file(snap_path)) {
            continue;
        }
        std::ifstream sf(snap_path, std::ios::binary);
        if (!sf) {
            continue;
        }
        std::ostringstream content;
        content << sf.rdbuf();
        out.push_back(
            RecoveryEntry{unescape_field(std::string_view{line}.substr(tab + 1)), content.str()});
    }
    return out;
}

void clear_recovery_snapshots(const std::filesystem::path& recovery_dir) {
    std::error_code ec;
    std::filesystem::remove_all(recovery_dir, ec);
}

} // namespace notedit::recovery
