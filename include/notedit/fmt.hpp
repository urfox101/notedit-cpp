#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace notedit::fmt {

struct FormatResult {
    bool ok{false};
    std::string output{};
    std::string error{};
};

/// Pretty-prints (indent_spaces = Some(n)) or minifies (nullopt) JSON while preserving key order.
FormatResult format_json(std::string_view input, std::optional<std::size_t> indent_spaces = 2);

/// Pretty-prints (indent_spaces = Some(n)) or minifies (nullopt) XML with line/column diagnostics.
FormatResult format_xml(std::string_view input, std::optional<std::size_t> indent_spaces = 2);

} // namespace notedit::fmt
