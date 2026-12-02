#pragma once

#include "notedit/buffer.hpp"

#include <cstddef>
#include <set>
#include <string>
#include <vector>

namespace notedit::bookmarks {

/// Returns the inverted set of bookmarked line indices across `[0, buffer.line_count())`.
std::set<std::size_t> invert(const TextBuffer& buffer, const std::set<std::size_t>& marks);

/// Collects bookmarked lines in document order, ensuring a trailing newline on the final line.
std::string collect(const TextBuffer& buffer, const std::set<std::size_t>& marks);

/// Computes merged deletion edits for all bookmarked lines, handling unterminated final lines.
std::vector<TextEdit> deletions(const TextBuffer& buffer, const std::set<std::size_t>& marks);

} // namespace notedit::bookmarks
