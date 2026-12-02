#include "notedit/spell.hpp"

#include <algorithm>
#include <cctype>
#include <set>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
// clang-format off
#include <windows.h>
#include <objbase.h>
#include <spellcheck.h>
// clang-format on
#endif

namespace notedit::spell {

namespace {

std::string to_lower_ascii(std::string_view s) {
    std::string out(s);
    for (char& ch : out) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return out;
}

const std::set<std::string_view>& fallback_dictionary() {
    static const std::set<std::string_view> kWords = {
        "a",       "about",     "add",      "after",   "all",     "also",     "an",      "and",
        "any",     "app",       "are",      "as",      "at",      "be",       "because", "been",
        "before",  "build",     "but",      "by",      "can",     "change",   "check",   "code",
        "color",   "column",    "command",  "compare", "config",  "copy",     "core",    "create",
        "current", "custom",    "dark",     "data",    "date",    "default",  "delete",  "dialog",
        "diff",    "do",        "document", "edit",    "editor",  "empty",    "enable",  "encoding",
        "end",     "error",     "example",  "exit",    "export",  "file",     "files",   "find",
        "first",   "folder",    "font",     "for",     "format",  "from",     "full",    "function",
        "get",     "go",        "good",     "gui",     "have",    "hello",    "help",    "hex",
        "high",    "html",      "if",       "ignore",  "in",      "index",    "info",    "input",
        "insert",  "install",   "into",     "is",      "it",      "item",     "json",    "just",
        "key",     "language",  "left",     "light",   "line",    "lines",    "list",    "load",
        "local",   "log",       "main",     "make",    "map",     "markdown", "match",   "memory",
        "menu",    "mode",      "model",    "modern",  "more",    "move",     "name",    "native",
        "new",     "next",      "no",       "not",     "note",    "notes",    "number",  "of",
        "ok",      "on",        "one",      "only",    "open",    "option",   "or",      "order",
        "other",   "out",       "output",   "page",    "panel",   "paste",    "path",    "plain",
        "preview", "print",     "project",  "quick",   "read",    "ready",    "redo",    "regex",
        "remove",  "replace",   "reset",    "restore", "result",  "return",   "right",   "row",
        "run",     "rust",      "safe",     "same",    "sample",  "save",     "search",  "select",
        "session", "set",       "settings", "shell",   "show",    "side",     "simple",  "size",
        "sort",    "source",    "space",    "spell",   "split",   "start",    "status",  "string",
        "support", "switch",    "symbol",   "syntax",  "system",  "tab",      "table",   "tabs",
        "target",  "test",      "tests",    "text",    "that",    "the",      "theme",   "then",
        "this",    "time",      "title",    "to",      "toggle",  "tool",     "tools",   "tree",
        "true",    "try",       "type",     "undo",    "unicode", "unit",     "update",  "use",
        "user",    "using",     "utf",      "value",   "version", "view",     "warning", "when",
        "where",   "which",     "while",    "window",  "windows", "with",     "word",    "words",
        "work",    "workspace", "wrap",     "write",   "xml",     "yes",      "you",     "your",
    };
    return kWords;
}

std::size_t edit_distance(std::string_view a, std::string_view b) {
    const std::size_t m = a.size();
    const std::size_t n = b.size();
    std::vector<std::size_t> prev(n + 1);
    std::vector<std::size_t> cur(n + 1);
    for (std::size_t j = 0; j <= n; ++j) {
        prev[j] = j;
    }
    for (std::size_t i = 1; i <= m; ++i) {
        cur[0] = i;
        for (std::size_t j = 1; j <= n; ++j) {
            const std::size_t cost = (a[i - 1] == b[j - 1]) ? 0 : 1;
            cur[j] = std::min({prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + cost});
        }
        std::swap(prev, cur);
    }
    return prev[n];
}

#ifdef _WIN32
std::wstring ascii_to_wide(std::string_view s) {
    std::wstring out;
    out.reserve(s.size());
    for (const char ch : s) {
        out.push_back(static_cast<wchar_t>(static_cast<unsigned char>(ch)));
    }
    return out;
}

std::string wide_to_utf8(std::wstring_view ws) {
    if (ws.empty()) {
        return {};
    }
    const int n = ::WideCharToMultiByte(CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), nullptr,
                                        0, nullptr, nullptr);
    if (n <= 0) {
        return {};
    }
    std::string out(static_cast<std::size_t>(n), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), out.data(), n,
                          nullptr, nullptr);
    return out;
}
#endif

} // namespace

#ifdef _WIN32
SpellChecker::SpellChecker() {
    const HRESULT hr_init = ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    com_initialized_ = SUCCEEDED(hr_init);
    ISpellCheckerFactory* factory = nullptr;
    if (SUCCEEDED(::CoCreateInstance(__uuidof(SpellCheckerFactory), nullptr, CLSCTX_INPROC_SERVER,
                                     IID_PPV_ARGS(&factory))) &&
        factory != nullptr) {
        BOOL supported = FALSE;
        if (SUCCEEDED(factory->IsSupported(L"en-US", &supported)) && supported != FALSE) {
            ISpellChecker* checker = nullptr;
            if (SUCCEEDED(factory->CreateSpellChecker(L"en-US", &checker)) && checker != nullptr) {
                com_checker_ = checker;
            }
        }
        factory->Release();
    }
}

SpellChecker::~SpellChecker() noexcept {
    if (com_checker_ != nullptr) {
        static_cast<ISpellChecker*>(com_checker_)->Release();
        com_checker_ = nullptr;
    }
    if (com_initialized_) {
        ::CoUninitialize();
        com_initialized_ = false;
    }
}
#else
SpellChecker::SpellChecker() = default;
SpellChecker::~SpellChecker() noexcept = default;
#endif

void SpellChecker::ignore_word(std::string_view word) {
    const std::string lower = to_lower_ascii(word);
    ignored_.insert(lower);
#ifdef _WIN32
    if (com_checker_ != nullptr) {
        const std::wstring w = ascii_to_wide(word);
        (void)static_cast<ISpellChecker*>(com_checker_)->Ignore(w.c_str());
    }
#endif
}

bool SpellChecker::is_correct(std::string_view word) const {
    if (word.size() < 2) {
        return true;
    }
    const std::string lower = to_lower_ascii(word);
    if (ignored_.contains(lower)) {
        return true;
    }
#ifdef _WIN32
    if (com_checker_ != nullptr) {
        const std::wstring w = ascii_to_wide(word);
        IEnumSpellingError* errors = nullptr;
        if (SUCCEEDED(static_cast<ISpellChecker*>(com_checker_)->Check(w.c_str(), &errors)) &&
            errors != nullptr) {
            ISpellingError* err = nullptr;
            const bool has_error = (errors->Next(&err) == S_OK && err != nullptr);
            if (err != nullptr) {
                err->Release();
            }
            errors->Release();
            return !has_error;
        }
    }
#endif
    return fallback_dictionary().contains(lower);
}

std::vector<std::string>
SpellChecker::suggest( // NOLINT(readability-convert-member-functions-to-static)
    std::string_view word, std::size_t max_count) const {
    std::vector<std::string> out;
#ifdef _WIN32
    if (com_checker_ != nullptr) {
        const std::wstring w = ascii_to_wide(word);
        IEnumString* sug = nullptr;
        if (SUCCEEDED(static_cast<ISpellChecker*>(com_checker_)->Suggest(w.c_str(), &sug)) &&
            sug != nullptr) {
            LPOLESTR item = nullptr;
            while (out.size() < max_count && sug->Next(1, &item, nullptr) == S_OK &&
                   item != nullptr) {
                out.push_back(wide_to_utf8(item));
                ::CoTaskMemFree(item);
                item = nullptr;
            }
            sug->Release();
            return out;
        }
    }
#endif
    const std::string lower = to_lower_ascii(word);
    std::vector<std::pair<std::size_t, std::string_view>> scored;
    for (const auto dict_word : fallback_dictionary()) {
        if (dict_word.size() + 2 < lower.size() || lower.size() + 2 < dict_word.size()) {
            continue;
        }
        const std::size_t d = edit_distance(lower, dict_word);
        if (d <= 2) {
            scored.emplace_back(d, dict_word);
        }
    }
    std::sort(scored.begin(), scored.end());
    for (std::size_t i = 0; i < std::min(max_count, scored.size()); ++i) {
        out.emplace_back(scored[i].second);
    }
    return out;
}

std::vector<Misspelling> SpellChecker::check_line(std::string_view line) const {
    std::vector<Misspelling> out;
    std::size_t i = 0;
    while (i < line.size()) {
        if (std::isalpha(static_cast<unsigned char>(line[i])) == 0) {
            ++i;
            continue;
        }
        const std::size_t start = i;
        while (i < line.size() && std::isalpha(static_cast<unsigned char>(line[i])) != 0) {
            ++i;
        }
        const std::string_view word = line.substr(start, i - start);
        if (word.size() >= 2 && !is_correct(word)) {
            out.push_back(Misspelling{start, i, std::string(word)});
        }
    }
    return out;
}

} // namespace notedit::spell
