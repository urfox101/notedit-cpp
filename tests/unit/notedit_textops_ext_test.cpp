#include "notedit/textops.hpp"
#include "notedit/utf8.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <string>

using namespace notedit::textops;

TEST(CaseConvert, EmptyAndAscii) {
    EXPECT_EQ(to_upper(""), "");
    EXPECT_EQ(to_lower(""), "");
    EXPECT_EQ(to_upper("Hello, World 123"), "HELLO, WORLD 123");
    EXPECT_EQ(to_lower("Hello, World 123"), "hello, world 123");
}

TEST(CaseConvert, Latin1AndLatinExtA) {
    EXPECT_EQ(to_upper("àéîõü ÿ"), "ÀÉÎÕÜ Ÿ");
    EXPECT_EQ(to_lower("ÀÉÎÕÜ Ÿ"), "àéîõü ÿ");
    EXPECT_EQ(to_upper("ß×÷"), "ß×÷");
    EXPECT_EQ(to_upper("āčęğłńőšž"), "ĀČĘĞŁŃŐŠŽ");
    EXPECT_EQ(to_lower("ĀČĘĞŁŃŐŠŽ"), "āčęğłńőšž");
}

TEST(CaseConvert, GreekCyrillicFullwidth) {
    EXPECT_EQ(to_upper("αβγ άέή ς"), "ΑΒΓ ΆΈΉ Σ");
    EXPECT_EQ(to_lower("ΑΒΓ ΆΈΉ"), "αβγ άέή");
    EXPECT_EQ(to_upper("привет ёж"), "ПРИВЕТ ЁЖ");
    EXPECT_EQ(to_lower("ПРИВЕТ Ёж"), "привет ёж");
    EXPECT_EQ(to_upper("ａｂｃ"), "ＡＢＣ");
    EXPECT_EQ(to_lower("ＡＢＣ"), "ａｂｃ");
}

TEST(CaseConvert, CjkEmojiUntouchedAndValid) {
    const std::string s = "中文 abc 😀 テスト";
    EXPECT_EQ(to_upper(s), "中文 ABC 😀 テスト");
    EXPECT_EQ(to_lower("中文 ABC 😀"), "中文 abc 😀");
    EXPECT_TRUE(notedit::utf8::is_valid_utf8(to_upper(s)));
}

TEST(CaseConvert, InvalidBytesPassThrough) {
    const std::string bad = "a\xFF" "b";
    EXPECT_EQ(to_upper(bad), "A\xFF" "B");
    EXPECT_EQ(proper_case(bad), "A\xFF" "B"); // an invalid byte ends the word
}

TEST(CaseConvert, ProperCase) {
    EXPECT_EQ(proper_case(""), "");
    EXPECT_EQ(proper_case("hELLO wORLD"), "Hello World");
    EXPECT_EQ(proper_case("don't stop-me 3rd"), "Don't Stop-Me 3rd");
    EXPECT_EQ(proper_case("привет МИР\nстрока"), "Привет Мир\nСтрока");
    EXPECT_EQ(proper_case("中文 word"), "中文 Word");
    EXPECT_EQ(proper_case("😀 emoji"), "😀 Emoji");
}

TEST(CaseConvert, ProperCaseBlend) {
    EXPECT_EQ(proper_case_blend("hELLO wORLD iPhone"), "HELLO WORLD IPhone");
    EXPECT_EQ(proper_case_blend(""), "");
}

TEST(CaseConvert, SentenceCase) {
    EXPECT_EQ(sentence_case(""), "");
    EXPECT_EQ(sentence_case("hELLO wORLD. tHIS is IT! reALLY? yes"),
              "Hello world. This is it! Really? Yes");
    EXPECT_EQ(sentence_case("no terminator"), "No terminator");
    EXPECT_EQ(sentence_case("version 3.14 is out. ok"), "Version 3.14 is out. Ok");
    EXPECT_EQ(sentence_case("first\n\nsecond"), "First\n\nSecond");
    EXPECT_EQ(sentence_case("中文。hello WORLD"), "中文。Hello world");
    EXPECT_EQ(sentence_case("\"quoted\" start"), "\"Quoted\" start");
}

TEST(CaseConvert, SentenceCaseBlend) {
    EXPECT_EQ(sentence_case_blend("hELLO wORLD. tHIS"), "HELLO wORLD. THIS");
}

TEST(CaseConvert, RandomCase) {
    EXPECT_EQ(random_case("", 1), "");
    const std::string a = random_case("abcdefghijklmnopqrstuvwxyz", 42);
    EXPECT_EQ(a, random_case("abcdefghijklmnopqrstuvwxyz", 42));
    EXPECT_EQ(to_lower(a), "abcdefghijklmnopqrstuvwxyz");
    EXPECT_NE(a, "abcdefghijklmnopqrstuvwxyz");
    EXPECT_NE(a, to_upper(a));
    EXPECT_NE(a, random_case("abcdefghijklmnopqrstuvwxyz", 43));
    const std::string mixed = random_case("中é1 😀ж", 7);
    EXPECT_TRUE(notedit::utf8::is_valid_utf8(mixed));
    EXPECT_EQ(to_lower(mixed), "中é1 😀ж");
}

TEST(SortLines, LexicographicAndCaseInsensitive) {
    EXPECT_EQ(sort_lines("", LineSort::LexicographicAscending), "");
    EXPECT_EQ(sort_lines("b\nA\na\nB\n", LineSort::LexicographicAscending), "A\nB\na\nb\n");
    EXPECT_EQ(sort_lines("b\nA\na\nB", LineSort::CaseInsensitiveAscending), "A\na\nb\nB");
    EXPECT_EQ(sort_lines("b\nA\na\nB\n", LineSort::CaseInsensitiveDescending), "b\nB\nA\na\n");
    EXPECT_EQ(sort_lines("only", LineSort::LexicographicDescending), "only");
    EXPECT_EQ(sort_lines("\n", LineSort::LexicographicAscending), "\n");
}

TEST(SortLines, ByLengthCountsCharacters) {
    EXPECT_EQ(sort_lines("ccc\n中文\n😀\nbb\n", LineSort::LengthAscending), "😀\n中文\nbb\nccc\n");
    EXPECT_EQ(sort_lines("a\nccc\nbb", LineSort::LengthDescending), "ccc\nbb\na");
}

TEST(SortLines, Integers) {
    EXPECT_EQ(sort_lines("10\n9\n-3\nabc\n+2\n007\n", LineSort::IntegerAscending),
              "abc\n-3\n+2\n007\n9\n10\n");
    EXPECT_EQ(sort_lines("10\n9\n-3\nabc\n", LineSort::IntegerDescending), "10\n9\n-3\nabc\n");
    EXPECT_EQ(sort_lines("123456789012345678901234567890\n99999999999999999999\n",
                         LineSort::IntegerAscending),
              "99999999999999999999\n123456789012345678901234567890\n");
    // stable among equal values and among non-numeric lines
    EXPECT_EQ(sort_lines("x\n1\ny\n01\n", LineSort::IntegerAscending), "x\ny\n1\n01\n");
}

TEST(SortLines, Decimals) {
    EXPECT_EQ(sort_lines("1.5\n1.25\n-0.5\n10\n", LineSort::DecimalDotAscending),
              "-0.5\n1.25\n1.5\n10\n");
    EXPECT_EQ(sort_lines("1,5\n1,25\n-0,5\n10\nzzz", LineSort::DecimalCommaAscending),
              "zzz\n-0,5\n1,25\n1,5\n10");
    EXPECT_EQ(sort_lines("1,5\n1,25\n", LineSort::DecimalCommaDescending), "1,5\n1,25\n");
    // dot mode: comma ends the number
    EXPECT_EQ(sort_lines("2,9\n1.5\n", LineSort::DecimalDotAscending), "1.5\n2,9\n");
    EXPECT_EQ(sort_lines("1.50\n1.5\n", LineSort::DecimalDotAscending), "1.50\n1.5\n");
}

TEST(SortLines, RandomIsPermutationAndDeterministic) {
    std::string in;
    for (int i = 0; i < 50; ++i) {
        in += std::to_string(i) + "\n";
    }
    const std::string a = sort_lines(in, LineSort::Random, 5);
    EXPECT_EQ(a, sort_lines(in, LineSort::Random, 5));
    EXPECT_NE(a, in);
    EXPECT_EQ(sort_lines(a, LineSort::IntegerAscending), in);
    EXPECT_EQ(sort_lines("", LineSort::Random, 1), "");
    EXPECT_EQ(sort_lines("one", LineSort::Random, 1), "one");
}

TEST(SortLines, HundredThousandLinesFast) {
    std::string in;
    for (int i = 0; i < 100000; ++i) {
        in += std::to_string((i * 7919) % 100003) + "\n";
    }
    const auto t0 = std::chrono::steady_clock::now();
    for (const auto mode : {LineSort::LexicographicAscending, LineSort::CaseInsensitiveAscending,
                            LineSort::IntegerDescending, LineSort::DecimalDotAscending,
                            LineSort::LengthAscending, LineSort::Random}) {
        const std::string out = sort_lines(in, mode, 1);
        EXPECT_EQ(out.size(), in.size());
    }
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now() - t0)
                        .count();
    EXPECT_LT(ms, 5000);
}

TEST(LineCleanup, ConsecutiveDuplicates) {
    EXPECT_EQ(remove_consecutive_duplicate_lines(""), "");
    EXPECT_EQ(remove_consecutive_duplicate_lines("a\na\nb\na\na\n"), "a\nb\na\n");
    EXPECT_EQ(remove_consecutive_duplicate_lines("中\n中\n文"), "中\n文");
    EXPECT_EQ(remove_consecutive_duplicate_lines("x"), "x");
}

TEST(LineCleanup, EolToSpace) {
    EXPECT_EQ(eol_to_space(""), "");
    EXPECT_EQ(eol_to_space("a\nb\r\nc\rd"), "a b c d");
    EXPECT_EQ(eol_to_space("中\n文\n"), "中 文 ");
    EXPECT_EQ(trim_both_and_eol_to_space(""), "");
    EXPECT_EQ(trim_both_and_eol_to_space("  a  \n\t b\r\nc"), "a b c");
    EXPECT_EQ(trim_both_and_eol_to_space("  中 \n"), "中 ");
}

TEST(LineCleanup, LeadingSpacesToTabs) {
    EXPECT_EQ(leading_spaces_to_tabs(""), "");
    EXPECT_EQ(leading_spaces_to_tabs("        x"), "\t\tx");
    EXPECT_EQ(leading_spaces_to_tabs("      x"), "\t  x");
    EXPECT_EQ(leading_spaces_to_tabs("a        b\n    c\n  d"), "a        b\n\tc\n  d");
    EXPECT_EQ(leading_spaces_to_tabs("  \t x"), "\t x");
    EXPECT_EQ(leading_spaces_to_tabs("  中文", 2), "\t中文");
}
