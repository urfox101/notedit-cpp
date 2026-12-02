#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace notedit::preview {

enum class BlockKind {
    Paragraph,
    Heading1,
    Heading2,
    Heading3,
    Heading4,
    Heading5,
    Heading6,
    ListItem,
    CodeBlock,
    HorizontalRule,
    BlockQuote,
};

struct Block {
    BlockKind kind{BlockKind::Paragraph};
    std::string text{};
    int indent{0};
};

/// Parses Markdown into NotEdit's simplified preview block model.
std::vector<Block> parse_markdown(std::string_view src);

/// Renders Markdown into a self-contained HTML snippet for preview or printing.
std::string markdown_to_html(std::string_view src);

} // namespace notedit::preview
