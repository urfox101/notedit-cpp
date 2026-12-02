#pragma once

#include <string>
#include <string_view>

namespace notedit::zhconv {

/// Converts Simplified Chinese to Traditional Chinese (Taiwan phrases + character conversion).
std::string s2t(std::string_view input);

/// Converts Traditional Chinese (Taiwan) to Simplified Chinese (phrases + character conversion).
std::string t2s(std::string_view input);

} // namespace notedit::zhconv
