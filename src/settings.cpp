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
        << "  \"run_history\": ";
    write_string_array(oss, run_history);
    oss << ",\n  \"macros\": ";
    write_string_array(oss, macros);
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
    extract_string_array(text, "recent_files", s.recent_files);
    extract_string_array(text, "run_history", s.run_history);
    extract_string_array(text, "macros", s.macros);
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
