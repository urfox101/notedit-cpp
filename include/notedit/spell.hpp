#pragma once

#include <cstddef>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace notedit::spell {

struct Misspelling {
    std::size_t byte_start{0};
    std::size_t byte_end{0};
    std::string word{};
};

/// Cross-platform English spell checker:
/// Uses Windows native ISpellChecker COM API on Windows, with built-in fallback dictionary.
class SpellChecker {
  public:
    SpellChecker();
    ~SpellChecker() noexcept;

    SpellChecker(const SpellChecker&) = delete;
    SpellChecker& operator=(const SpellChecker&) = delete;

    bool is_correct(std::string_view word) const;
    std::vector<std::string> suggest(std::string_view word, std::size_t max_count = 5) const;
    void ignore_word(std::string_view word);

    /// Scans an ASCII/UTF-8 line for misspelled English words (length >= 2).
    std::vector<Misspelling> check_line(std::string_view line) const;

  private:
    std::set<std::string> ignored_{};
#ifdef _WIN32
    void* com_checker_{nullptr};
    bool com_initialized_{false};
#endif
};

} // namespace notedit::spell
