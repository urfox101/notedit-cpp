#include "notedit/preview.hpp"

#include <sstream>

namespace notedit::preview {

namespace {

std::string escape_html(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (const char ch : s) {
        switch (ch) {
        case '&':
            out.append("&amp;");
            break;
        case '<':
            out.append("&lt;");
            break;
        case '>':
            out.append("&gt;");
            break;
        case '"':
            out.append("&quot;");
            break;
        default:
            out.push_back(ch);
            break;
        }
    }
    return out;
}

} // namespace

std::vector<Block> parse_markdown(std::string_view src) {
    std::vector<Block> blocks;
    bool in_code = false;
    std::string code_accum;
    std::size_t pos = 0;

    while (pos <= src.size()) {
        const std::size_t nl = src.find('\n', pos);
        const std::string_view line =
            (nl == std::string_view::npos) ? src.substr(pos) : src.substr(pos, nl - pos);

        if (line.starts_with("```")) {
            if (in_code) {
                blocks.push_back(Block{BlockKind::CodeBlock, code_accum, 0});
                code_accum.clear();
                in_code = false;
            } else {
                in_code = true;
            }
        } else if (in_code) {
            if (!code_accum.empty()) {
                code_accum.push_back('\n');
            }
            code_accum.append(line);
        } else if (line == "---" || line == "***") {
            blocks.push_back(Block{BlockKind::HorizontalRule, {}, 0});
        } else if (line.starts_with("#")) {
            std::size_t level = 0;
            while (level < line.size() && level < 6 && line[level] == '#') {
                ++level;
            }
            if (level < line.size() && line[level] == ' ') {
                const auto kind = static_cast<BlockKind>(static_cast<int>(BlockKind::Heading1) +
                                                         static_cast<int>(level) - 1);
                blocks.push_back(Block{kind, std::string(line.substr(level + 1)), 0});
            } else {
                blocks.push_back(Block{BlockKind::Paragraph, std::string(line), 0});
            }
        } else if (line.starts_with("> ")) {
            blocks.push_back(Block{BlockKind::BlockQuote, std::string(line.substr(2)), 0});
        } else if (line.starts_with("- ") || line.starts_with("* ")) {
            blocks.push_back(Block{BlockKind::ListItem, "• " + std::string(line.substr(2)), 0});
        } else if (!line.empty()) {
            blocks.push_back(Block{BlockKind::Paragraph, std::string(line), 0});
        }

        if (nl == std::string_view::npos) {
            break;
        }
        pos = nl + 1;
    }

    if (in_code && !code_accum.empty()) {
        blocks.push_back(Block{BlockKind::CodeBlock, code_accum, 0});
    }
    return blocks;
}

std::string markdown_to_html(std::string_view src) {
    const auto blocks = parse_markdown(src);
    std::ostringstream oss;
    oss << "<!DOCTYPE html>\n<html lang=\"zh-Hant\">\n<head><meta charset=\"utf-8\">"
        << "<style>body{font-family:sans-serif;max-width:780px;margin:2rem auto;line-height:1.6;}"
        << "pre{background:#f6f8fa;padding:1rem;border-radius:6px;overflow:auto;}"
        << "blockquote{border-left:4px solid #d0d7de;padding-left:1rem;color:#57606a;}</style>"
        << "</head>\n<body>\n";

    for (const auto& b : blocks) {
        switch (b.kind) {
        case BlockKind::Heading1:
            oss << "<h1>" << escape_html(b.text) << "</h1>\n";
            break;
        case BlockKind::Heading2:
            oss << "<h2>" << escape_html(b.text) << "</h2>\n";
            break;
        case BlockKind::Heading3:
            oss << "<h3>" << escape_html(b.text) << "</h3>\n";
            break;
        case BlockKind::Heading4:
            oss << "<h4>" << escape_html(b.text) << "</h4>\n";
            break;
        case BlockKind::Heading5:
            oss << "<h5>" << escape_html(b.text) << "</h5>\n";
            break;
        case BlockKind::Heading6:
            oss << "<h6>" << escape_html(b.text) << "</h6>\n";
            break;
        case BlockKind::ListItem:
            oss << "<p>" << escape_html(b.text) << "</p>\n";
            break;
        case BlockKind::CodeBlock:
            oss << "<pre><code>" << escape_html(b.text) << "</code></pre>\n";
            break;
        case BlockKind::HorizontalRule:
            oss << "<hr>\n";
            break;
        case BlockKind::BlockQuote:
            oss << "<blockquote>" << escape_html(b.text) << "</blockquote>\n";
            break;
        case BlockKind::Paragraph:
            oss << "<p>" << escape_html(b.text) << "</p>\n";
            break;
        }
    }
    oss << "</body>\n</html>\n";
    return oss.str();
}

} // namespace notedit::preview
