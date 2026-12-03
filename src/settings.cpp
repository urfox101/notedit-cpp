#include "notedit/settings.hpp"
#include "notedit/file_io.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <regex>
#include <sstream>

namespace notedit {

namespace {

std::string json_escape(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 2);
    out.push_back('"');
    for (const char ch : s) {
        const auto uch = static_cast<unsigned char>(ch);
        if (ch == '"' || ch == '\\') {
            out.push_back('\\');
            out.push_back(ch);
        } else if (ch == '\n') {
            out += "\\n";
        } else if (ch == '\r') {
            out += "\\r";
        } else if (ch == '\t') {
            out += "\\t";
        } else if (uch < 0x20U) {
            char buf[8]{};
            std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(uch));
            out += buf;
        } else {
            out.push_back(ch);
        }
    }
    out.push_back('"');
    return out;
}

void write_string_array(std::ostringstream& oss, const std::vector<std::string>& items) {
    oss << "[";
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (i > 0) {
            oss << ", ";
        }
        oss << json_escape(items[i]);
    }
    oss << "]";
}

/// Extracts `"key": [ "a", "b" ]` from loosely structured JSON. Missing key leaves target.
void extract_string_array(const std::string& text, const char* key,
                          std::vector<std::string>& target) {
    const std::string needle = std::string("\"") + key + "\"";
    std::size_t pos = text.find(needle);
    if (pos == std::string::npos) {
        return;
    }
    pos = text.find(':', pos + needle.size());
    if (pos == std::string::npos) {
        return;
    }
    pos = text.find_first_not_of(" \t\r\n", pos + 1);
    if (pos == std::string::npos || text[pos] != '[') {
        return;
    }
    ++pos;
    std::vector<std::string> out;
    while (pos < text.size()) {
        pos = text.find_first_not_of(" \t\r\n,", pos);
        if (pos == std::string::npos || text[pos] == ']') {
            break;
        }
        if (text[pos] != '"') {
            return; // malformed: keep defaults
        }
        ++pos;
        std::string item;
        bool closed = false;
        while (pos < text.size()) {
            const char ch = text[pos++];
            if (ch == '"') {
                closed = true;
                break;
            }
            if (ch == '\\' && pos < text.size()) {
                const char esc = text[pos++];
                switch (esc) {
                case 'n':
                    item.push_back('\n');
                    break;
                case 'r':
                    item.push_back('\r');
                    break;
                case 't':
                    item.push_back('\t');
                    break;
                case 'u':
                    if (pos + 4 <= text.size()) {
                        const unsigned long cp =
                            std::strtoul(text.substr(pos, 4).c_str(), nullptr, 16);
                        pos += 4;
                        if (cp < 0x80UL) {
                            item.push_back(static_cast<char>(cp));
                        }
                    }
                    break;
                default:
                    item.push_back(esc);
                    break;
                }
            } else {
                item.push_back(ch);
            }
        }
        if (!closed) {
            return;
        }
        out.push_back(std::move(item));
    }
    target = std::move(out);
}

} // namespace

std::string Settings::to_json() const {
    std::ostringstream oss;
    oss << "{\n"
        << "  \"font\": " << font_size << ",\n"
        << "  \"line_spacing\": " << line_spacing << ",\n"
        << "  \"tab_width\": " << tab_width << ",\n"
        << "  \"ligatures\": " << (ligatures ? "true" : "false") << ",\n"
        << "  \"dark_mode\": " << (dark_mode ? "true" : "false") << ",\n"
        << "  \"word_wrap\": " << (word_wrap ? "true" : "false") << ",\n"
        << "  \"show_line_numbers\": " << (show_line_numbers ? "true" : "false") << ",\n"
        << "  \"typewriter_mode\": " << (typewriter_mode ? "true" : "false") << ",\n"
        << "  \"toolbar_visible\": " << (toolbar_visible ? "true" : "false") << ",\n"
        << "  \"toolbar_large\": " << (toolbar_large ? "true" : "false") << ",\n"
        << "  \"always_on_top\": " << (always_on_top ? "true" : "false") << ",\n"
        << "  \"editor_theme\": " << editor_theme << ",\n"
        << "  \"show_doc_map\": " << (show_doc_map ? "true" : "false") << ",\n";
    const auto b = [&](const char* key, bool v) {
        oss << "  \"" << key << "\": " << (v ? "true" : "false") << ",\n";
    };
    const auto n = [&](const char* key, int v) { oss << "  \"" << key << "\": " << v << ",\n"; };
    b("view_show_whitespace", view_show_whitespace);
    b("view_show_eol", view_show_eol);
    b("view_show_indent_guides", view_show_indent_guides);
    b("view_show_wrap_symbol", view_show_wrap_symbol);
    b("view_show_bookmark_margin", view_show_bookmark_margin);
    b("view_show_fold_margin", view_show_fold_margin);
    b("view_highlight_current_line", view_highlight_current_line);
    b("view_smart_highlight", view_smart_highlight);
    b("view_brace_highlight", view_brace_highlight);
    n("view_edge_column", view_edge_column);
    n("view_caret_width", view_caret_width);
    b("view_overwrite_caret_underline", view_overwrite_caret_underline);
    n("view_auto_indent", view_auto_indent);
    b("view_auto_close_brackets", view_auto_close_brackets);
    b("view_auto_close_quotes", view_auto_close_quotes);
    b("view_smart_home", view_smart_home);
    b("view_scroll_beyond_last_line", view_scroll_beyond_last_line);
    b("view_tab_inserts_spaces", view_tab_inserts_spaces);
    b("view_multi_edit", view_multi_edit);
    n("caret_blink_ms", caret_blink_ms);
    n("new_doc_eol", new_doc_eol);
    n("new_doc_encoding", new_doc_encoding);
    oss << "  \"new_doc_language\": " << json_escape(new_doc_language) << ",\n";
    b("show_statusbar", show_statusbar);
    b("tab_close_button", tab_close_button);
    b("tab_double_click_close", tab_double_click_close);
    b("remember_session", remember_session);
    n("backup_interval_seconds", backup_interval_seconds);
    b("auto_detect_file_status", auto_detect_file_status);
    b("single_instance", single_instance);
    oss << "  \"font_name\": " << json_escape(font_name) << ",\n";
    n("recent_files_max", recent_files_max);
    b("auto_close_paren", auto_close_paren);
    b("auto_close_bracket", auto_close_bracket);
    b("auto_close_brace", auto_close_brace);
    b("auto_close_dquote", auto_close_dquote);
    b("auto_close_squote", auto_close_squote);
    n("line_spacing_px", line_spacing_px);
    oss << "  \"view_line_spacing\": " << view_line_spacing << ",\n";
    oss << "  \"run_history\": ";
    write_string_array(oss, run_history);
    oss << ",\n  \"macros\": ";
    write_string_array(oss, macros);
    oss << ",\n  \"find_history\": ";
    write_string_array(oss, find_history);
    oss << ",\n  \"replace_history\": ";
    write_string_array(oss, replace_history);
    oss << ",\n  \"filter_history\": ";
    write_string_array(oss, filter_history);
    oss << ",\n  \"directory_history\": ";
    write_string_array(oss, directory_history);
    oss << ",\n  \"find_options\": " << find_options;
    oss << ",\n  \"autocomplete\": " << (autocomplete ? "true" : "false");
    oss << ",\n  \"autocomplete_from_char\": " << autocomplete_from_char;
    oss << ",\n  \"recent_files\": ";
    write_string_array(oss, recent_files);
    oss << "\n}\n";
    return oss.str();
}

Settings Settings::from_json(std::string_view json_text) {
    Settings s;
    const std::string text(json_text);

    auto extract_int = [&](const char* key, int& target, int lo, int hi) {
        const std::regex re(std::string("\"") + key + R"("\s*:\s*(-?\d+))");
        std::smatch m;
        if (std::regex_search(text, m, re)) {
            target = std::clamp(std::stoi(m[1].str()), lo, hi);
        }
    };
    auto extract_double = [&](const char* key, double& target, double lo, double hi) {
        const std::regex re(std::string("\"") + key + R"("\s*:\s*([0-9]+(?:\.[0-9]+)?))");
        std::smatch m;
        if (std::regex_search(text, m, re)) {
            target = std::clamp(std::stod(m[1].str()), lo, hi);
        }
    };
    auto extract_bool = [&](const char* key, bool& target) {
        const std::regex re(std::string("\"") + key + R"("\s*:\s*(true|false))");
        std::smatch m;
        if (std::regex_search(text, m, re)) {
            target = (m[1].str() == "true");
        }
    };

    extract_int("font", s.font_size, 8, 72);
    extract_double("line_spacing", s.line_spacing, 1.0, 2.5);
    int tab_i = static_cast<int>(s.tab_width);
    extract_int("tab_width", tab_i, 1, 16);
    s.tab_width = static_cast<std::size_t>(tab_i);
    extract_bool("ligatures", s.ligatures);
    extract_bool("dark_mode", s.dark_mode);
    extract_bool("word_wrap", s.word_wrap);
    extract_bool("show_line_numbers", s.show_line_numbers);
    extract_bool("typewriter_mode", s.typewriter_mode);
    extract_bool("toolbar_visible", s.toolbar_visible);
    extract_bool("toolbar_large", s.toolbar_large);
    extract_bool("always_on_top", s.always_on_top);
    extract_int("editor_theme", s.editor_theme, 0, 3);
    extract_bool("show_doc_map", s.show_doc_map);
    extract_bool("view_show_whitespace", s.view_show_whitespace);
    extract_bool("view_show_eol", s.view_show_eol);
    extract_bool("view_show_indent_guides", s.view_show_indent_guides);
    extract_bool("view_show_wrap_symbol", s.view_show_wrap_symbol);
    extract_bool("view_show_bookmark_margin", s.view_show_bookmark_margin);
    extract_bool("view_show_fold_margin", s.view_show_fold_margin);
    extract_bool("view_highlight_current_line", s.view_highlight_current_line);
    extract_bool("view_smart_highlight", s.view_smart_highlight);
    extract_bool("view_brace_highlight", s.view_brace_highlight);
    extract_int("view_edge_column", s.view_edge_column, 0, 1000);
    extract_int("view_caret_width", s.view_caret_width, 1, 3);
    extract_bool("view_overwrite_caret_underline", s.view_overwrite_caret_underline);
    extract_int("view_auto_indent", s.view_auto_indent, 0, 2);
    extract_bool("view_auto_close_brackets", s.view_auto_close_brackets);
    extract_bool("view_auto_close_quotes", s.view_auto_close_quotes);
    extract_bool("view_smart_home", s.view_smart_home);
    extract_bool("view_scroll_beyond_last_line", s.view_scroll_beyond_last_line);
    extract_bool("view_tab_inserts_spaces", s.view_tab_inserts_spaces);
    extract_bool("view_multi_edit", s.view_multi_edit);
    extract_double("view_line_spacing", s.view_line_spacing, 1.0, 3.0);
    extract_string_array(text, "recent_files", s.recent_files);
    extract_string_array(text, "run_history", s.run_history);
    extract_string_array(text, "macros", s.macros);
    extract_string_array(text, "find_history", s.find_history);
    extract_string_array(text, "replace_history", s.replace_history);
    extract_string_array(text, "filter_history", s.filter_history);
    extract_string_array(text, "directory_history", s.directory_history);
    extract_int("find_options", s.find_options, -1, 1 << 20);
    extract_bool("autocomplete", s.autocomplete);
    extract_int("autocomplete_from_char", s.autocomplete_from_char, 1, 9);
    extract_int("caret_blink_ms", s.caret_blink_ms, 0, 5000);
    extract_int("new_doc_eol", s.new_doc_eol, 0, 2);
    extract_int("new_doc_encoding", s.new_doc_encoding, 0, 4);
    extract_bool("show_statusbar", s.show_statusbar);
    extract_bool("tab_close_button", s.tab_close_button);
    extract_bool("tab_double_click_close", s.tab_double_click_close);
    extract_bool("remember_session", s.remember_session);
    extract_int("backup_interval_seconds", s.backup_interval_seconds, 0, 3600);
    extract_bool("auto_detect_file_status", s.auto_detect_file_status);
    extract_bool("single_instance", s.single_instance);
    extract_int("recent_files_max", s.recent_files_max, 0, 30);
    extract_bool("auto_close_paren", s.auto_close_paren);
    extract_bool("auto_close_bracket", s.auto_close_bracket);
    extract_bool("auto_close_brace", s.auto_close_brace);
    extract_bool("auto_close_dquote", s.auto_close_dquote);
    extract_bool("auto_close_squote", s.auto_close_squote);
    extract_int("line_spacing_px", s.line_spacing_px, -1, 8);
    const auto extract_plain_string = [&](const char* key, std::string& target) {
        const std::regex re(std::string("\"") + key + R"re("\s*:\s*"([^"\\]*)")re");
        std::smatch m;
        if (std::regex_search(text, m, re)) {
            target = m[1].str();
        }
    };
    extract_plain_string("new_doc_language", s.new_doc_language);
    extract_plain_string("font_name", s.font_name);
    if (s.font_name.empty()) {
        s.font_name = "Consolas";
    }
    return s;
}

Settings Settings::load(const std::filesystem::path& path) {
    if (!std::filesystem::exists(path)) {
        return Settings{};
    }
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) {
        return Settings{};
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return from_json(oss.str());
}

void Settings::save(const std::filesystem::path& path) const {
    const std::string json = to_json();
    const std::vector<std::uint8_t> bytes(json.begin(), json.end());
    file_io::durable_write(path, bytes);
}

} // namespace notedit
