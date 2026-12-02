#include "notedit/utf8.hpp"

namespace notedit::utf8 {

char32_t next_codepoint(std::string_view text, std::size_t& byte_pos) noexcept {
    if (byte_pos >= text.size()) {
        return 0;
    }
    const auto b0 = static_cast<unsigned char>(text[byte_pos]);
    if (b0 < 0x80U) {
        ++byte_pos;
        return static_cast<char32_t>(b0);
    }
    if ((b0 & 0xE0U) == 0xC0U && byte_pos + 1 < text.size()) {
        const auto b1 = static_cast<unsigned char>(text[byte_pos + 1]);
        if ((b1 & 0xC0U) == 0x80U) {
            const char32_t cp =
                (static_cast<char32_t>(b0 & 0x1FU) << 6U) | static_cast<char32_t>(b1 & 0x3FU);
            if (cp >= 0x80U) {
                byte_pos += 2;
                return cp;
            }
        }
    } else if ((b0 & 0xF0U) == 0xE0U && byte_pos + 2 < text.size()) {
        const auto b1 = static_cast<unsigned char>(text[byte_pos + 1]);
        const auto b2 = static_cast<unsigned char>(text[byte_pos + 2]);
        if ((b1 & 0xC0U) == 0x80U && (b2 & 0xC0U) == 0x80U) {
            const char32_t cp = (static_cast<char32_t>(b0 & 0x0FU) << 12U) |
                                (static_cast<char32_t>(b1 & 0x3FU) << 6U) |
                                static_cast<char32_t>(b2 & 0x3FU);
            if (cp >= 0x800U && (cp < 0xD800U || cp > 0xDFFFU)) {
                byte_pos += 3;
                return cp;
            }
        }
    } else if ((b0 & 0xF8U) == 0xF0U && byte_pos + 3 < text.size()) {
        const auto b1 = static_cast<unsigned char>(text[byte_pos + 1]);
        const auto b2 = static_cast<unsigned char>(text[byte_pos + 2]);
        const auto b3 = static_cast<unsigned char>(text[byte_pos + 3]);
        if ((b1 & 0xC0U) == 0x80U && (b2 & 0xC0U) == 0x80U && (b3 & 0xC0U) == 0x80U) {
            const char32_t cp = (static_cast<char32_t>(b0 & 0x07U) << 18U) |
                                (static_cast<char32_t>(b1 & 0x3FU) << 12U) |
                                (static_cast<char32_t>(b2 & 0x3FU) << 6U) |
                                static_cast<char32_t>(b3 & 0x3FU);
            if (cp >= 0x10000U && cp <= 0x10FFFFU) {
                byte_pos += 4;
                return cp;
            }
        }
    }
    ++byte_pos;
    return 0xFFFDU;
}

void append_codepoint(std::string& out, char32_t cp) {
    if (cp <= 0x7FU) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFU) {
        out.push_back(static_cast<char>(0xC0U | ((cp >> 6U) & 0x1FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    } else if (cp <= 0xFFFFU) {
        out.push_back(static_cast<char>(0xE0U | ((cp >> 12U) & 0x0FU)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    } else if (cp <= 0x10FFFFU) {
        out.push_back(static_cast<char>(0xF0U | ((cp >> 18U) & 0x07U)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 12U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (cp & 0x3FU)));
    } else {
        append_codepoint(out, 0xFFFDU);
    }
}

std::vector<char32_t> decode(std::string_view text) {
    std::vector<char32_t> out;
    out.reserve(text.size());
    std::size_t pos = 0;
    while (pos < text.size()) {
        out.push_back(next_codepoint(text, pos));
    }
    return out;
}

std::string encode(const std::vector<char32_t>& codepoints) {
    std::string out;
    out.reserve(codepoints.size());
    for (const char32_t cp : codepoints) {
        append_codepoint(out, cp);
    }
    return out;
}

std::size_t char_count(std::string_view text) noexcept {
    std::size_t count = 0;
    std::size_t pos = 0;
    while (pos < text.size()) {
        (void)next_codepoint(text, pos);
        ++count;
    }
    return count;
}

std::size_t char_to_byte(std::string_view text, std::size_t char_index) noexcept {
    std::size_t pos = 0;
    std::size_t count = 0;
    while (pos < text.size() && count < char_index) {
        (void)next_codepoint(text, pos);
        ++count;
    }
    return pos;
}

std::size_t byte_to_char(std::string_view text, std::size_t byte_offset) noexcept {
    const std::size_t limit = std::min(byte_offset, text.size());
    std::size_t pos = 0;
    std::size_t count = 0;
    while (pos < limit) {
        (void)next_codepoint(text, pos);
        ++count;
    }
    return count;
}

bool is_cjk(char32_t cp) noexcept {
    return (cp >= 0x1100U && cp <= 0x115FU) || (cp >= 0x2E80U && cp <= 0x303EU) ||
           (cp >= 0x3040U && cp <= 0xA4CFU) || (cp >= 0xAC00U && cp <= 0xD7A3U) ||
           (cp >= 0xF900U && cp <= 0xFAFFU) || (cp >= 0xFE10U && cp <= 0xFE6FU) ||
           (cp >= 0xFF00U && cp <= 0xFF60U) || (cp >= 0xFFE0U && cp <= 0xFFE6U) ||
           (cp >= 0x20000U && cp <= 0x3FFFFU);
}

std::size_t char_width(char32_t cp) noexcept {
    if (cp == 0 || cp < 0x20U || (cp >= 0x7FU && cp < 0xA0U)) {
        return 0;
    }
    if ((cp >= 0x0300U && cp <= 0x036FU) || (cp >= 0xFE00U && cp <= 0xFE0FU) || cp == 0x200DU) {
        return 0;
    }
    if (is_cjk(cp) || (cp >= 0x1F300U && cp <= 0x1FAFFU)) {
        return 2;
    }
    return 1;
}

bool is_valid_utf8(std::string_view text) noexcept {
    std::size_t pos = 0;
    while (pos < text.size()) {
        const auto b0 = static_cast<unsigned char>(text[pos]);
        const std::size_t before = pos;
        const char32_t cp = next_codepoint(text, pos);
        if (cp == 0xFFFDU && b0 != 0xEFU) {
            return false;
        }
        if (pos == before) {
            return false;
        }
    }
    return true;
}

} // namespace notedit::utf8
