#include "notedit/settings.hpp"
#include "notedit/file_io.hpp"

#include <algorithm>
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
        if (ch == '"' || ch == '\\') {
            out.push_back('\\');
        }
        out.push_back(ch);
    }
    out.push_back('"');
    return out;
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
        << "  \"recent_files\": [";
    for (std::size_t i = 0; i < recent_files.size(); ++i) {
        if (i > 0) {
            oss << ", ";
        }
        oss << json_escape(recent_files[i]);
    }
    oss << "]\n}\n";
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
    return s;
}

Settings Settings::load(const std::filesystem::path& path) {
    if (!std::filesystem::exists(path)) {
        return Settings{};
    }
    std::ifstream ifs(path);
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
