#include "notedit/fmt.hpp"

#include <cctype>
#include <stack>
#include <utility>
#include <vector>

namespace notedit::fmt {

namespace {

std::pair<std::size_t, std::size_t> line_col(std::string_view s, std::size_t byte_pos) {
    const std::size_t limit = std::min(byte_pos, s.size());
    std::size_t line = 1;
    std::size_t col = 1;
    for (std::size_t i = 0; i < limit; ++i) {
        if (s[i] == '\n') {
            ++line;
            col = 1;
        } else {
            ++col;
        }
    }
    return {line, col};
}

class JsonValidator {
  public:
    explicit JsonValidator(std::string_view input) : s_(input) {}

    std::string validate() {
        skip_ws();
        if (!parse_value()) {
            return err_;
        }
        skip_ws();
        if (pos_ < s_.size()) {
            return fail("尾端有多餘字元");
        }
        return {};
    }

  private:
    std::string fail(std::string_view msg) {
        if (err_.empty()) {
            const auto [l, c] = line_col(s_, pos_);
            err_ = "JSON 格式錯誤：第 " + std::to_string(l) + " 行，第 " + std::to_string(c) +
                   " 欄：" + std::string(msg);
        }
        return err_;
    }

    void skip_ws() {
        while (pos_ < s_.size() &&
               (s_[pos_] == ' ' || s_[pos_] == '\t' || s_[pos_] == '\n' || s_[pos_] == '\r')) {
            ++pos_;
        }
    }

    bool parse_value() {
        skip_ws();
        if (pos_ >= s_.size()) {
            fail("預期 JSON 值但到達結尾");
            return false;
        }
        switch (s_[pos_]) {
        case '"':
            return parse_string();
        case '{':
            return parse_object();
        case '[':
            return parse_array();
        case 't':
            return parse_literal("true");
        case 'f':
            return parse_literal("false");
        case 'n':
            return parse_literal("null");
        default:
            if (s_[pos_] == '-' || std::isdigit(static_cast<unsigned char>(s_[pos_])) != 0) {
                return parse_number();
            }
            fail("無效的字元");
            return false;
        }
    }

    bool parse_literal(std::string_view lit) {
        if (s_.substr(pos_, lit.size()) == lit) {
            pos_ += lit.size();
            return true;
        }
        fail("無效的關鍵字");
        return false;
    }

    bool parse_string() {
        ++pos_; // opening '"'
        while (pos_ < s_.size()) {
            const auto ch = static_cast<unsigned char>(s_[pos_]);
            if (ch < 0x20U) {
                fail("字串中不可包含未跳脫的控制字元");
                return false;
            }
            if (ch == '"') {
                ++pos_;
                return true;
            }
            if (ch == '\\') {
                ++pos_;
                if (pos_ >= s_.size()) {
                    fail("字串跳脫未完成");
                    return false;
                }
                const char esc = s_[pos_];
                if (esc == '"' || esc == '\\' || esc == '/' || esc == 'b' || esc == 'f' ||
                    esc == 'n' || esc == 'r' || esc == 't') {
                    ++pos_;
                } else if (esc == 'u') {
                    ++pos_;
                    for (int k = 0; k < 4; ++k) {
                        if (pos_ >= s_.size() ||
                            std::isxdigit(static_cast<unsigned char>(s_[pos_])) == 0) {
                            fail("無效的 \\uXXXX 跳脫");
                            return false;
                        }
                        ++pos_;
                    }
                } else {
                    fail("無效的跳脫字元");
                    return false;
                }
            } else {
                ++pos_;
            }
        }
        fail("字串缺少結尾引號");
        return false;
    }

    bool parse_number() {
        if (s_[pos_] == '-') {
            ++pos_;
        }
        if (pos_ >= s_.size() || std::isdigit(static_cast<unsigned char>(s_[pos_])) == 0) {
            fail("無效的數字");
            return false;
        }
        if (s_[pos_] == '0') {
            ++pos_;
        } else {
            while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_])) != 0) {
                ++pos_;
            }
        }
        if (pos_ < s_.size() && s_[pos_] == '.') {
            ++pos_;
            if (pos_ >= s_.size() || std::isdigit(static_cast<unsigned char>(s_[pos_])) == 0) {
                fail("小數點後缺少數字");
                return false;
            }
            while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_])) != 0) {
                ++pos_;
            }
        }
        if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) {
                ++pos_;
            }
            if (pos_ >= s_.size() || std::isdigit(static_cast<unsigned char>(s_[pos_])) == 0) {
                fail("指數缺少數字");
                return false;
            }
            while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_])) != 0) {
                ++pos_;
            }
        }
        return true;
    }

    bool parse_object() {
        ++pos_; // '{'
        skip_ws();
        if (pos_ < s_.size() && s_[pos_] == '}') {
            ++pos_;
            return true;
        }
        while (true) {
            skip_ws();
            if (pos_ >= s_.size() || s_[pos_] != '"') {
                fail("物件鍵名必須為字串");
                return false;
            }
            if (!parse_string()) {
                return false;
            }
            skip_ws();
            if (pos_ >= s_.size() || s_[pos_] != ':') {
                fail("預期 ':'");
                return false;
            }
            ++pos_;
            if (!parse_value()) {
                return false;
            }
            skip_ws();
            if (pos_ < s_.size() && s_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (pos_ < s_.size() && s_[pos_] == '}') {
                ++pos_;
                return true;
            }
            fail("預期 ',' 或 '}'");
            return false;
        }
    }

    bool parse_array() {
        ++pos_; // '['
        skip_ws();
        if (pos_ < s_.size() && s_[pos_] == ']') {
            ++pos_;
            return true;
        }
        while (true) {
            if (!parse_value()) {
                return false;
            }
            skip_ws();
            if (pos_ < s_.size() && s_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (pos_ < s_.size() && s_[pos_] == ']') {
                ++pos_;
                return true;
            }
            fail("預期 ',' 或 ']'");
            return false;
        }
    }

    std::string_view s_;
    std::size_t pos_{0};
    std::string err_{};
};

} // namespace

FormatResult format_json(std::string_view input, std::optional<std::size_t> indent_spaces) {
    JsonValidator validator(input);
    const std::string err = validator.validate();
    if (!err.empty()) {
        return FormatResult{false, {}, err};
    }

    std::string out;
    out.reserve(input.size() + 64);
    std::size_t depth = 0;
    const auto emit_nl = [&](std::size_t d) {
        if (indent_spaces.has_value()) {
            out.push_back('\n');
            out.append(d * (*indent_spaces), ' ');
        }
    };

    for (std::size_t i = 0; i < input.size(); ++i) {
        const char ch = input[i];
        if (ch == '"') {
            out.push_back('"');
            ++i;
            while (i < input.size()) {
                out.push_back(input[i]);
                if (input[i] == '\\' && i + 1 < input.size()) {
                    ++i;
                    out.push_back(input[i]);
                } else if (input[i] == '"') {
                    break;
                }
                ++i;
            }
        } else if (ch == '{' || ch == '[') {
            const char close_ch = (ch == '{') ? '}' : ']';
            std::size_t peek = i + 1;
            while (peek < input.size() &&
                   std::isspace(static_cast<unsigned char>(input[peek])) != 0) {
                ++peek;
            }
            if (peek < input.size() && input[peek] == close_ch) {
                out.push_back(ch);
                out.push_back(close_ch);
                i = peek;
                continue;
            }
            ++depth;
            out.push_back(ch);
            emit_nl(depth);
        } else if (ch == '}' || ch == ']') {
            if (depth > 0) {
                --depth;
            }
            emit_nl(depth);
            out.push_back(ch);
        } else if (ch == ',') {
            out.push_back(',');
            emit_nl(depth);
        } else if (ch == ':') {
            out.push_back(':');
            if (indent_spaces.has_value()) {
                out.push_back(' ');
            }
        } else if (std::isspace(static_cast<unsigned char>(ch)) == 0) {
            out.push_back(ch);
        }
    }
    if (indent_spaces.has_value() && !input.empty() && input.back() == '\n') {
        out.push_back('\n');
    }
    return FormatResult{true, std::move(out), {}};
}

FormatResult format_xml(std::string_view input, std::optional<std::size_t> indent_spaces) {
    enum class XmlTokKind { Open, Close, Empty, Other, Text };
    struct XmlTok {
        XmlTokKind kind;
        std::string_view raw;
    };

    const auto make_err = [&](std::size_t at, const std::string& msg) -> FormatResult {
        const auto [l, c] = line_col(input, at);
        return FormatResult{false,
                            {},
                            "XML 格式錯誤：第 " + std::to_string(l) + " 行，第 " +
                                std::to_string(c) + " 欄：" + msg};
    };

    std::vector<XmlTok> toks;
    std::vector<std::pair<std::string_view, std::size_t>> stack;
    std::size_t i = 0;
    while (i < input.size()) {
        const std::string_view rest = input.substr(i);
        if (rest.front() != '<') {
            const std::size_t next_lt = rest.find('<');
            const std::size_t end =
                (next_lt == std::string_view::npos) ? input.size() : (i + next_lt);
            toks.push_back(XmlTok{XmlTokKind::Text, input.substr(i, end - i)});
            i = end;
            continue;
        }

        std::string_view term = ">";
        bool is_other = false;
        if (rest.starts_with("<!--")) {
            term = "-->";
            is_other = true;
        } else if (rest.starts_with("<![CDATA[")) {
            term = "]]>";
            is_other = true;
        } else if (rest.starts_with("<?")) {
            term = "?>";
            is_other = true;
        } else if (rest.starts_with("<!")) {
            term = ">";
            is_other = true;
        }

        const std::size_t found = rest.find(term);
        if (found == std::string_view::npos) {
            return make_err(i, "標籤未結束");
        }
        const std::size_t end = i + found + term.size();
        const std::string_view raw = input.substr(i, end - i);
        if (is_other) {
            toks.push_back(XmlTok{XmlTokKind::Other, raw});
            i = end;
            continue;
        }

        const std::string_view inner = raw.substr(1, raw.size() - 2);
        if (inner.starts_with('/')) {
            std::string_view name = inner.substr(1);
            while (!name.empty() && std::isspace(static_cast<unsigned char>(name.front())) != 0) {
                name.remove_prefix(1);
            }
            while (!name.empty() && std::isspace(static_cast<unsigned char>(name.back())) != 0) {
                name.remove_suffix(1);
            }
            if (stack.empty()) {
                return make_err(i, "多餘的結束標籤 </" + std::string(name) + ">");
            }
            const auto [open_name, open_at] = stack.back();
            stack.pop_back();
            if (open_name != name) {
                const auto [open_line, _] = line_col(input, open_at);
                return make_err(i, "</" + std::string(name) + "> 與第 " +
                                       std::to_string(open_line) + " 行的 <" +
                                       std::string(open_name) + "> 不對應");
            }
            toks.push_back(XmlTok{XmlTokKind::Close, raw});
        } else {
            std::size_t name_end = 0;
            while (name_end < inner.size() &&
                   std::isspace(static_cast<unsigned char>(inner[name_end])) == 0 &&
                   inner[name_end] != '/') {
                ++name_end;
            }
            const std::string_view name = inner.substr(0, name_end);
            if (name.empty()) {
                return make_err(i, "缺少標籤名稱");
            }
            if (!inner.empty() && inner.back() == '/') {
                toks.push_back(XmlTok{XmlTokKind::Empty, raw});
            } else {
                stack.emplace_back(name, i);
                toks.push_back(XmlTok{XmlTokKind::Open, raw});
            }
        }
        i = end;
    }

    if (!stack.empty()) {
        const auto [open_name, open_at] = stack.back();
        return make_err(open_at, "未關閉的標籤 <" + std::string(open_name) + ">");
    }

    std::string out;
    std::size_t depth = 0;
    const auto emit_line = [&](std::size_t d, std::string_view content) {
        if (indent_spaces.has_value()) {
            if (!out.empty()) {
                out.push_back('\n');
            }
            out.append(d * (*indent_spaces), ' ');
        }
        out.append(content);
    };

    for (std::size_t idx = 0; idx < toks.size(); ++idx) {
        const auto& t = toks[idx];
        if (t.kind == XmlTokKind::Text) {
            std::string_view trimmed = t.raw;
            while (!trimmed.empty() &&
                   std::isspace(static_cast<unsigned char>(trimmed.front())) != 0) {
                trimmed.remove_prefix(1);
            }
            while (!trimmed.empty() &&
                   std::isspace(static_cast<unsigned char>(trimmed.back())) != 0) {
                trimmed.remove_suffix(1);
            }
            if (!trimmed.empty()) {
                emit_line(depth, trimmed);
            }
        } else if (t.kind == XmlTokKind::Open) {
            // Keep <tag>text</tag> inline when immediately followed by Text + Close.
            if (idx + 2 < toks.size() && toks[idx + 1].kind == XmlTokKind::Text &&
                toks[idx + 2].kind == XmlTokKind::Close) {
                std::string_view txt = toks[idx + 1].raw;
                while (!txt.empty() && std::isspace(static_cast<unsigned char>(txt.front())) != 0) {
                    txt.remove_prefix(1);
                }
                while (!txt.empty() && std::isspace(static_cast<unsigned char>(txt.back())) != 0) {
                    txt.remove_suffix(1);
                }
                std::string combined;
                combined.append(t.raw);
                combined.append(txt);
                combined.append(toks[idx + 2].raw);
                emit_line(depth, combined);
                idx += 2;
                continue;
            }
            emit_line(depth, t.raw);
            ++depth;
        } else if (t.kind == XmlTokKind::Close) {
            if (depth > 0) {
                --depth;
            }
            emit_line(depth, t.raw);
        } else {
            emit_line(depth, t.raw);
        }
    }
    if (indent_spaces.has_value() && !input.empty() && input.back() == '\n') {
        out.push_back('\n');
    }
    return FormatResult{true, std::move(out), {}};
}

} // namespace notedit::fmt
