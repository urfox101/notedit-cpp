#include "notedit/lineops.hpp"
#include "notedit/utf8.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <string>

using namespace notedit;
using namespace notedit::lineops;

namespace {

struct Applied {
    std::string text;
    Sel sel;
    bool changed;

    std::string selected() const {
        const std::size_t a = utf8::char_to_byte(text, sel.start());
        const std::size_t b = utf8::char_to_byte(text, sel.end());
        return text.substr(a, b - a);
    }
};

Applied run_edits(const std::string& text, const LineEditResult& r) {
    TextBuffer b(text);
    b.apply_edits(r.edits);
    return {b.text(), r.selection, r.changed()};
}

const CommentStyle kCpp = comment_style_for("cpp");
const CommentStyle kPy = comment_style_for("python");
const CommentStyle kHtml = comment_style_for("html");

} // namespace

TEST(LineOps, SelectionLines) {
    const TextBuffer b("one\ntwo\nthree\n");
    EXPECT_EQ(lines_of_selection(b, Sel::caret(5)).first, 1U);
    const LineRange r = lines_of_selection(b, Sel::range(1, 8));
    EXPECT_EQ(r.first, 0U);
    EXPECT_EQ(r.last, 1U);
    // selection ending at column 0 of the next line excludes it
    const LineRange r2 = lines_of_selection(b, Sel::range(0, 8));
    EXPECT_EQ(r2.last, 1U);
    EXPECT_EQ(lines_of_selection(b, Sel::range(8, 0)).last, 1U);
}

TEST(LineOps, MoveUpDown) {
    const std::string t = "a\nb\nc\n";
    auto up = run_edits(t, move_lines_up(TextBuffer(t), {1, 1}, Sel::caret(3)));
    EXPECT_EQ(up.text, "b\na\nc\n");
    EXPECT_EQ(up.sel, Sel::caret(1));
    auto down = run_edits(t, move_lines_down(TextBuffer(t), {0, 1}, Sel::range(0, 3)));
    EXPECT_EQ(down.text, "c\na\nb\n");
    EXPECT_EQ(down.sel, Sel::range(2, 5));
    // boundaries
    EXPECT_FALSE(move_lines_up(TextBuffer(t), {0, 0}, Sel::caret(0)).changed());
    EXPECT_FALSE(move_lines_down(TextBuffer(t), {2, 2}, Sel::caret(4)).changed());
    // last line without trailing newline
    const std::string u = "a\nb";
    EXPECT_EQ(run_edits(u, move_lines_up(TextBuffer(u), {1, 1}, Sel::caret(2))).text, "b\na");
    EXPECT_EQ(run_edits(u, move_lines_down(TextBuffer(u), {0, 0}, Sel::caret(0))).text, "b\na");
    EXPECT_FALSE(move_lines_up(TextBuffer(""), {0, 0}, Sel::caret(0)).changed());
    // CJK
    const std::string c = "中文\n😀\n";
    auto m = run_edits(c, move_lines_down(TextBuffer(c), {0, 0}, Sel::caret(1)));
    EXPECT_EQ(m.text, "😀\n中文\n");
    EXPECT_EQ(m.sel, Sel::caret(3));
    // block range that includes the phantom line is trimmed
    EXPECT_EQ(run_edits(t, move_lines_up(TextBuffer(t), {2, 3}, Sel::caret(4))).text, "a\nc\nb\n");
}

TEST(LineOps, Duplicate) {
    const std::string t = "a\nb\n";
    auto d = run_edits(t, duplicate_lines(TextBuffer(t), {0, 0}, Sel::caret(1)));
    EXPECT_EQ(d.text, "a\na\nb\n");
    EXPECT_EQ(d.sel, Sel::caret(3));
    auto e = run_edits("a\nb", duplicate_lines(TextBuffer("a\nb"), {0, 1}, Sel::range(0, 3)));
    EXPECT_EQ(e.text, "a\nb\na\nb");
    EXPECT_EQ(e.sel, Sel::range(4, 7));
    auto f = run_edits("", duplicate_lines(TextBuffer(""), {0, 0}, Sel::caret(0)));
    EXPECT_EQ(f.text, "\n");
    EXPECT_EQ(run_edits("中\n", duplicate_lines(TextBuffer("中\n"), {0, 0}, Sel::caret(0))).text,
              "中\n中\n");
}

TEST(LineOps, JoinLines) {
    auto j = run_edits("a\n  b\n\t c\nd\n", join_lines(TextBuffer("a\n  b\n\t c\nd\n"), {0, 2}));
    EXPECT_EQ(j.text, "a b c\nd\n");
    EXPECT_EQ(j.selected(), "a b c");
    // single line joins with the next
    EXPECT_EQ(run_edits("x\n y\nz", join_lines(TextBuffer("x\n y\nz"), {0, 0})).text, "x y\nz");
    // last line: nothing to join, final newline preserved
    EXPECT_FALSE(join_lines(TextBuffer("a\nb\n"), {1, 1}).changed());
    EXPECT_FALSE(join_lines(TextBuffer(""), {0, 0}).changed());
    EXPECT_EQ(run_edits("a\nb\n", join_lines(TextBuffer("a\nb\n"), {0, 5})).text, "a b\n");
    // empty / whitespace-only lines contribute nothing
    EXPECT_EQ(run_edits("a\n\n   \nb", join_lines(TextBuffer("a\n\n   \nb"), {0, 3})).text, "a b");
    EXPECT_EQ(run_edits("\nb", join_lines(TextBuffer("\nb"), {0, 1})).text, "b");
    EXPECT_EQ(run_edits("中\n文", join_lines(TextBuffer("中\n文"), {0, 1})).text, "中 文");
}

TEST(LineOps, SplitLines) {
    auto s = run_edits("aaa bbb ccc", split_lines(TextBuffer("aaa bbb ccc"), {0, 0}, 8));
    EXPECT_EQ(s.text, "aaa bbb\nccc");
    EXPECT_EQ(s.sel, Sel::range(0, 11));
    EXPECT_EQ(run_edits("abcdefghij", split_lines(TextBuffer("abcdefghij"), {0, 0}, 4)).text,
              "abcd\nefgh\nij");
    // CJK counts as 2 cells and is never cut
    EXPECT_EQ(run_edits("中文字符", split_lines(TextBuffer("中文字符"), {0, 0}, 4)).text, "中文\n字符");
    EXPECT_EQ(run_edits("中文字符", split_lines(TextBuffer("中文字符"), {0, 0}, 1)).text, "中\n文\n字\n符");
    EXPECT_EQ(run_edits("😀😀😀", split_lines(TextBuffer("😀😀😀"), {0, 0}, 4)).text, "😀😀\n😀");
    EXPECT_FALSE(split_lines(TextBuffer("short"), {0, 0}, 10).changed());
    EXPECT_FALSE(split_lines(TextBuffer("anything"), {0, 0}, 0).changed());
    EXPECT_FALSE(split_lines(TextBuffer(""), {0, 0}, 5).changed());
    // only the range is split, trailing newline kept
    EXPECT_EQ(run_edits("abcdef\nabcdef\n", split_lines(TextBuffer("abcdef\nabcdef\n"), {1, 1}, 3)).text,
              "abcdef\nabc\ndef\n");
    EXPECT_EQ(run_edits("a b c d", split_lines(TextBuffer("a b c d"), {0, 0}, 3)).text, "a b\nc d");
}

TEST(LineOps, InsertBlankLines) {
    auto a = run_edits("a\nb\n", insert_blank_line_above(TextBuffer("a\nb\n"), 1));
    EXPECT_EQ(a.text, "a\n\nb\n");
    EXPECT_EQ(a.sel, Sel::caret(2));
    auto b = run_edits("a\nb\n", insert_blank_line_below(TextBuffer("a\nb\n"), 0));
    EXPECT_EQ(b.text, "a\n\nb\n");
    EXPECT_EQ(b.sel, Sel::caret(2));
    auto c = run_edits("a\nb", insert_blank_line_below(TextBuffer("a\nb"), 1));
    EXPECT_EQ(c.text, "a\nb\n");
    EXPECT_EQ(c.sel, Sel::caret(4));
    auto d = run_edits("", insert_blank_line_above(TextBuffer(""), 0));
    EXPECT_EQ(d.text, "\n");
    EXPECT_EQ(run_edits("中", insert_blank_line_above(TextBuffer("中"), 0)).text, "\n中");
    EXPECT_EQ(run_edits("", insert_blank_line_below(TextBuffer(""), 0)).text, "\n");
}

TEST(LineOps, IndentUnindent) {
    const std::string t = "a\n\n  b\n";
    IndentUnit tab;
    auto i = run_edits(t, indent_lines(TextBuffer(t), {0, 3}, tab));
    EXPECT_EQ(i.text, "\ta\n\n\t  b\n"); // empty line and phantom line untouched
    EXPECT_EQ(i.sel, Sel::range(0, 8));
    IndentUnit sp{false, 2};
    EXPECT_EQ(run_edits(t, indent_lines(TextBuffer(t), {0, 2}, sp)).text, "  a\n\n    b\n");
    auto u = run_edits("\ta\n    b\n c\nd", unindent_lines(TextBuffer("\ta\n    b\n c\nd"), {0, 3}, IndentUnit{false, 2}));
    EXPECT_EQ(u.text, "a\n  b\nc\nd");
    EXPECT_FALSE(unindent_lines(TextBuffer("x"), {0, 0}, tab).changed());
    EXPECT_EQ(run_edits("中文", indent_lines(TextBuffer("中文"), {0, 0}, sp)).text, "  中文");
    EXPECT_FALSE(indent_lines(TextBuffer(""), {0, 0}, tab).changed());
}

TEST(LineOps, ToggleLineComment) {
    const std::string t = "int a;\n    int b;\n\nint c;\n";
    auto c = run_edits(t, toggle_line_comment(TextBuffer(t), {0, 3}, kCpp));
    EXPECT_EQ(c.text, "// int a;\n    // int b;\n\n// int c;\n");
    auto u = run_edits(c.text, toggle_line_comment(TextBuffer(c.text), {0, 3}, kCpp));
    EXPECT_EQ(u.text, t);
    // mixed: comments everything, toggling back restores
    const std::string m = "// x\ny\n";
    auto m1 = run_edits(m, toggle_line_comment(TextBuffer(m), {0, 1}, kCpp));
    EXPECT_EQ(m1.text, "// // x\n// y\n");
    EXPECT_EQ(run_edits(m1.text, toggle_line_comment(TextBuffer(m1.text), {0, 1}, kCpp)).text, m);
    // no space after marker also counts as commented
    EXPECT_EQ(run_edits("#x", toggle_line_comment(TextBuffer("#x"), {0, 0}, kPy)).text, "x");
    // blank-only range, empty buffer, unknown language
    EXPECT_FALSE(toggle_line_comment(TextBuffer("\n\n"), {0, 1}, kCpp).changed());
    EXPECT_FALSE(toggle_line_comment(TextBuffer(""), {0, 0}, kCpp).changed());
    EXPECT_FALSE(toggle_line_comment(TextBuffer("a"), {0, 0}, comment_style_for("nope")).changed());
    // CJK
    EXPECT_EQ(run_edits("中文", toggle_line_comment(TextBuffer("中文"), {0, 0}, kPy)).text, "# 中文");
    EXPECT_EQ(run_edits("  # 中文", toggle_line_comment(TextBuffer("  # 中文"), {0, 0}, kPy)).text, "  中文");
    // html falls back to a block comment per line
    auto h = run_edits("<p>x</p>\n<b/>", toggle_line_comment(TextBuffer("<p>x</p>\n<b/>"), {0, 1}, kHtml));
    EXPECT_EQ(h.text, "<!-- <p>x</p> -->\n<!-- <b/> -->");
    EXPECT_EQ(run_edits(h.text, toggle_line_comment(TextBuffer(h.text), {0, 1}, kHtml)).text,
              "<p>x</p>\n<b/>");
}

TEST(LineOps, SetAndRemoveLineComment) {
    EXPECT_EQ(run_edits("a\n// b", set_line_comment(TextBuffer("a\n// b"), {0, 1}, kCpp)).text,
              "// a\n// // b");
    EXPECT_EQ(run_edits("a\n// b\n  //c", remove_line_comment(TextBuffer("a\n// b\n  //c"), {0, 2}, kCpp)).text,
              "a\nb\n  c");
    EXPECT_FALSE(remove_line_comment(TextBuffer("a"), {0, 0}, kCpp).changed());
}

TEST(LineOps, BlockComment) {
    auto b = run_edits("hello world", block_comment(TextBuffer("hello world"), 6, 11, kCpp));
    EXPECT_EQ(b.text, "hello /* world */");
    EXPECT_EQ(b.selected(), "/* world */");
    auto back = run_edits(b.text, block_uncomment(TextBuffer(b.text), 6, 17, kCpp));
    EXPECT_EQ(back.text, "hello world");
    EXPECT_EQ(back.selected(), "world");
    auto e = run_edits("ab", block_comment(TextBuffer("ab"), 1, 1, kCpp));
    EXPECT_EQ(e.text, "a/*  */b");
    EXPECT_EQ(e.sel, Sel::caret(4));
    EXPECT_FALSE(block_uncomment(TextBuffer("plain"), 0, 5, kCpp).changed());
    EXPECT_FALSE(block_uncomment(TextBuffer("plain"), 2, 2, kCpp).changed());
    EXPECT_FALSE(block_comment(TextBuffer("x"), 0, 1, kPy).changed());
    // reversed range, selection surrounded by whitespace, CJK
    EXPECT_EQ(run_edits("中文x", block_comment(TextBuffer("中文x"), 2, 0, kCpp)).text, "/* 中文 */x");
    EXPECT_EQ(run_edits(" /* a */ ", block_uncomment(TextBuffer(" /* a */ "), 0, 9, kCpp)).text, " a ");
    EXPECT_EQ(run_edits("<!--中-->", block_uncomment(TextBuffer("<!--中-->"), 0, 8, kHtml)).text, "中");
    EXPECT_EQ(run_edits("/**/", block_uncomment(TextBuffer("/**/"), 0, 4, kCpp)).text, "");
    EXPECT_FALSE(block_uncomment(TextBuffer("/*/"), 0, 3, kCpp).changed());
}

TEST(LineOps, ColumnFillText) {
    const std::string t = "ab\nabcdef\n\nxyz";
    auto r = run_edits(t, column_fill_text(TextBuffer(t), {0, 3}, 4, "|"));
    EXPECT_EQ(r.text, "ab  |\nabcd|ef\n    |\nxyz |");
    EXPECT_EQ(r.sel.start(), 0U);
    // CJK width: column 2 is after 中
    EXPECT_EQ(run_edits("中文", column_fill_text(TextBuffer("中文"), {0, 0}, 2, "-")).text, "中-文");
    // inside a wide character: inserted after it
    EXPECT_EQ(run_edits("中文", column_fill_text(TextBuffer("中文"), {0, 0}, 1, "-")).text, "中-文");
    EXPECT_EQ(run_edits("a\tb", column_fill_text(TextBuffer("a\tb"), {0, 0}, 4, "-")).text, "a\t-b");
    EXPECT_EQ(run_edits("x", column_fill_text(TextBuffer("x"), {0, 0}, 0, ">")).text, ">x");
    EXPECT_EQ(run_edits("", column_fill_text(TextBuffer(""), {0, 0}, 3, "z")).text, "   z");
    EXPECT_FALSE(column_fill_text(TextBuffer("abc"), {0, 0}, 1, "").changed());
}

TEST(LineOps, ColumnFillNumbers) {
    const std::string t = "a\nb\nc\nd\n";
    NumberFill f;
    f.start = 8;
    EXPECT_EQ(run_edits(t, column_fill_numbers(TextBuffer(t), {0, 3}, 0, f)).text, "8a\n9b\n10c\n11d\n");
    f.pad = NumberPad::Zero;
    EXPECT_EQ(run_edits(t, column_fill_numbers(TextBuffer(t), {0, 3}, 0, f)).text, "08a\n09b\n10c\n11d\n");
    f.pad = NumberPad::Space;
    EXPECT_EQ(run_edits(t, column_fill_numbers(TextBuffer(t), {0, 3}, 1, f)).text, "a 8\nb 9\nc10\nd11\n");
    NumberFill rep;
    rep.start = 1;
    rep.repeat = 2;
    rep.step = 10;
    EXPECT_EQ(run_edits(t, column_fill_numbers(TextBuffer(t), {0, 3}, 0, rep)).text, "1a\n1b\n11c\n11d\n");
    NumberFill hex;
    hex.start = 250;
    hex.base = 16;
    hex.pad = NumberPad::Zero;
    EXPECT_EQ(run_edits("x\nx\nx\n", column_fill_numbers(TextBuffer("x\nx\nx\n"), {0, 2}, 0, hex)).text,
              "FAx\nFBx\nFCx\n");
    hex.uppercase = false;
    EXPECT_EQ(run_edits("x", column_fill_numbers(TextBuffer("x"), {0, 0}, 0, hex)).text, "fax");
    NumberFill bin;
    bin.start = 0;
    bin.base = 2;
    bin.pad = NumberPad::Zero;
    EXPECT_EQ(run_edits("\n\n\n\n", column_fill_numbers(TextBuffer("\n\n\n\n"), {0, 3}, 0, bin)).text,
              "00\n01\n10\n11\n");
    NumberFill oct;
    oct.start = 6;
    oct.base = 8;
    EXPECT_EQ(run_edits("\n\n\n", column_fill_numbers(TextBuffer("\n\n\n"), {0, 2}, 0, oct)).text,
              "6\n7\n10\n");
    NumberFill neg;
    neg.start = -1;
    neg.pad = NumberPad::Zero;
    EXPECT_EQ(run_edits("\n\n\n", column_fill_numbers(TextBuffer("\n\n\n"), {0, 2}, 0, neg)).text,
              "-1\n0\n1\n");
    NumberFill z;
    EXPECT_EQ(run_edits("中", column_fill_numbers(TextBuffer("中"), {0, 0}, 2, z)).text, "中0");
    NumberFill odd;
    odd.base = 7;
    odd.repeat = 0;
    odd.start = 12;
    EXPECT_EQ(run_edits("\n\n", column_fill_numbers(TextBuffer("\n\n"), {0, 1}, 0, odd)).text, "12\n13\n");
}

TEST(LineOps, CommentStyles) {
    for (const char* id :
         {"cpp", "c", "rust", "python", "powershell", "javascript", "typescript", "markdown", "json",
          "xml", "html", "css", "toml", "yaml", "shell", "sql", "java", "csharp", "go", "php",
          "ruby", "lua", "perl", "batch", "ini", "makefile", "cmake", "kotlin", "swift", "pascal",
          "vb", "lisp", "haskell", "latex", "fortran", "asm", "dart", "scala", "r", "tcl",
          "dockerfile", "properties", "registry", "inno", "objc"}) {
        EXPECT_FALSE(comment_style_for(id).empty()) << id;
    }
    EXPECT_TRUE(comment_style_for("diff").empty());
    EXPECT_TRUE(comment_style_for("nope").empty());
    EXPECT_TRUE(comment_style_for("").empty());
    EXPECT_EQ(comment_style_for("cpp").line, "//");
    EXPECT_EQ(comment_style_for("python").line, "#");
    EXPECT_EQ(comment_style_for("html").block_open, "<!--");
    EXPECT_EQ(comment_style_for("sql").line, "--");
    EXPECT_TRUE(comment_style_for("css").line.empty());
}

TEST(LineOps, LargeRangesAreLinear) {
    std::string t;
    for (int i = 0; i < 100000; ++i) {
        t += "line 中 " + std::to_string(i) + "\n";
    }
    const TextBuffer b(t);
    const auto t0 = std::chrono::steady_clock::now();
    EXPECT_TRUE(indent_lines(b, {0, 99999}, IndentUnit{}).changed());
    EXPECT_TRUE(toggle_line_comment(b, {0, 99999}, kCpp).changed());
    EXPECT_TRUE(join_lines(b, {0, 99999}).changed());
    EXPECT_TRUE(column_fill_numbers(b, {0, 99999}, 2, NumberFill{}).changed());
    EXPECT_TRUE(split_lines(b, {0, 99999}, 5).changed());
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now() - t0)
                        .count();
    EXPECT_LT(ms, 5000);
}
