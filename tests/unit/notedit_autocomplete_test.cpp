#include "notedit/autocomplete.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace ac = notedit::autocomplete;

TEST(AutocompleteWordRange, EmptyText) {
    const auto r = ac::word_range_at("", 0);
    EXPECT_TRUE(r.empty());
    EXPECT_EQ(r.start, 0U);
}

TEST(AutocompleteWordRange, CaretAtStartMiddleAndEnd) {
    const std::string_view text = "hello world";
    auto start = ac::word_range_at(text, 0);
    EXPECT_EQ(start.start, 0U);
    EXPECT_EQ(start.end, 5U);

    auto middle = ac::word_range_at(text, 2);
    EXPECT_EQ(middle.start, 0U);
    EXPECT_EQ(middle.end, 5U);

    auto end = ac::word_range_at(text, 5);
    EXPECT_EQ(end.start, 0U);
    EXPECT_EQ(end.end, 5U);
}

TEST(AutocompleteWordRange, CaretBetweenSpacesIsEmpty) {
    const std::string_view text = "a  b";
    const auto r = ac::word_range_at(text, 2);
    EXPECT_TRUE(r.empty());
    EXPECT_EQ(r.start, 2U);
    EXPECT_EQ(r.end, 2U);
}

TEST(AutocompleteWordRange, OffsetsCountCharactersNotBytes) {
    // "中文 hello": 中 and 文 are 3 bytes each, so hello is at bytes 7..12 but characters 3..8.
    const auto r = ac::word_range_at("中文 hello", 4);
    EXPECT_EQ(r.start, 3U);
    EXPECT_EQ(r.end, 8U);

    // An emoji (4 bytes, 1 character) before the word.
    const auto e = ac::word_range_at("\xF0\x9F\x98\x80 hello", 3);
    EXPECT_EQ(e.start, 2U);
    EXPECT_EQ(e.end, 7U);
}

TEST(AutocompleteWordRange, UnderscoresAndDigitsAreWordCharacters) {
    const auto r = ac::word_range_at("x my_var2 y", 5);
    EXPECT_EQ(r.start, 2U);
    EXPECT_EQ(r.end, 9U);
}

TEST(AutocompleteWordRange, OffsetBeyondEndIsClamped) {
    const auto r = ac::word_range_at("abc", 100);
    EXPECT_EQ(r.start, 0U);
    EXPECT_EQ(r.end, 3U);
}

TEST(AutocompleteWordChar, ChineseIsNotPartOfWord) {
    EXPECT_FALSE(ac::is_word_char(U'中'));
    EXPECT_FALSE(ac::is_word_char(U'あ'));
    EXPECT_FALSE(ac::is_word_char(U'한'));
    EXPECT_FALSE(ac::is_word_char(U'，'));
    EXPECT_TRUE(ac::is_word_char(U'é'));
    EXPECT_TRUE(ac::is_word_char(U'7'));
    EXPECT_TRUE(ac::is_word_char(U'_'));
    EXPECT_FALSE(ac::is_word_char(U'-'));

    const auto r = ac::word_range_at("中文abc", 2);
    EXPECT_EQ(r.start, 2U);
    EXPECT_EQ(r.end, 5U);
}

TEST(AutocompleteCollect, EmptyTextAndEmptyPrefix) {
    EXPECT_TRUE(ac::collect_word_completions("", "he").empty());
    EXPECT_TRUE(ac::collect_word_completions("hello help", "").empty());
}

TEST(AutocompleteCollect, DuplicatesReturnedOnce) {
    const auto res = ac::collect_word_completions("hello help hello helping help", "he");
    const std::vector<std::string> expected{"hello", "help", "helping"};
    EXPECT_EQ(res, expected);
}

TEST(AutocompleteCollect, PrefixItselfIsNotReturned) {
    const auto res = ac::collect_word_completions("hello he", "hello");
    EXPECT_TRUE(res.empty());
}

TEST(AutocompleteCollect, CaseInsensitiveByDefault) {
    const auto res = ac::collect_word_completions("Apple apricot AVOCADO", "AP");
    const std::vector<std::string> expected{"Apple", "apricot"};
    EXPECT_EQ(res, expected);
}

TEST(AutocompleteCollect, CaseSensitiveMatching) {
    const auto res = ac::collect_word_completions("Apple apricot", "Ap", 50, false);
    const std::vector<std::string> expected{"Apple"};
    EXPECT_EQ(res, expected);
}

TEST(AutocompleteCollect, MaxResultsAppliedAfterSorting) {
    const auto res = ac::collect_word_completions("delta alpha charlie bravo", "", 2);
    EXPECT_TRUE(res.empty());

    const auto limited = ac::collect_word_completions("zeta zebra beta bet bee", "be", 2);
    const std::vector<std::string> expected{"bee", "bet"};
    EXPECT_EQ(limited, expected);
}

TEST(AutocompleteCollect, ChineseTextProducesNoGiantWords) {
    const auto res = ac::collect_word_completions("中文中文中文 hello 中文 helpers", "he");
    const std::vector<std::string> expected{"hello", "helpers"};
    EXPECT_EQ(res, expected);
}

TEST(AutocompleteCollect, InvalidUtf8DoesNotHang) {
    const std::string text = std::string("hello\xFF\xFE help\xC3") + "hex";
    const auto res = ac::collect_word_completions(text, "he");
    EXPECT_FALSE(res.empty());
}

TEST(AutocompleteCollect, LargeTextFinishesQuickly) {
    std::string text;
    text.reserve(5'000'000);
    for (std::size_t i = 0; i < 200'000; ++i) {
        text += "word" + std::to_string(i) + " ";
    }
    const auto begin = std::chrono::steady_clock::now();
    const auto res = ac::collect_word_completions(text, "word1", 0);
    const auto elapsed = std::chrono::steady_clock::now() - begin;
    EXPECT_FALSE(res.empty());
    EXPECT_LT(elapsed, std::chrono::seconds(2));
}
