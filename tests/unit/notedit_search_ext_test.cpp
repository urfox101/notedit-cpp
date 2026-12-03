#include "notedit/search.hpp"
#include "notedit/utf8.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

using namespace notedit::search;

namespace {

CompiledQuery rx(std::string_view p, bool match_case = true, bool dot_all = false) {
    SearchOptions o;
    o.use_regex = true;
    o.match_case = match_case;
    o.dot_matches_newline = dot_all;
    return compile(p, o);
}

CompiledQuery lit(std::string_view p, bool extended = false) {
    SearchOptions o;
    o.match_case = true;
    o.extended = extended;
    return compile(p, o);
}

} // namespace

TEST(UnescapeExtended, BasicEscapes) {
    EXPECT_EQ(unescape_extended(""), "");
    EXPECT_EQ(unescape_extended("plain"), "plain");
    EXPECT_EQ(unescape_extended("a\\nb\\r\\tc"), "a\nb\r\tc");
    EXPECT_EQ(unescape_extended("\\\\n"), "\\n");
    EXPECT_EQ(unescape_extended("x\\0y"), std::string("x\0y", 3));
}

TEST(UnescapeExtended, NumericEscapes) {
    EXPECT_EQ(unescape_extended("\\x41\\x7a"), "Az");
    EXPECT_EQ(unescape_extended("\\u4e2d\\u6587"), "中文");
    EXPECT_EQ(unescape_extended("\\u0041"), "A");
    EXPECT_EQ(unescape_extended("\\o101"), "A");
    EXPECT_EQ(unescape_extended("\\d065"), "A");
    EXPECT_EQ(unescape_extended("\\b01000001"), "A");
    // bytes >= 0x80 become the Latin-1 character so the result stays valid UTF-8
    EXPECT_EQ(unescape_extended("\\xE9"), "é");
    EXPECT_TRUE(notedit::utf8::is_valid_utf8(unescape_extended("\\xFF\\o377\\d255\\b11111111")));
}

TEST(UnescapeExtended, MalformedStaysLiteral) {
    EXPECT_EQ(unescape_extended("\\x4"), "\\x4");
    EXPECT_EQ(unescape_extended("\\xZZ"), "\\xZZ");
    EXPECT_EQ(unescape_extended("\\u12"), "\\u12");
    EXPECT_EQ(unescape_extended("\\ud800"), "\\ud800");
    EXPECT_EQ(unescape_extended("\\o777"), "\\o777");
    EXPECT_EQ(unescape_extended("\\o18"), "\\o18");
    EXPECT_EQ(unescape_extended("\\d256"), "\\d256");
    EXPECT_EQ(unescape_extended("\\b0101"), "\\b0101");
    EXPECT_EQ(unescape_extended("\\q"), "\\q");
    EXPECT_EQ(unescape_extended("end\\"), "end\\");
    EXPECT_EQ(unescape_extended("\\"), "\\");
    EXPECT_EQ(unescape_extended("中\\n文"), "中\n文");
}

TEST(SearchExt, ExtendedModeCompile) {
    const auto q = lit("a\\tb\\n", true);
    EXPECT_EQ(count_matches(q, "a\tb\nxa\tb\n"), 2U);
    EXPECT_EQ(count_matches(lit("a\\tb", false), "a\tb"), 0U); // not extended: literal backslash
    EXPECT_EQ(count_matches(lit("\\x00", true), std::string("a\0b", 3)), 1U);
    EXPECT_EQ(count_matches(lit("\\u4e2d", true), "中文中"), 2U);
    // regex wins over extended
    SearchOptions o;
    o.use_regex = true;
    o.extended = true;
    EXPECT_EQ(count_matches(compile("a\\d+", o), "a12 a3"), 2U);
}

TEST(SearchExt, DotMatchesNewline) {
    EXPECT_EQ(count_matches(rx("a.b"), "a\nb"), 0U);
    EXPECT_EQ(count_matches(rx("a.b", true, true), "a\nb"), 1U);
    EXPECT_EQ(count_matches(rx("a.*b", true, true), "a\n\nxb"), 1U);
    EXPECT_EQ(count_matches(rx("a\\.b", true, true), "a\nb a.b"), 1U); // escaped dot untouched
    EXPECT_EQ(count_matches(rx("a[.]b", true, true), "a\nb a.b"), 1U);
}

TEST(SearchExt, DotIsUtf8AwareForNonAscii) {
    const auto q = rx("a.c");
    EXPECT_EQ(count_matches(q, "a中c"), 1U);
    EXPECT_EQ(count_matches(q, "a😀c"), 1U);
    const auto all = find_all(rx("^.$"), "中\n😀\nx");
    ASSERT_EQ(all.size(), 3U);
    EXPECT_EQ(all[0], (MatchSpan{0, 3}));
    EXPECT_EQ(all[1], (MatchSpan{4, 8}));
    EXPECT_EQ(rx(".").has_utf8_regex, true);
    EXPECT_EQ(rx("abc").has_utf8_regex, false);
    // replacing never splits a character
    const std::string out = replace_all(rx("."), "中a", "<$0>");
    EXPECT_EQ(out, "<中><a>");
    EXPECT_TRUE(notedit::utf8::is_valid_utf8(out));
}

TEST(SearchExt, FindAll) {
    EXPECT_TRUE(find_all(lit("x"), "").empty());
    const auto m = find_all(lit("ab"), "abxab");
    ASSERT_EQ(m.size(), 2U);
    EXPECT_EQ(m[1], (MatchSpan{3, 5}));
    EXPECT_EQ(find_all(lit("a"), "aaaa", 2).size(), 2U);
    EXPECT_EQ(find_all(lit("中"), "x中y中").size(), 2U);
    EXPECT_EQ(find_all(lit("中"), "x中y中")[0], (MatchSpan{1, 4}));
}

TEST(SearchExt, ZeroLengthMatchesTerminate) {
    EXPECT_EQ(find_all(rx("^"), "a\nb\n").size(), 3U); // before a, before b, final empty line
    EXPECT_EQ(find_all(rx("$"), "a\nb").size(), 2U);
    EXPECT_EQ(find_all(rx("\\b"), "ab cd").size(), 4U);
    EXPECT_EQ(find_all(rx("a*"), "baab").size(), 4U); // "", "aa", "" (before b)... see below
    EXPECT_TRUE(find_all(rx("x*"), "").size() <= 1U);
    EXPECT_EQ(find_all(rx("^"), "").size(), 1U);
    // empty matches are never reported inside a multi-byte character
    for (const auto& s : find_all(rx("x*"), "中文")) {
        EXPECT_EQ(s.start % 3, 0U);
    }
    EXPECT_EQ(find_all(rx("x*"), "中文").size(), 3U);
    EXPECT_EQ(count_matches(rx("x*"), "中😀"), 3U);
    const auto out = replace_all_counted(rx("x*"), "中a", "-");
    EXPECT_EQ(out.text, "-中-a-");
    EXPECT_EQ(out.replacements, 3U);
    EXPECT_EQ(replace_all(rx("^"), "a\nb", "> "), "> a\n> b");
    // find_next on empty matches advances
    const auto q = rx("a*");
    std::size_t at = 0;
    for (int i = 0; i < 20; ++i) {
        const auto f = find_next(q, "baab", at, at, true, false);
        if (!f) {
            break;
        }
        at = std::max(f->end, at + 1);
    }
    EXPECT_GT(at, 0U);
}

TEST(SearchExt, FindNextForwardBackwardWrap) {
    const std::string t = "ab ab ab";
    const auto q = lit("ab");
    EXPECT_EQ(*find_next(q, t, 0, 0, true), (MatchSpan{0, 2}));
    EXPECT_EQ(*find_next(q, t, 0, 2, true), (MatchSpan{3, 5}));
    EXPECT_EQ(*find_next(q, t, 6, 8, true), (MatchSpan{0, 2})); // wraps
    EXPECT_FALSE(find_next(q, t, 6, 8, true, false).has_value());
    EXPECT_EQ(*find_next(q, t, 6, 8, false), (MatchSpan{3, 5}));
    EXPECT_EQ(*find_next(q, t, 0, 2, false), (MatchSpan{6, 8})); // wraps backwards
    EXPECT_FALSE(find_next(q, t, 0, 2, false, false).has_value());
    EXPECT_EQ(*find_next(q, t, 4, 4, false), (MatchSpan{3, 5}));
    EXPECT_FALSE(find_next(lit("zz"), t, 0, 0, true).has_value());
    EXPECT_FALSE(find_next(lit("zz"), t, 3, 3, false).has_value());
    EXPECT_FALSE(find_next(q, "", 0, 0, true).has_value());
    EXPECT_FALSE(find_next(q, "", 0, 0, false).has_value());
    // from beyond the end is clamped
    EXPECT_EQ(*find_next(q, t, 100, 100, true), (MatchSpan{0, 2}));
    EXPECT_FALSE(find_next(q, t, 100, 100, true, false).has_value());
    // multibyte
    const std::string c = "中文 中文";
    EXPECT_EQ(*find_next(lit("中文"), c, 0, 6, true), (MatchSpan{7, 13}));
    EXPECT_EQ(*find_next(lit("中文"), c, 7, 13, false), (MatchSpan{0, 6}));
    // regex with ^ via multiline
    EXPECT_EQ(*find_next(rx("^b"), "a\nb\nb", 0, 0, true), (MatchSpan{2, 3}));
    EXPECT_EQ(*find_next(rx("^b"), "a\nb\nb", 0, 3, true), (MatchSpan{4, 5}));
    EXPECT_EQ(*find_next(rx("a$"), "a\na\n", 0, 1, true), (MatchSpan{2, 3}));
    // lookbehind-ish context: \b at the start of a later search
    EXPECT_EQ(*find_next(rx("\\bcd"), "abcd cd", 0, 0, true), (MatchSpan{5, 7}));
}

TEST(SearchExt, MatchingLines) {
    EXPECT_TRUE(matching_lines(lit("a"), "").empty());
    EXPECT_EQ(matching_lines(lit("a"), "a\nb\na a\nc"), (std::vector<std::size_t>{0, 2}));
    EXPECT_EQ(matching_lines(lit("中"), "x\n中\n中中"), (std::vector<std::size_t>{1, 2}));
    // multi-line match marks every line it touches
    EXPECT_EQ(matching_lines(rx("b\\nc"), "a\nb\nc\nd"), (std::vector<std::size_t>{1, 2}));
    EXPECT_EQ(matching_lines(rx("^$"), "a\n\nb\n"), (std::vector<std::size_t>{1, 3}));
    EXPECT_EQ(matching_lines(rx("\\n"), "a\nb"), (std::vector<std::size_t>{0}));
    EXPECT_EQ(matching_lines(rx("^"), "a\nb"), (std::vector<std::size_t>{0, 1}));
    EXPECT_EQ(matching_lines(rx("zzz"), "a\nb"), std::vector<std::size_t>{});
    EXPECT_EQ(matching_lines(lit("c"), "a\nb\nc"), (std::vector<std::size_t>{2}));
}

TEST(SearchExt, RangeCountAndReplace) {
    const std::string t = "aa|aa|aa";
    const auto q = lit("a");
    EXPECT_EQ(count_matches_in_range(q, t, 3, 5), 2U);
    EXPECT_EQ(count_matches_in_range(q, t, 2, 3), 0U);
    EXPECT_EQ(count_matches_in_range(q, t, 5, 3), 0U);
    EXPECT_EQ(count_matches_in_range(q, t, 0, 100), 6U);
    EXPECT_EQ(count_matches_in_range(q, "", 0, 0), 0U);
    const auto r = replace_all_in_range(q, t, 3, 5, "bbb");
    EXPECT_EQ(r.text, "aa|bbbbbb|aa");
    EXPECT_EQ(r.replacements, 2U);
    EXPECT_EQ(r.range_end, 9U);
    const auto none = replace_all_in_range(q, t, 2, 3, "x");
    EXPECT_EQ(none.text, t);
    EXPECT_EQ(none.replacements, 0U);
    EXPECT_EQ(none.range_end, 3U);
    const auto full = replace_all_in_range(q, t, 0, 999, "-");
    EXPECT_EQ(full.text, "--|--|--");
    EXPECT_EQ(full.replacements, 6U);
    const auto cjk = replace_all_in_range(lit("文"), "中文文x", 0, 9, "!");
    EXPECT_EQ(cjk.text, "中!!x");
    EXPECT_EQ(cjk.range_end, 5U);
    EXPECT_EQ(replace_all_counted(rx("(a)(b)"), "ab ab", "$2$1").text, "ba ba");
    EXPECT_EQ(replace_all_counted(lit("q"), "", "x").replacements, 0U);
    // context before the range is visible to \b and ^
    EXPECT_EQ(count_matches_in_range(rx("\\bb"), "ab b", 1, 4), 1U);
}

TEST(SearchExt, ExistingBehaviourPreserved) {
    SearchOptions o;
    o.whole_word = true;
    const auto q = compile("cat", o);
    EXPECT_EQ(count_matches(q, "cat concat Cat cat."), 3U);
    EXPECT_EQ(replace_all(q, "cat dog", "bird"), "bird dog");
    EXPECT_THROW(compile("", o), std::runtime_error);
    SearchOptions bad;
    bad.use_regex = true;
    EXPECT_THROW(compile("(", bad), std::runtime_error);
}

TEST(SearchExt, LargeTextIsFast) {
    std::string t;
    t.reserve(1100000);
    while (t.size() < 1000000) {
        t += "lorem ipsum 中文 dolor sit amet\n";
    }
    const auto t0 = std::chrono::steady_clock::now();
    const auto lits = find_all(lit("ipsum"), t);
    EXPECT_GT(lits.size(), 20000U);
    EXPECT_EQ(matching_lines(lit("ipsum"), t).size(), lits.size());
    EXPECT_EQ(count_matches(rx("^lorem"), t), lits.size());
    const auto r = replace_all_counted(lit("dolor"), t, "DOLOR");
    EXPECT_EQ(r.replacements, lits.size());
    EXPECT_TRUE(find_next(lit("amet"), t, t.size() - 3, t.size() - 3, true).has_value());
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now() - t0)
                        .count();
    EXPECT_LT(ms, 10000);
}

TEST(SearchExt, FindInFilesHiddenFolders) {
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "notedit_hidden_fif_test";
    fs::remove_all(root);
    fs::create_directories(root / ".hidden");
    fs::create_directories(root / "visible");
    const auto write = [](const fs::path& p) {
        std::ofstream(p, std::ios::binary) << "needle here\n";
    };
    write(root / "top.txt");
    write(root / ".hidden" / "a.txt");
    write(root / "visible" / "b.txt");
    const auto q = lit("needle");

    const auto skipped = find_in_files(root, q);
    EXPECT_EQ(skipped.size(), 2U);
    for (const auto& h : skipped) {
        EXPECT_EQ(h.path.string().find(".hidden"), std::string::npos);
    }
    const auto all = find_in_files(root, q, "", true, 64ULL * 1024ULL * 1024ULL, true);
    EXPECT_EQ(all.size(), 3U);

    const auto rep = replace_in_files(root, q, "pin", false, "", true, 64ULL * 1024ULL * 1024ULL,
                                      false);
    EXPECT_EQ(rep.files_modified, 2U);
    std::ifstream hidden(root / ".hidden" / "a.txt");
    std::string line;
    std::getline(hidden, line);
    EXPECT_EQ(line, "needle here");
    hidden.close();
    fs::remove_all(root);
}