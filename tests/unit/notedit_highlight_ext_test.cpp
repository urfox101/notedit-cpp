#include "notedit/highlight.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <random>
#include <set>
#include <string>
#include <vector>

namespace hl = notedit::highlight;
using hl::TokenKind;

namespace {

struct Tok {
    std::string text;
    TokenKind kind;
};

using Line = std::vector<Tok>;

std::vector<std::string> split(const std::string& text) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (true) {
        const auto nl = text.find('\n', start);
        if (nl == std::string::npos) {
            lines.push_back(text.substr(start));
            break;
        }
        lines.push_back(text.substr(start, nl - start));
        start = nl + 1;
    }
    return lines;
}

/// Tokenizes a multi-line text carrying LineState; returns tokens per line.
std::vector<Line> lex(const std::string& lang, const std::string& text,
                      hl::LineState* final_state = nullptr) {
    std::vector<Line> result;
    hl::LineState st;
    for (const auto& line : split(text)) {
        hl::LineState next;
        const auto toks = hl::tokenize_line(lang, line, st, &next);
        Line l;
        for (const auto& t : toks) {
            l.push_back(Tok{line.substr(t.start, t.length), t.kind});
        }
        result.push_back(std::move(l));
        st = next;
    }
    if (final_state != nullptr) {
        *final_state = st;
    }
    return result;
}

bool has(const Line& l, TokenKind k, const std::string& text) {
    return std::any_of(l.begin(), l.end(),
                       [&](const Tok& t) { return t.kind == k && t.text == text; });
}

bool has_kind(const Line& l, TokenKind k) {
    return std::any_of(l.begin(), l.end(), [&](const Tok& t) { return t.kind == k; });
}

bool covered_by(const Line& l, TokenKind k, const std::string& whole_line) {
    return l.size() == 1 && l[0].kind == k && l[0].text == whole_line;
}

} // namespace

// ------------------------------------------------------------------ registry

TEST(LanguageRegistry, EveryRequiredIdIsRegisteredWithDescription) {
    const char* ids[] = {"plain",  "asm",        "batch",      "c",       "cpp",    "csharp",
                         "cmake",  "css",        "dart",       "diff",    "dockerfile", "fortran",
                         "go",     "haskell",    "html",       "ini",     "inno",   "java",
                         "javascript", "json",   "kotlin",     "latex",   "lisp",   "lua",
                         "makefile", "markdown", "objc",       "pascal",  "perl",   "php",
                         "powershell", "properties", "python", "r",       "registry", "ruby",
                         "rust",   "scala",      "shell",      "sql",     "swift",  "tcl",
                         "toml",   "typescript", "vb",         "xml",     "yaml"};
    for (const char* id : ids) {
        const auto* li = hl::find_language(id);
        ASSERT_NE(li, nullptr) << id;
        EXPECT_EQ(li->id, id);
        EXPECT_FALSE(li->display_name.empty()) << id;
        EXPECT_FALSE(li->description.empty()) << id;
    }
    EXPECT_EQ(hl::languages().size(), std::size(ids));
    EXPECT_EQ(hl::find_language("no-such-language"), nullptr);
}

TEST(LanguageRegistry, PlainFirstThenSortedByDisplayName) {
    const auto& langs = hl::languages();
    ASSERT_GT(langs.size(), 10U);
    EXPECT_EQ(langs.front().id, "plain");
    EXPECT_EQ(langs.front().display_name, "Normal Text");
    for (std::size_t i = 2; i < langs.size(); ++i) {
        std::string a(langs[i - 1].display_name);
        std::string b(langs[i].display_name);
        for (auto& ch : a) {
            ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
        for (auto& ch : b) {
            ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
        EXPECT_LE(a, b);
    }
}

TEST(LanguageRegistry, DisplayNamesAndDescriptionsMatchNotepadPlusPlusStyle) {
    EXPECT_EQ(hl::find_language("cpp")->display_name, "C++");
    EXPECT_EQ(hl::find_language("cpp")->description, "C++ source file");
    EXPECT_EQ(hl::find_language("csharp")->display_name, "C#");
    EXPECT_EQ(hl::find_language("batch")->display_name, "Batch");
    EXPECT_EQ(hl::find_language("makefile")->display_name, "Makefile");
    EXPECT_EQ(hl::find_language("python")->description, "Python file");
    EXPECT_EQ(hl::find_language("plain")->description, "Normal text file");
    EXPECT_EQ(hl::find_language("xml")->description, "eXtensible Markup Language file");
}

TEST(LanguageRegistry, CommentDelimiters) {
    EXPECT_EQ(hl::find_language("cpp")->line_comment, "//");
    EXPECT_EQ(hl::find_language("cpp")->block_comment_open, "/*");
    EXPECT_EQ(hl::find_language("cpp")->block_comment_close, "*/");
    EXPECT_EQ(hl::find_language("python")->line_comment, "#");
    EXPECT_EQ(hl::find_language("html")->block_comment_open, "<!--");
    EXPECT_EQ(hl::find_language("html")->block_comment_close, "-->");
    EXPECT_EQ(hl::find_language("lua")->line_comment, "--");
    EXPECT_EQ(hl::find_language("lua")->block_comment_open, "--[[");
    EXPECT_EQ(hl::find_language("sql")->line_comment, "--");
    EXPECT_EQ(hl::find_language("haskell")->block_comment_open, "{-");
    EXPECT_EQ(hl::find_language("powershell")->block_comment_open, "<#");
    EXPECT_EQ(hl::find_language("vb")->line_comment, "'");
    EXPECT_EQ(hl::find_language("batch")->line_comment, "::");
    EXPECT_EQ(hl::find_language("ini")->line_comment, ";");
    EXPECT_TRUE(hl::find_language("json")->line_comment.empty());
    EXPECT_TRUE(hl::find_language("plain")->line_comment.empty());
    // Every declared block comment has both delimiters.
    for (const auto& li : hl::languages()) {
        EXPECT_EQ(li.block_comment_open.empty(), li.block_comment_close.empty()) << li.id;
    }
}

TEST(LanguageRegistry, AliasesResolve) {
    EXPECT_EQ(hl::find_language("cs")->id, "csharp");
    EXPECT_EQ(hl::find_language("js")->id, "javascript");
    EXPECT_EQ(hl::find_language("yml")->id, "yaml");
}

TEST(DetectLanguage, ExtensionsAndExactNames) {
    EXPECT_EQ(hl::detect_language("main.cpp"), "cpp");
    EXPECT_EQ(hl::detect_language("MAIN.CPP"), "cpp");
    EXPECT_EQ(hl::detect_language("a.h"), "c");
    EXPECT_EQ(hl::detect_language("Program.cs"), "csharp");
    EXPECT_EQ(hl::detect_language("run.bat"), "batch");
    EXPECT_EQ(hl::detect_language("x.rs"), "rust");
    EXPECT_EQ(hl::detect_language("index.html"), "html");
    EXPECT_EQ(hl::detect_language("data.xml"), "xml");
    EXPECT_EQ(hl::detect_language("a.csproj"), "xml");
    EXPECT_EQ(hl::detect_language("main.go"), "go");
    EXPECT_EQ(hl::detect_language("a.kt"), "kotlin");
    EXPECT_EQ(hl::detect_language("a.swift"), "swift");
    EXPECT_EQ(hl::detect_language("a.reg"), "registry");
    EXPECT_EQ(hl::detect_language("setup.iss"), "inno");
    EXPECT_EQ(hl::detect_language("paper.tex"), "latex");
    EXPECT_EQ(hl::detect_language("a.diff"), "diff");
    EXPECT_EQ(hl::detect_language("notes.txt"), "plain");
    EXPECT_EQ(hl::detect_language("noextension"), "plain");
    EXPECT_EQ(hl::detect_language("Makefile"), "makefile");
    EXPECT_EQ(hl::detect_language("makefile"), "makefile");
    EXPECT_EQ(hl::detect_language("GNUmakefile"), "makefile");
    EXPECT_EQ(hl::detect_language("CMakeLists.txt"), "cmake");
    EXPECT_EQ(hl::detect_language("sub/dir/CMakeLists.txt"), "cmake");
    EXPECT_EQ(hl::detect_language("C:\\proj\\Dockerfile"), "dockerfile");
    EXPECT_EQ(hl::detect_language("Dockerfile.dev"), "dockerfile");
    EXPECT_EQ(hl::detect_language(".gitignore"), "properties");
    EXPECT_EQ(hl::detect_language(".bashrc"), "shell");
    EXPECT_EQ(hl::detect_language(".zshrc"), "shell");
    EXPECT_EQ(hl::detect_language("Rakefile"), "ruby");
    EXPECT_EQ(hl::detect_language("cfg.ini"), "ini");
    EXPECT_EQ(hl::detect_language("app.toml"), "toml");
}

TEST(DetectLanguage, FromContent) {
    EXPECT_EQ(hl::detect_language_from_content("#!/usr/bin/env python3\nprint(1)"), "python");
    EXPECT_EQ(hl::detect_language_from_content("#!/bin/bash\necho"), "shell");
    EXPECT_EQ(hl::detect_language_from_content("#!/bin/sh\n"), "shell");
    EXPECT_EQ(hl::detect_language_from_content("#!/usr/bin/perl\n"), "perl");
    EXPECT_EQ(hl::detect_language_from_content("#!/usr/bin/env node\n"), "javascript");
    EXPECT_EQ(hl::detect_language_from_content("#!/usr/bin/env ruby\n"), "ruby");
    EXPECT_EQ(hl::detect_language_from_content("<?xml version=\"1.0\"?><a/>"), "xml");
    EXPECT_EQ(hl::detect_language_from_content("  \n<!DOCTYPE html><html>"), "html");
    EXPECT_EQ(hl::detect_language_from_content("<!doctype HTML>"), "html");
    EXPECT_EQ(hl::detect_language_from_content("\xEF\xBB\xBF<?xml version='1.0'?>"), "xml");
    EXPECT_EQ(hl::detect_language_from_content("<?php echo 1;"), "php");
    EXPECT_EQ(hl::detect_language_from_content("hello world"), "plain");
    EXPECT_EQ(hl::detect_language_from_content(""), "plain");
}

// ------------------------------------------------------------------ per language basics

struct LangCase {
    const char* lang;
    const char* keyword_line;   // contains `keyword`
    const char* keyword;
    const char* string_line;    // contains `str`
    const char* str;
    const char* comment_line;   // contains `comment`
    const char* comment;
    const char* number_line;
    const char* number;
};

class LangBasics : public ::testing::TestWithParam<LangCase> {};

TEST_P(LangBasics, KeywordStringCommentNumber) {
    const auto& c = GetParam();
    const auto kw = lex(c.lang, c.keyword_line)[0];
    EXPECT_TRUE(has(kw, TokenKind::Keyword, c.keyword)) << c.lang;
    const auto str = lex(c.lang, c.string_line)[0];
    EXPECT_TRUE(has(str, TokenKind::String, c.str)) << c.lang;
    const auto cm = lex(c.lang, c.comment_line)[0];
    EXPECT_TRUE(has(cm, TokenKind::Comment, c.comment)) << c.lang;
    const auto num = lex(c.lang, c.number_line)[0];
    EXPECT_TRUE(has(num, TokenKind::Number, c.number)) << c.lang;
}

INSTANTIATE_TEST_SUITE_P(
    AllCodeLanguages, LangBasics,
    ::testing::Values(
        LangCase{"c", "static int x;", "static", "char* s = \"hi\";", "\"hi\"", "x = 1; // note",
                 "// note", "int x = 0x1F;", "0x1F"},
        LangCase{"cpp", "class Foo {};", "class", "auto s = \"hi\";", "\"hi\"", "int a; /* c */",
                 "/* c */", "double d = 3.14;", "3.14"},
        LangCase{"csharp", "public class Foo {}", "public", "var s = \"hi\";", "\"hi\"",
                 "var a; // c", "// c", "var n = 42;", "42"},
        LangCase{"java", "public static void main", "static", "String s = \"hi\";", "\"hi\"",
                 "int a; // c", "// c", "int n = 42;", "42"},
        LangCase{"kotlin", "fun main() {}", "fun", "val s = \"hi\"", "\"hi\"", "val a // c", "// c",
                 "val n = 42", "42"},
        LangCase{"scala", "def main = 1", "def", "val s = \"hi\"", "\"hi\"", "val a // c", "// c",
                 "val n = 42", "42"},
        LangCase{"swift", "func main() {}", "func", "let s = \"hi\"", "\"hi\"", "let a // c",
                 "// c", "let n = 42", "42"},
        LangCase{"dart", "void main() async {}", "async", "var s = 'hi';", "'hi'", "var a; // c",
                 "// c", "var n = 42;", "42"},
        LangCase{"go", "func main() {}", "func", "s := \"hi\"", "\"hi\"", "a := 1 // c", "// c",
                 "n := 42", "42"},
        LangCase{"rust", "fn main() {}", "fn", "let s = \"hi\";", "\"hi\"", "let a = 1; // c",
                 "// c", "let n = 42u32;", "42u32"},
        LangCase{"javascript", "function f() {}", "function", "let s = 'hi';", "'hi'",
                 "let a; // c", "// c", "let n = 1.5e3;", "1.5e3"},
        LangCase{"typescript", "interface Foo {}", "interface", "let s = \"hi\";", "\"hi\"",
                 "let a; // c", "// c", "let n = 42;", "42"},
        LangCase{"php", "function foo() {}", "function", "$s = \"hi\";", "\"hi\"", "$a = 1; // c",
                 "// c", "$n = 42;", "42"},
        LangCase{"python", "def f(): pass", "def", "s = 'hi'", "'hi'", "x = 1  # c", "# c",
                 "n = 42", "42"},
        LangCase{"ruby", "def foo; end", "def", "s = \"hi\"", "\"hi\"", "x = 1 # c", "# c",
                 "n = 42", "42"},
        LangCase{"perl", "my $x = 1;", "my", "my $s = \"hi\";", "\"hi\"", "my $a; # c", "# c",
                 "my $n = 42;", "42"},
        LangCase{"lua", "local x = 1", "local", "x = \"hi\"", "\"hi\"", "x = 1 -- c", "-- c",
                 "x = 42", "42"},
        LangCase{"tcl", "proc foo {} {}", "proc", "set s \"hi\"", "\"hi\"", "set a 1 # c", "# c",
                 "set n 42", "42"},
        LangCase{"r", "f <- function(x) x", "function", "s <- \"hi\"", "\"hi\"", "x <- 1 # c",
                 "# c", "n <- 42", "42"},
        LangCase{"shell", "if true; then", "if", "echo \"hi\"", "\"hi\"", "ls # c", "# c",
                 "x=42", "42"},
        LangCase{"powershell", "function Foo {}", "function", "$s = \"hi\"", "\"hi\"",
                 "$a = 1 # c", "# c", "$n = 42", "42"},
        LangCase{"batch", "if exist a goto b", "goto", "echo \"hi\"", "\"hi\"", "REM comment here",
                 "REM comment here", "set /a n=42", "42"},
        LangCase{"sql", "SELECT a FROM t", "SELECT", "SELECT 'hi'", "'hi'", "SELECT 1 -- c",
                 "-- c", "SELECT 42", "42"},
        LangCase{"pascal", "begin end", "begin", "s := 'hi';", "'hi'", "x := 1; // c", "// c",
                 "n := 42;", "42"},
        LangCase{"inno", "procedure Foo;", "procedure", "x := 'hi';", "'hi'", "x := 1; // c",
                 "// c", "n := 42;", "42"},
        LangCase{"vb", "Dim x As Integer", "Dim", "x = \"hi\"", "\"hi\"", "x = 1 ' c", "' c",
                 "x = 42", "42"},
        LangCase{"fortran", "implicit none", "implicit", "print *, 'hi'", "'hi'", "x = 1 ! c", "! c",
                 "x = 42", "42"},
        LangCase{"asm", "mov eax, 1", "mov", "db \"hi\", 0", "\"hi\"", "ret ; c", "; c",
                 "mov eax, 42", "42"},
        LangCase{"haskell", "module Main where", "module", "s = \"hi\"", "\"hi\"", "x = 1 -- c",
                 "-- c", "n = 42", "42"},
        LangCase{"lisp", "(defun foo ())", "defun", "(print \"hi\")", "\"hi\"", "(a) ; c", "; c",
                 "(+ 1 42)", "42"},
        LangCase{"objc", "@interface Foo", "@interface", "NSString* s = @\"hi\";", "\"hi\"",
                 "int a; // c", "// c", "int n = 42;", "42"},
        LangCase{"cmake", "if(X)", "if", "set(A \"hi\")", "\"hi\"", "set(A 1) # c", "# c",
                 "set(A 42)", "42"},
        LangCase{"makefile", "ifeq ($(A),b)", "ifeq", "A = \"hi\"", "\"hi\"", "all: # c", "# c",
                 "A = 42", "42"},
        LangCase{"dockerfile", "FROM ubuntu", "FROM", "ENV A=\"hi\"", "\"hi\"", "RUN x # c", "# c",
                 "EXPOSE 8080", "8080"},
        LangCase{"css", "a { color: red; }", "color", "a { content: \"hi\"; }", "\"hi\"",
                 "a {} /* c */", "/* c */", "a { margin: 10px; }", "10px"},
        LangCase{"json", "{\"a\": true}", "true", "{\"a\": \"hi\"}", "\"hi\"", "{} // c", "// c",
                 "{\"a\": 42}", "42"},
        LangCase{"yaml", "a: true", "true", "a: \"hi\"", "\"hi\"", "a: 1 # c", "# c", "a: 42",
                 "42"},
        LangCase{"toml", "a = true", "true", "a = \"hi\"", "\"hi\"", "a = 1 # c", "# c",
                 "a = 42", "42"}));

TEST(Lexical, Latex) {
    const auto l = lex("latex", "\\begin{document} $x$ text % c\n\\section{A} \\% 50");
    EXPECT_TRUE(has(l[0], TokenKind::Keyword, "\\begin"));
    EXPECT_TRUE(has(l[0], TokenKind::Type, "document"));
    EXPECT_TRUE(has(l[0], TokenKind::Number, "$x$"));
    EXPECT_TRUE(has(l[0], TokenKind::Comment, "% c"));
    EXPECT_TRUE(has(l[1], TokenKind::Keyword, "\\section"));
    EXPECT_FALSE(has_kind(l[1], TokenKind::Comment));
}

TEST(Tokenizer, HtmlXmlMarkdownDiffIniBasics) {
    const auto h = lex("html", "<div class=\"a\">&amp;</div>")[0];
    EXPECT_TRUE(has(h, TokenKind::Tag, "<div"));
    EXPECT_TRUE(has(h, TokenKind::Attribute, "class"));
    EXPECT_TRUE(has(h, TokenKind::String, "\"a\""));
    EXPECT_TRUE(has(h, TokenKind::Escape, "&amp;"));
    EXPECT_TRUE(has(h, TokenKind::Tag, "</div"));
    const auto x = lex("xml", "<?xml version=\"1.0\"?>")[0];
    EXPECT_TRUE(has_kind(x, TokenKind::Preprocessor));
    const auto xc = lex("xml", "<a><!-- c --></a>")[0];
    EXPECT_TRUE(has(xc, TokenKind::Comment, "<!-- c -->"));

    const auto m = lex("markdown", "# Title\n- item with `code` and **bold** [l](u)");
    EXPECT_TRUE(covered_by(m[0], TokenKind::Heading, "# Title"));
    EXPECT_TRUE(has(m[1], TokenKind::String, "`code`"));
    EXPECT_TRUE(has(m[1], TokenKind::Emphasis, "**bold**"));
    EXPECT_TRUE(has(m[1], TokenKind::Link, "[l](u)"));

    const auto d = lex("diff", "--- a/x\n+++ b/x\n@@ -1 +1 @@\n-old\n+new\n ctx");
    EXPECT_EQ(d[0][0].kind, TokenKind::Heading);
    EXPECT_EQ(d[2][0].kind, TokenKind::Preprocessor);
    EXPECT_EQ(d[3][0].kind, TokenKind::Deleted);
    EXPECT_EQ(d[4][0].kind, TokenKind::Inserted);
    EXPECT_TRUE(d[5].empty());

    const auto i = lex("ini", "[sec]\n; note\nkey=42\nname = \"v\"");
    EXPECT_EQ(i[0][0].kind, TokenKind::Heading);
    EXPECT_EQ(i[1][0].kind, TokenKind::Comment);
    EXPECT_TRUE(has(i[2], TokenKind::Attribute, "key"));
    EXPECT_TRUE(has(i[2], TokenKind::Number, "42"));
    EXPECT_TRUE(has(i[3], TokenKind::String, "\"v\""));

    const auto r = lex("registry", "[HKEY_LOCAL_MACHINE\\X]\n\"a\"=\"b\"\n\"n\"=dword:00000001");
    EXPECT_EQ(r[0][0].kind, TokenKind::Heading);
    EXPECT_TRUE(has(r[1], TokenKind::Attribute, "\"a\""));
    EXPECT_TRUE(has(r[2], TokenKind::Number, "dword:00000001"));

    const auto p = lex("properties", "# c\na.b=c");
    EXPECT_EQ(p[0][0].kind, TokenKind::Comment);
    EXPECT_TRUE(has(p[1], TokenKind::Attribute, "a.b"));
}

TEST(Tokenizer, FunctionNamesAndOperators) {
    const auto l = lex("rust", "pub fn add(a: i32) -> i32 { a + 1 }")[0];
    EXPECT_TRUE(has(l, TokenKind::Function, "add"));
    EXPECT_TRUE(has(l, TokenKind::Type, "i32"));
    const auto c = lex("cpp", "class Foo : public Bar {};")[0];
    EXPECT_TRUE(has(c, TokenKind::Type, "Foo"));
    EXPECT_TRUE(has_kind(c, TokenKind::Operator));
}

TEST(Tokenizer, StatelessOverloadMatchesDefaultState) {
    const auto a = hl::tokenize_line("cpp", "int x = 5; // hi");
    hl::LineState out;
    const auto b = hl::tokenize_line("cpp", "int x = 5; // hi", hl::LineState{}, &out);
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        EXPECT_EQ(a[i].start, b[i].start);
        EXPECT_EQ(a[i].length, b[i].length);
        EXPECT_EQ(a[i].kind, b[i].kind);
    }
    EXPECT_TRUE(out.is_default());
    EXPECT_TRUE(hl::tokenize_line("plain", "int x").empty());
    EXPECT_TRUE(hl::tokenize_line("no-such", "int x").empty());
}

TEST(Tokenizer, LineStateIsSmallTriviallyCopyableAndComparable) {
    static_assert(std::is_trivially_copyable_v<hl::LineState>);
    static_assert(sizeof(hl::LineState) <= 16);
    EXPECT_EQ(hl::LineState{}, hl::LineState{});
    hl::LineState s;
    hl::tokenize_line("cpp", "/* open", hl::LineState{}, &s);
    EXPECT_FALSE(s.is_default());
    EXPECT_NE(s, hl::LineState{});
}

// ------------------------------------------------------------------ multi-line state

TEST(MultiLine, CBlockComment) {
    hl::LineState fin;
    const auto l = lex("cpp", "int a; /* start\nmiddle int\nend */ int b;", &fin);
    EXPECT_TRUE(has(l[0], TokenKind::Comment, "/* start"));
    EXPECT_TRUE(covered_by(l[1], TokenKind::Comment, "middle int"));
    EXPECT_TRUE(has(l[2], TokenKind::Comment, "end */"));
    EXPECT_TRUE(has(l[2], TokenKind::Type, "int"));
    EXPECT_TRUE(fin.is_default());
}

TEST(MultiLine, UnterminatedCommentKeepsState) {
    hl::LineState fin;
    lex("c", "/* never closed\nstill open", &fin);
    EXPECT_FALSE(fin.is_default());
}

TEST(MultiLine, NestedComments) {
    const auto rust = lex("rust", "/* a /* b */ still\nin */ fn x");
    EXPECT_TRUE(covered_by(rust[0], TokenKind::Comment, "/* a /* b */ still"));
    EXPECT_TRUE(has(rust[1], TokenKind::Comment, "in */"));
    EXPECT_TRUE(has(rust[1], TokenKind::Keyword, "fn"));
    const auto hs = lex("haskell", "{- a {- b -}\nc -} let x");
    EXPECT_TRUE(covered_by(hs[0], TokenKind::Comment, "{- a {- b -}"));
    EXPECT_TRUE(has(hs[1], TokenKind::Keyword, "let"));
    // C comments do not nest.
    const auto c = lex("c", "/* a /* b */ int\n");
    EXPECT_TRUE(has(c[0], TokenKind::Type, "int"));
}

TEST(MultiLine, OtherBlockComments) {
    const auto lua = lex("lua", "--[[ a\nb ]] local x --[==[ c\n]] ]==] y");
    EXPECT_TRUE(has(lua[0], TokenKind::Comment, "--[[ a"));
    EXPECT_TRUE(has(lua[1], TokenKind::Comment, "b ]]"));
    EXPECT_TRUE(has(lua[1], TokenKind::Keyword, "local"));
    EXPECT_TRUE(covered_by(lua[2], TokenKind::Comment, "]] ]==]") ||
                has(lua[2], TokenKind::Comment, "]] ]==]"));
    const auto pas = lex("pascal", "{ a\nb } begin (* c\nd *) end");
    EXPECT_TRUE(has(pas[0], TokenKind::Comment, "{ a"));
    EXPECT_TRUE(has(pas[1], TokenKind::Comment, "b }"));
    EXPECT_TRUE(has(pas[1], TokenKind::Keyword, "begin"));
    EXPECT_TRUE(has(pas[2], TokenKind::Keyword, "end"));
    const auto ps = lex("powershell", "<# doc\nmore #> $x");
    EXPECT_TRUE(has(ps[1], TokenKind::Comment, "more #>"));
    EXPECT_TRUE(has(ps[1], TokenKind::Variable, "$x"));
    const auto html = lex("html", "<!-- a\nb --><p>");
    EXPECT_TRUE(covered_by(html[0], TokenKind::Comment, "<!-- a"));
    EXPECT_TRUE(has(html[1], TokenKind::Comment, "b -->"));
    EXPECT_TRUE(has(html[1], TokenKind::Tag, "<p"));
    const auto rb = lex("ruby", "=begin\nnot code\n=end\ndef x");
    EXPECT_TRUE(covered_by(rb[1], TokenKind::Comment, "not code"));
    EXPECT_TRUE(has(rb[3], TokenKind::Keyword, "def"));
    const auto pl = lex("perl", "=pod\ntext\n=cut\nmy $x;");
    EXPECT_TRUE(covered_by(pl[1], TokenKind::Comment, "text"));
    EXPECT_TRUE(has(pl[3], TokenKind::Keyword, "my"));
    const auto cm = lex("cmake", "#[[ a\nb ]] set(x)");
    EXPECT_TRUE(has(cm[1], TokenKind::Comment, "b ]]"));
    EXPECT_TRUE(has(cm[1], TokenKind::Keyword, "set"));
    const auto lisp = lex("lisp", "#| a\nb |# (defun x)");
    EXPECT_TRUE(has(lisp[1], TokenKind::Comment, "b |#"));
    const auto xml = lex("xml", "<![CDATA[ a\nb ]]><x/>");
    EXPECT_TRUE(has(xml[1], TokenKind::String, "b ]]>"));
    EXPECT_TRUE(has(xml[1], TokenKind::Tag, "<x"));
    const auto css = lex("css", "/* a\nb */ a {}");
    EXPECT_TRUE(has(css[1], TokenKind::Comment, "b */"));
}

TEST(MultiLine, PythonTripleQuotes) {
    hl::LineState fin;
    const auto l = lex("python", "x = \"\"\"doc\nmore def\n\"\"\" + 'a'\ny = '''\nz\n'''", &fin);
    EXPECT_TRUE(has(l[0], TokenKind::String, "\"\"\"doc"));
    EXPECT_TRUE(covered_by(l[1], TokenKind::String, "more def"));
    EXPECT_TRUE(has(l[2], TokenKind::String, "\"\"\""));
    EXPECT_TRUE(has(l[2], TokenKind::String, "'a'"));
    EXPECT_TRUE(covered_by(l[4], TokenKind::String, "z"));
    EXPECT_TRUE(fin.is_default());
    const auto one = lex("python", "s = \"\"\"one line\"\"\" + 1");
    EXPECT_TRUE(has(one[0], TokenKind::String, "\"\"\"one line\"\"\""));
    EXPECT_TRUE(has(one[0], TokenKind::Number, "1"));
}

TEST(MultiLine, JsTemplateLiteral) {
    const auto l = lex("javascript", "const a = `x ${1}\nline // not comment\n` + 1; // c");
    EXPECT_TRUE(has(l[0], TokenKind::String, "`x ${1}"));
    EXPECT_TRUE(covered_by(l[1], TokenKind::String, "line // not comment"));
    EXPECT_TRUE(has(l[2], TokenKind::String, "`"));
    EXPECT_TRUE(has(l[2], TokenKind::Comment, "// c"));
    const auto ts = lex("typescript", "let s = `a\nb`;");
    EXPECT_TRUE(has(ts[1], TokenKind::String, "b`"));
}

TEST(MultiLine, CppRawString) {
    const auto l = lex("cpp", "auto s = R\"x(line1\nint )\" not end\n)x\"; int y;");
    EXPECT_TRUE(has(l[0], TokenKind::String, "R\"x(line1"));
    EXPECT_TRUE(covered_by(l[1], TokenKind::String, "int )\" not end"));
    EXPECT_TRUE(has(l[2], TokenKind::String, ")x\""));
    EXPECT_TRUE(has(l[2], TokenKind::Type, "int"));
    const auto s = lex("cpp", "auto s = R\"(a)\"; int y;");
    EXPECT_TRUE(has(s[0], TokenKind::String, "R\"(a)\""));
    EXPECT_TRUE(has(s[0], TokenKind::Type, "int"));
}

TEST(MultiLine, RustRawString) {
    const auto l = lex("rust", "let s = r#\"a \"quoted\"\nstill\"#; fn");
    EXPECT_TRUE(has(l[0], TokenKind::String, "r#\"a \"quoted\""));
    EXPECT_TRUE(has(l[1], TokenKind::String, "still\"#"));
    EXPECT_TRUE(has(l[1], TokenKind::Keyword, "fn"));
    const auto r = lex("rust", "let c = 'a'; let l: &'static str; let e = '\\n';");
    EXPECT_TRUE(has(r[0], TokenKind::String, "'a'"));
    EXPECT_TRUE(has(r[0], TokenKind::Type, "'static"));
    EXPECT_TRUE(has(r[0], TokenKind::String, "'\\n'"));
}

TEST(MultiLine, GoKotlinCsharpStrings) {
    const auto go = lex("go", "s := `a\nb // c\n` + x // d");
    EXPECT_TRUE(covered_by(go[1], TokenKind::String, "b // c"));
    EXPECT_TRUE(has(go[2], TokenKind::Comment, "// d"));
    const auto kt = lex("kotlin", "val s = \"\"\"a\nb\n\"\"\"; fun");
    EXPECT_TRUE(covered_by(kt[1], TokenKind::String, "b"));
    EXPECT_TRUE(has(kt[2], TokenKind::Keyword, "fun"));
    const auto cs = lex("csharp", "var s = @\"a \"\"q\"\"\nb\" + 1;");
    EXPECT_TRUE(has(cs[0], TokenKind::String, "@\"a \"\"q\"\""));
    EXPECT_TRUE(has(cs[1], TokenKind::String, "b\""));
    EXPECT_TRUE(has(cs[1], TokenKind::Number, "1"));
    const auto cp = lex("csharp", "var s = $@\"x\ny\"; int");
    EXPECT_TRUE(has(cp[1], TokenKind::String, "y\""));
    const auto cmake = lex("cmake", "message(\"a\nb\") # c");
    EXPECT_TRUE(has(cmake[1], TokenKind::String, "b\""));
    EXPECT_TRUE(has(cmake[1], TokenKind::Comment, "# c"));
    const auto lua = lex("lua", "x = [[a\nb]] .. y");
    EXPECT_TRUE(has(lua[1], TokenKind::String, "b]]"));
    const auto ps = lex("powershell", "$s = @\"\ntext\n\"@\nfunction");
    EXPECT_TRUE(covered_by(ps[1], TokenKind::String, "text"));
    EXPECT_TRUE(has(ps[3], TokenKind::Keyword, "function"));
}

TEST(MultiLine, Heredocs) {
    const auto sh = lex("shell", "cat <<EOF\nif $x # not code\nEOF\nif true");
    EXPECT_TRUE(has(sh[0], TokenKind::Keyword, "cat") == false);
    EXPECT_TRUE(covered_by(sh[1], TokenKind::String, "if $x # not code"));
    EXPECT_TRUE(covered_by(sh[2], TokenKind::String, "EOF"));
    EXPECT_TRUE(has(sh[3], TokenKind::Keyword, "if"));
    const auto q = lex("shell", "cat <<-'END'\n\ttext\n\tEND\nfi");
    EXPECT_TRUE(has(q[3], TokenKind::Keyword, "fi"));
    const auto rb = lex("ruby", "x = <<~TXT\n  def\n  TXT\ndef y");
    EXPECT_TRUE(covered_by(rb[1], TokenKind::String, "  def"));
    EXPECT_TRUE(has(rb[3], TokenKind::Keyword, "def"));
    const auto shift = lex("shell", "echo $((1<<n))\nif");
    EXPECT_TRUE(has(shift[1], TokenKind::Keyword, "if"));
}

TEST(MultiLine, PreprocessorContinuation) {
    const auto l = lex("cpp", "#define X \\\n  int a \\\n  b\nint c;");
    EXPECT_TRUE(covered_by(l[1], TokenKind::Preprocessor, "  int a \\"));
    EXPECT_TRUE(covered_by(l[2], TokenKind::Preprocessor, "  b"));
    EXPECT_TRUE(has(l[3], TokenKind::Type, "int"));
}

TEST(MultiLine, MarkdownFencedCodeBlock) {
    hl::LineState fin;
    const auto l = lex("markdown", "text\n```cpp\n# not a heading\nint x;\n```\n# H", &fin);
    EXPECT_TRUE(covered_by(l[1], TokenKind::String, "```cpp"));
    EXPECT_TRUE(covered_by(l[2], TokenKind::String, "# not a heading"));
    EXPECT_TRUE(covered_by(l[3], TokenKind::String, "int x;"));
    EXPECT_TRUE(covered_by(l[4], TokenKind::String, "```"));
    EXPECT_TRUE(covered_by(l[5], TokenKind::Heading, "# H"));
    EXPECT_TRUE(fin.is_default());
    const auto t = lex("markdown", "~~~\ncode\n~~~");
    EXPECT_TRUE(covered_by(t[1], TokenKind::String, "code"));
    // A longer closing fence is accepted, a shorter one is not.
    const auto longf = lex("markdown", "````\n```\nx\n````\n# H");
    EXPECT_TRUE(covered_by(longf[1], TokenKind::String, "```"));
    EXPECT_TRUE(covered_by(longf[4], TokenKind::Heading, "# H"));
}

TEST(MultiLine, HtmlEmbeddedScriptAndStyle) {
    const auto l = lex("html",
                       "<script>\nvar a = 'x'; // c\n/* multi\nline */ if (a) {}\n</script>\n"
                       "<style>\na { color: red; }\n</style>\n<p>if</p>");
    EXPECT_TRUE(has(l[0], TokenKind::Tag, "<script"));
    EXPECT_TRUE(has(l[1], TokenKind::Keyword, "var"));
    EXPECT_TRUE(has(l[1], TokenKind::String, "'x'"));
    EXPECT_TRUE(has(l[1], TokenKind::Comment, "// c"));
    EXPECT_TRUE(has(l[2], TokenKind::Comment, "/* multi"));
    EXPECT_TRUE(has(l[3], TokenKind::Comment, "line */"));
    EXPECT_TRUE(has(l[3], TokenKind::Keyword, "if"));
    EXPECT_TRUE(has(l[4], TokenKind::Tag, "</script"));
    EXPECT_TRUE(has(l[6], TokenKind::Keyword, "color"));
    EXPECT_TRUE(has(l[7], TokenKind::Tag, "</style"));
    EXPECT_EQ(l[8].size(), 4U);
    EXPECT_FALSE(has_kind(l[8], TokenKind::Keyword)); // `if` is plain text in markup
    const auto inl = lex("html", "<script>var x = 1;</script><b>var</b>");
    EXPECT_TRUE(has(inl[0], TokenKind::Keyword, "var"));
    EXPECT_TRUE(has(inl[0], TokenKind::Tag, "<b"));
    EXPECT_EQ(std::count_if(inl[0].begin(), inl[0].end(),
                            [](const Tok& t) { return t.kind == TokenKind::Keyword; }),
              1);
    hl::LineState fin;
    lex("html", "<script>\nvar", &fin);
    EXPECT_FALSE(fin.is_default());
    lex("html", "<script>\nvar\n</script>", &fin);
    EXPECT_TRUE(fin.is_default());
}

TEST(MultiLine, HtmlTagSpanningLines) {
    const auto l = lex("html", "<a href=\"x\"\n   title='t\nu'>text</a>");
    EXPECT_TRUE(has(l[0], TokenKind::Tag, "<a"));
    EXPECT_TRUE(has(l[1], TokenKind::Attribute, "title"));
    EXPECT_TRUE(has(l[2], TokenKind::String, "u'"));
    EXPECT_TRUE(has(l[2], TokenKind::Tag, ">"));
    EXPECT_TRUE(has(l[2], TokenKind::Tag, "</a"));
}

TEST(MultiLine, YamlBlockScalar) {
    const auto l = lex("yaml", "a: |\n  text: not key\n  more\nb: 1");
    EXPECT_TRUE(covered_by(l[1], TokenKind::String, "text: not key"));
    EXPECT_TRUE(has(l[3], TokenKind::Attribute, "b"));
}

TEST(MultiLine, StateIsResumableFromCachedLine) {
    // Re-lexing from an arbitrary line with the cached state gives identical tokens.
    const std::string text = "a\n/* x\ny */ int z;\n\"s\" // c\nint w;";
    const auto lines = split(text);
    std::vector<hl::LineState> states(lines.size() + 1);
    std::vector<std::vector<hl::Token>> full;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        full.push_back(hl::tokenize_line("cpp", lines[i], states[i], &states[i + 1]));
    }
    for (std::size_t from = 0; from < lines.size(); ++from) {
        hl::LineState st = states[from];
        for (std::size_t i = from; i < lines.size(); ++i) {
            hl::LineState next;
            const auto t = hl::tokenize_line("cpp", lines[i], st, &next);
            ASSERT_EQ(t.size(), full[i].size());
            EXPECT_EQ(next, states[i + 1]);
            st = next;
        }
    }
}

// ------------------------------------------------------------------ misc lexical rules

TEST(Lexical, CssSelectorsAndProperties) {
    const auto l = lex("css", ".cls { color: #fff; margin: 0 auto !important; }\n@media (x) {}");
    EXPECT_TRUE(has(l[0], TokenKind::Type, ".cls"));
    EXPECT_TRUE(has(l[0], TokenKind::Keyword, "color"));
    EXPECT_TRUE(has(l[0], TokenKind::Number, "#fff"));
    EXPECT_TRUE(has(l[1], TokenKind::Preprocessor, "@media"));
}

TEST(Lexical, JsRegexVersusDivision) {
    const auto l = lex("javascript", "x = a / b / c; y = /ab+c/gi.test(s);");
    EXPECT_FALSE(has_kind(l[0], TokenKind::Regex) && has(l[0], TokenKind::Regex, "/ b /"));
    EXPECT_TRUE(has(l[0], TokenKind::Regex, "/ab+c/gi"));
}

TEST(Lexical, ShellAndPowershellVariables) {
    const auto sh = lex("shell", "echo $HOME ${X} $1");
    EXPECT_TRUE(has(sh[0], TokenKind::Variable, "$HOME"));
    EXPECT_TRUE(has(sh[0], TokenKind::Variable, "${X}"));
    EXPECT_TRUE(has(sh[0], TokenKind::Variable, "$1"));
    const auto ps = lex("powershell", "Get-ChildItem -Path $env:TEMP");
    EXPECT_TRUE(has(ps[0], TokenKind::Function, "Get-ChildItem"));
    EXPECT_TRUE(has(ps[0], TokenKind::Variable, "$env:TEMP"));
}

TEST(Lexical, ShebangAndAnnotations) {
    EXPECT_TRUE(covered_by(lex("python", "#!/usr/bin/env python")[0], TokenKind::Preprocessor,
                           "#!/usr/bin/env python"));
    EXPECT_TRUE(has(lex("python", "@decorator\ndef f(): pass")[0], TokenKind::Preprocessor,
                    "@decorator"));
    EXPECT_TRUE(has(lex("java", "@Override public")[0], TokenKind::Preprocessor, "@Override"));
    EXPECT_TRUE(has(lex("rust", "#[derive(Debug)]")[0], TokenKind::Preprocessor, "#[derive(Debug)]"));
}

TEST(Lexical, BatchLabelsAndVariables) {
    const auto l = lex("batch", ":label\n:: comment\n@echo %1 %VAR% %%i\nrem x");
    EXPECT_TRUE(covered_by(l[0], TokenKind::Preprocessor, ":label"));
    EXPECT_TRUE(covered_by(l[1], TokenKind::Comment, ":: comment"));
    EXPECT_TRUE(has(l[2], TokenKind::Variable, "%VAR%"));
    EXPECT_TRUE(has(l[2], TokenKind::Variable, "%%i"));
    EXPECT_TRUE(covered_by(l[3], TokenKind::Comment, "rem x"));
}

TEST(Lexical, MakefileTargetsAndVariables) {
    const auto l = lex("makefile", "CC = gcc\nall: main.o\n\t$(CC) -c $@");
    EXPECT_TRUE(has(l[0], TokenKind::Variable, "CC"));
    EXPECT_TRUE(has(l[1], TokenKind::Function, "all"));
    EXPECT_TRUE(has(l[2], TokenKind::Variable, "$(CC)"));
    EXPECT_TRUE(has(l[2], TokenKind::Variable, "$@"));
}

TEST(Lexical, Utf8IdentifiersAndStrings) {
    const auto l = lex("python", "名前 = \"日本語\"  # コメント");
    EXPECT_TRUE(has(l[0], TokenKind::String, "\"日本語\""));
    EXPECT_TRUE(has(l[0], TokenKind::Comment, "# コメント"));
}

// ------------------------------------------------------------------ palettes

TEST(Palettes, NotepadPlusPlusPalettesAreDistinctAndReadable) {
    const auto light = hl::notepadpp_default_palette();
    const auto dark = hl::notepadpp_dark_palette();
    EXPECT_EQ(light.background.r, 0xFF);
    EXPECT_EQ(light.plain.r, 0x00);
    EXPECT_EQ(light.keyword.b, 0xFF);
    EXPECT_TRUE(light.extended);
    EXPECT_TRUE(dark.extended);
    EXPECT_LT(dark.background.r, 0x40);
    for (const auto* p : {&light, &dark}) {
        EXPECT_GE(hl::contrast_ratio(p->plain, p->background), 7.0);
        EXPECT_GE(hl::contrast_ratio(p->keyword, p->background), 4.5);
        EXPECT_GE(hl::contrast_ratio(p->type, p->background), 3.0);
        EXPECT_GE(hl::contrast_ratio(p->string_lit, p->background), 4.5);
        EXPECT_GE(hl::contrast_ratio(p->comment, p->background), 3.0);
        EXPECT_GE(hl::contrast_ratio(p->number, p->background), 3.0);
        EXPECT_GE(hl::contrast_ratio(p->preprocessor, p->background), 3.0);
        EXPECT_GE(hl::contrast_ratio(p->op, p->background), 4.5);
    }
    // Existing palettes are not "extended".
    EXPECT_FALSE(hl::github_light_palette().extended);
    EXPECT_FALSE(hl::one_dark_palette().extended);
}

TEST(Palettes, StyleForFallbackAndBold) {
    const auto gh = hl::github_light_palette();
    const auto s = hl::style_for(gh, TokenKind::Tag);
    EXPECT_EQ(s.color.r, gh.keyword.r);
    EXPECT_FALSE(s.bold);
    EXPECT_EQ(hl::style_for(gh, TokenKind::Attribute).color.r, gh.type.r);
    EXPECT_EQ(hl::style_for(gh, TokenKind::Regex).color.r, gh.string_lit.r);
    EXPECT_EQ(hl::style_for(gh, TokenKind::Plain).color.r, gh.plain.r);

    const auto np = hl::notepadpp_default_palette();
    const auto kw = hl::style_for(np, TokenKind::Keyword, hl::ThemeId::NotepadPlusPlus);
    EXPECT_TRUE(kw.bold);
    EXPECT_EQ(kw.color.b, 0xFF);
    EXPECT_TRUE(hl::style_for(np, TokenKind::Operator, hl::ThemeId::NotepadPlusPlus).bold);
    EXPECT_FALSE(hl::style_for(np, TokenKind::Comment, hl::ThemeId::NotepadPlusPlus).bold);
    EXPECT_TRUE(hl::style_for(np, TokenKind::Emphasis, hl::ThemeId::NotepadPlusPlus).italic);
    EXPECT_FALSE(hl::style_for(np, TokenKind::Keyword).bold);
}

// ------------------------------------------------------------------ invariants / fuzz

namespace {

void check_invariants(const std::vector<hl::Token>& toks, std::size_t len, const std::string& lang,
                      const std::string& line) {
    std::size_t prev_end = 0;
    for (const auto& t : toks) {
        ASSERT_GT(t.length, 0U) << lang << ": " << line;
        ASSERT_GE(t.start, prev_end) << lang << ": " << line;
        ASSERT_LE(t.start + t.length, len) << lang << ": " << line;
        prev_end = t.start + t.length;
    }
}

std::vector<std::string> all_lang_ids() {
    std::vector<std::string> ids;
    for (const auto& li : hl::languages()) {
        ids.emplace_back(li.id);
    }
    return ids;
}

} // namespace

TEST(Fuzz, TokenInvariantsOverAllLanguages) {
    std::mt19937 rng(12345);
    const std::string alphabet =
        "abcxyzRrSELECTfunction if{}()[]<>/*-+=\"'`\\#$@%&|!?:;,.~^_ \t0123456789eE\n\r";
    const std::vector<std::string> utf8 = {"日本語", "é", "😀", "Ω", "\xE2\x82\xAC"};
    for (const auto& lang : all_lang_ids()) {
        hl::LineState st;
        for (int iter = 0; iter < 400; ++iter) {
            std::string line;
            const int len = static_cast<int>(rng() % 70);
            for (int i = 0; i < len; ++i) {
                if (rng() % 17 == 0) {
                    line += utf8[rng() % utf8.size()];
                } else {
                    char c = alphabet[rng() % alphabet.size()];
                    if (c == '\n') {
                        c = ' ';
                    }
                    line.push_back(c);
                }
            }
            // Sprinkle language constructs so state machines are exercised.
            static const char* frags[] = {"/*", "*/", "\"\"\"", "`", "<!--", "-->", "<script>",
                                          "</script>", "R\"(", ")\"", "<<EOF", "EOF", "{-", "-}",
                                          "--[[", "]]", "```", "<#", "#>", "=begin", "=end", "{", "}"};
            if (rng() % 3 == 0) {
                line.insert(rng() % (line.size() + 1), frags[rng() % std::size(frags)]);
            }
            hl::LineState next;
            const auto toks = hl::tokenize_line(lang, line, st, &next);
            check_invariants(toks, line.size(), lang, line);
            // Determinism: same input -> same output state.
            hl::LineState again;
            const auto toks2 = hl::tokenize_line(lang, line, st, &again);
            ASSERT_EQ(next, again);
            ASSERT_EQ(toks.size(), toks2.size());
            st = next;
            if (iter % 40 == 39) {
                st = hl::LineState{};
            }
        }
    }
}

TEST(Fuzz, RandomStatesNeverCrash) {
    std::mt19937 rng(777);
    for (const auto& lang : all_lang_ids()) {
        for (int iter = 0; iter < 300; ++iter) {
            hl::LineState st;
            st.mode = static_cast<std::uint8_t>(rng() % 14);
            st.sub = static_cast<std::uint8_t>(rng() % 14);
            st.embed = static_cast<std::uint8_t>(rng() % 3);
            st.depth = static_cast<std::uint16_t>(rng() % 6);
            st.aux = rng() % 4;
            std::string line;
            const int len = static_cast<int>(rng() % 40);
            for (int i = 0; i < len; ++i) {
                line.push_back(static_cast<char>(32 + rng() % 95));
            }
            hl::LineState out;
            const auto toks = hl::tokenize_line(lang, line, st, &out);
            check_invariants(toks, line.size(), lang, line);
        }
    }
}

TEST(Performance, LongLinesAreLinear) {
    const auto time_for = [](const std::string& lang, const std::string& line) {
        const auto t0 = std::chrono::steady_clock::now();
        hl::LineState out;
        const auto toks = hl::tokenize_line(lang, line, hl::LineState{}, &out);
        (void)toks;
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    };
    std::string pathological;
    for (int i = 0; i < 40000; ++i) {
        pathological += "(/ * _ [ ` \" ' < ";
    }
    for (const auto& lang : all_lang_ids()) {
        EXPECT_LT(time_for(lang, pathological), 1.0) << lang;
    }
    std::string md;
    for (int i = 0; i < 50000; ++i) {
        md += "*a _b `c [d ";
    }
    EXPECT_LT(time_for("markdown", md), 1.0);
}

// ------------------------------------------------------------------ function list symbols

#include "notedit/workspace.hpp"

namespace {

using notedit::workspace::Symbol;
using notedit::workspace::SymbolKind;

std::vector<Symbol> syms(const std::string& lang, const std::string& text) {
    return notedit::workspace::extract_symbols(lang, text);
}

const Symbol* find_sym(const std::vector<Symbol>& v, const std::string& name) {
    for (const auto& s : v) {
        if (s.name == name) {
            return &s;
        }
    }
    return nullptr;
}

} // namespace

TEST(Symbols, CppFunctionsClassesMethodsAndNesting) {
    const std::string src =
        "namespace demo {\n"                         // 0
        "class Widget : public Base {\n"             // 1
        "public:\n"                                  // 2
        "    Widget(int a) {}\n"                     // 3
        "    void draw() const {\n"                  // 4
        "        if (x) { call(); }\n"               // 5
        "    }\n"                                    // 6
        "};\n"                                       // 7
        "// void commented(int a) {\n"               // 8
        "const char* s = \"int fake(int a) {\";\n"   // 9
        "int add(int a, int b)\n"                    // 10
        "{\n"                                        // 11
        "    return a + b;\n"                        // 12
        "}\n"                                        // 13
        "}\n"                                        // 14
        "int Widget::size() const {\n"               // 15
        "  return 1;\n"                              // 16
        "}\n"                                        // 17
        "enum class Color { Red };\n"                // 18
        "template <typename T> T id(T v) { return v; }\n"; // 19
    const auto v = syms("cpp", src);
    ASSERT_NE(find_sym(v, "demo"), nullptr);
    EXPECT_EQ(find_sym(v, "demo")->depth, 0U);
    EXPECT_EQ(find_sym(v, "demo")->kind, SymbolKind::Namespace);
    ASSERT_NE(find_sym(v, "Widget"), nullptr);
    EXPECT_EQ(find_sym(v, "Widget")->depth, 1U);
    EXPECT_EQ(find_sym(v, "Widget")->kind, SymbolKind::Class);
    ASSERT_NE(find_sym(v, "draw"), nullptr);
    EXPECT_EQ(find_sym(v, "draw")->depth, 2U);
    EXPECT_EQ(find_sym(v, "draw")->kind, SymbolKind::Method);
    ASSERT_NE(find_sym(v, "add"), nullptr);
    EXPECT_EQ(find_sym(v, "add")->line, 10U);
    EXPECT_EQ(find_sym(v, "add")->depth, 1U);
    ASSERT_NE(find_sym(v, "Widget::size"), nullptr);
    EXPECT_EQ(find_sym(v, "Widget::size")->depth, 0U);
    EXPECT_EQ(find_sym(v, "commented"), nullptr);
    EXPECT_EQ(find_sym(v, "fake"), nullptr);
    EXPECT_EQ(find_sym(v, "call"), nullptr);
    EXPECT_EQ(find_sym(v, "if"), nullptr);
    ASSERT_NE(find_sym(v, "Color"), nullptr);
    ASSERT_NE(find_sym(v, "id"), nullptr);
    for (std::size_t i = 1; i < v.size(); ++i) {
        EXPECT_LE(v[i - 1].line, v[i].line);
    }
}

TEST(Symbols, JavaAndCsharp) {
    const auto j = syms("java",
                        "public class Foo extends Bar {\n"
                        "  @Override\n"
                        "  public void run() {\n"
                        "    new Thread() { public void x() {} };\n"
                        "  }\n"
                        "  static int f(int a,\n"
                        "               int b) {\n"
                        "    return a;\n"
                        "  }\n"
                        "}\n");
    ASSERT_NE(find_sym(j, "Foo"), nullptr);
    ASSERT_NE(find_sym(j, "run"), nullptr);
    EXPECT_EQ(find_sym(j, "run")->depth, 1U);
    ASSERT_NE(find_sym(j, "f"), nullptr);
    EXPECT_EQ(find_sym(j, "f")->line, 5U);
    EXPECT_EQ(find_sym(j, "x"), nullptr);
    const auto c = syms("csharp",
                        "namespace A.B {\n"
                        "  public class C {\n"
                        "    [Test]\n"
                        "    public async Task<int> Run() {\n"
                        "      return 1;\n"
                        "    }\n"
                        "    public int P { get; set; }\n"
                        "  }\n"
                        "}\n");
    ASSERT_NE(find_sym(c, "A.B"), nullptr);
    ASSERT_NE(find_sym(c, "C"), nullptr);
    ASSERT_NE(find_sym(c, "Run"), nullptr);
    EXPECT_EQ(find_sym(c, "Run")->depth, 2U);
}

TEST(Symbols, PythonNestingAndComments) {
    const auto v = syms("python",
                        "class A:\n"
                        "    def f(self):\n"
                        "        def inner(): pass\n"
                        "    # def commented(): pass\n"
                        "    async def g(self): pass\n"
                        "s = \"\"\"\ndef in_string(): pass\n\"\"\"\n"
                        "def top(): pass\n");
    ASSERT_NE(find_sym(v, "A"), nullptr);
    EXPECT_EQ(find_sym(v, "A")->depth, 0U);
    EXPECT_EQ(find_sym(v, "f")->depth, 1U);
    EXPECT_EQ(find_sym(v, "f")->kind, SymbolKind::Method);
    EXPECT_EQ(find_sym(v, "inner")->depth, 2U);
    EXPECT_EQ(find_sym(v, "g")->depth, 1U);
    EXPECT_EQ(find_sym(v, "top")->depth, 0U);
    EXPECT_EQ(find_sym(v, "commented"), nullptr);
    EXPECT_EQ(find_sym(v, "in_string"), nullptr);
}

TEST(Symbols, RustGoSwiftKotlinScalaPhp) {
    const auto r = syms("rust",
                        "pub struct S;\n"
                        "impl S {\n"
                        "    pub fn new() -> Self { S }\n"
                        "}\n"
                        "trait T {\n    fn t(&self);\n}\n"
                        "// fn hidden() {}\n"
                        "mod m {\n    pub fn inner() {}\n}\n");
    EXPECT_NE(find_sym(r, "S"), nullptr);
    ASSERT_NE(find_sym(r, "new"), nullptr);
    EXPECT_EQ(find_sym(r, "new")->depth, 1U);
    EXPECT_EQ(find_sym(r, "new")->kind, SymbolKind::Method);
    EXPECT_NE(find_sym(r, "T"), nullptr);
    EXPECT_NE(find_sym(r, "t"), nullptr);
    EXPECT_EQ(find_sym(r, "hidden"), nullptr);
    ASSERT_NE(find_sym(r, "inner"), nullptr);
    EXPECT_EQ(find_sym(r, "inner")->depth, 1U);

    const auto g = syms("go", "type T struct{}\nfunc (t *T) Run() {}\nfunc main() {}\n");
    EXPECT_NE(find_sym(g, "T"), nullptr);
    EXPECT_NE(find_sym(g, "T.Run"), nullptr);
    EXPECT_NE(find_sym(g, "main"), nullptr);

    const auto sw = syms("swift", "class A {\n  func f() {}\n  init() {}\n}\nstruct B {}\nprotocol P {}\n");
    EXPECT_EQ(find_sym(sw, "f")->depth, 1U);
    EXPECT_NE(find_sym(sw, "init"), nullptr);
    EXPECT_NE(find_sym(sw, "P"), nullptr);

    const auto kt = syms("kotlin", "data class D(val a: Int)\nfun top() {}\nclass K {\n  fun m() {}\n}\n");
    EXPECT_NE(find_sym(kt, "D"), nullptr);
    EXPECT_EQ(find_sym(kt, "m")->depth, 1U);
    EXPECT_EQ(find_sym(kt, "top")->depth, 0U);

    const auto sc = syms("scala", "object O {\n  def f(x: Int) = x\n}\ncase class C(a: Int)\ntrait T\n");
    EXPECT_NE(find_sym(sc, "O"), nullptr);
    EXPECT_EQ(find_sym(sc, "f")->depth, 1U);
    EXPECT_NE(find_sym(sc, "C"), nullptr);
    EXPECT_NE(find_sym(sc, "T"), nullptr);

    const auto php = syms("php", "<?php\nclass A {\n  public function f() {}\n}\nfunction g() {}\n");
    EXPECT_EQ(find_sym(php, "f")->depth, 1U);
    EXPECT_NE(find_sym(php, "g"), nullptr);
}

TEST(Symbols, JavascriptAndTypescript) {
    const auto v = syms("javascript",
                        "function a() {}\n"
                        "const b = (x) => x * 2;\n"
                        "const c = async function() {};\n"
                        "class K {\n"
                        "  constructor() {}\n"
                        "  static async m(a) {\n"
                        "    helper(a) {}\n"
                        "  }\n"
                        "}\n"
                        "// function nope() {}\n"
                        "const s = 'function fake() {}';\n");
    EXPECT_NE(find_sym(v, "a"), nullptr);
    EXPECT_NE(find_sym(v, "b"), nullptr);
    EXPECT_NE(find_sym(v, "c"), nullptr);
    EXPECT_NE(find_sym(v, "K"), nullptr);
    EXPECT_NE(find_sym(v, "constructor"), nullptr);
    ASSERT_NE(find_sym(v, "m"), nullptr);
    EXPECT_EQ(find_sym(v, "m")->depth, 1U);
    EXPECT_EQ(find_sym(v, "nope"), nullptr);
    EXPECT_EQ(find_sym(v, "fake"), nullptr);
    const auto ts = syms("typescript", "interface I { x: number }\ntype T = { a: 1 };\nenum E { A }\nexport function f(): void {}\n");
    EXPECT_NE(find_sym(ts, "I"), nullptr);
    EXPECT_NE(find_sym(ts, "T"), nullptr);
    EXPECT_NE(find_sym(ts, "E"), nullptr);
    EXPECT_NE(find_sym(ts, "f"), nullptr);
}

TEST(Symbols, ScriptLanguages) {
    EXPECT_NE(find_sym(syms("ruby", "module M\n  class A\n    def f?; end\n  end\nend\n"), "f?"), nullptr);
    const auto rb = syms("ruby", "module M\n  class A\n    def self.go; end\n  end\nend\n");
    ASSERT_NE(find_sym(rb, "self.go"), nullptr);
    EXPECT_EQ(find_sym(rb, "self.go")->depth, 2U);
    const auto lua = syms("lua", "local function a() end\nfunction M.b() end\nlocal c = function() end\n-- function d() end\n");
    EXPECT_NE(find_sym(lua, "a"), nullptr);
    EXPECT_NE(find_sym(lua, "M.b"), nullptr);
    EXPECT_NE(find_sym(lua, "c"), nullptr);
    EXPECT_EQ(find_sym(lua, "d"), nullptr);
    const auto pl = syms("perl", "package Foo::Bar;\nsub run { }\n# sub no { }\n");
    EXPECT_NE(find_sym(pl, "Foo::Bar"), nullptr);
    EXPECT_NE(find_sym(pl, "run"), nullptr);
    EXPECT_EQ(find_sym(pl, "no"), nullptr);
    const auto ps = syms("powershell", "function Get-Thing {\n}\n<# function Hidden {} #>\nclass C {}\n");
    EXPECT_NE(find_sym(ps, "Get-Thing"), nullptr);
    EXPECT_EQ(find_sym(ps, "Hidden"), nullptr);
    EXPECT_NE(find_sym(ps, "C"), nullptr);
    const auto sh = syms("shell", "build() {\n  echo hi\n}\nfunction deploy {\n}\n# fn() {\n");
    EXPECT_NE(find_sym(sh, "build"), nullptr);
    EXPECT_NE(find_sym(sh, "deploy"), nullptr);
    EXPECT_EQ(find_sym(sh, "fn"), nullptr);
    EXPECT_NE(find_sym(syms("tcl", "proc foo {a} {}\nnamespace eval ns {}\n"), "foo"), nullptr);
    EXPECT_NE(find_sym(syms("r", "f <- function(x) x\ng = function() 1\n"), "g"), nullptr);
    EXPECT_NE(find_sym(syms("r", "f <- function(x) x\n"), "f"), nullptr);
}

TEST(Symbols, ClassicLanguages) {
    const auto pas = syms("pascal", "procedure Foo;\nbegin end;\nfunction TBar.Baz: Integer;\n{ procedure Hidden; }\n");
    EXPECT_NE(find_sym(pas, "Foo"), nullptr);
    EXPECT_NE(find_sym(pas, "TBar.Baz"), nullptr);
    EXPECT_EQ(find_sym(pas, "Hidden"), nullptr);
    const auto vb = syms("vb", "Public Class A\n  Public Sub Run()\n  End Sub\n  Private Function F() As Integer\n  End Function\nEnd Class\n");
    EXPECT_NE(find_sym(vb, "A"), nullptr);
    ASSERT_NE(find_sym(vb, "Run"), nullptr);
    EXPECT_EQ(find_sym(vb, "Run")->depth, 1U);
    EXPECT_NE(find_sym(vb, "F"), nullptr);
    const auto f = syms("fortran", "program p\ncontains\n  subroutine s()\n  end subroutine\n  integer function f(x)\n  end function\nend program\n");
    EXPECT_NE(find_sym(f, "p"), nullptr);
    EXPECT_NE(find_sym(f, "s"), nullptr);
    EXPECT_NE(find_sym(f, "f"), nullptr);
    const auto hs = syms("haskell", "module Main where\ndata T = A | B\nfoo :: Int -> Int\nfoo x = x\n  where bar :: Int\n");
    EXPECT_NE(find_sym(hs, "T"), nullptr);
    EXPECT_NE(find_sym(hs, "foo"), nullptr);
    EXPECT_EQ(find_sym(hs, "bar"), nullptr);
    const auto asmv = syms("asm", "start:\n  mov eax, 1\n; comment:\nmyproc PROC\n.L1:\n");
    EXPECT_NE(find_sym(asmv, "start"), nullptr);
    EXPECT_NE(find_sym(asmv, "myproc"), nullptr);
    EXPECT_EQ(find_sym(asmv, "comment"), nullptr);
    const auto bat = syms("batch", ":main\n:: comment\n  goto :eof\n:helper\n");
    EXPECT_NE(find_sym(bat, "main"), nullptr);
    EXPECT_NE(find_sym(bat, "helper"), nullptr);
    EXPECT_EQ(bat.size(), 2U);
    const auto objc = syms("objc", "@interface Foo : NSObject\n@end\n@implementation Foo\n- (void)bar:(int)x {\n}\n@end\nint main() {\n}\n");
    EXPECT_NE(find_sym(objc, "Foo"), nullptr);
    EXPECT_NE(find_sym(objc, "bar"), nullptr);
    EXPECT_NE(find_sym(objc, "main"), nullptr);
}

TEST(Symbols, DocumentsAndConfigs) {
    const auto md = syms("markdown", "# One\n## Two\n```\n# code\n```\n### Three\n<!-- # no -->\n");
    ASSERT_EQ(md.size(), 3U);
    EXPECT_EQ(md[0].name, "One");
    EXPECT_EQ(md[0].depth, 0U);
    EXPECT_EQ(md[2].name, "Three");
    EXPECT_EQ(md[2].depth, 2U);
    EXPECT_EQ(md[2].kind, SymbolKind::Heading);
    const auto tex = syms("latex", "\\section{Intro}\n\\subsection*{Detail $x$}\n% \\section{no}\n\\section{Next}\n");
    ASSERT_EQ(tex.size(), 3U);
    EXPECT_EQ(tex[0].name, "Intro");
    EXPECT_EQ(tex[1].name, "Detail $x$");
    EXPECT_EQ(tex[1].depth, 1U);
    EXPECT_EQ(tex[2].depth, 0U);
    const auto ini = syms("ini", "[core]\nx=1\n; [no]\n[other]\n");
    ASSERT_EQ(ini.size(), 2U);
    EXPECT_EQ(ini[0].name, "core");
    EXPECT_EQ(ini[0].kind, SymbolKind::Section);
    const auto toml = syms("toml", "[package]\nname = \"x\"\n[[bin]]\n");
    ASSERT_EQ(toml.size(), 2U);
    EXPECT_EQ(toml[1].name, "bin");
    const auto reg = syms("registry", "Windows Registry Editor Version 5.00\n[HKEY_CURRENT_USER\\Software\\X]\n\"a\"=\"b\"\n");
    ASSERT_EQ(reg.size(), 1U);
    EXPECT_EQ(reg[0].name, "HKEY_CURRENT_USER\\Software\\X");
    const auto yaml = syms("yaml", "name: x\njobs:\n  build:\n    run: 1\n# top: no\n");
    ASSERT_EQ(yaml.size(), 2U);
    EXPECT_EQ(yaml[1].name, "jobs");
}

TEST(Symbols, SqlMakeCmakeDocker) {
    const auto sql = syms("sql",
                          "CREATE TABLE users (id int);\n"
                          "create or replace function dbo.f() returns int as $$ $$;\n"
                          "-- create table commented (x int);\n"
                          "SELECT 'create table fake (x int)';\n"
                          "CREATE VIEW IF NOT EXISTS v AS SELECT 1;\n"
                          "CREATE UNIQUE INDEX ix ON t(a);\n");
    ASSERT_NE(find_sym(sql, "users"), nullptr);
    EXPECT_EQ(find_sym(sql, "users")->kind, SymbolKind::Table);
    EXPECT_NE(find_sym(sql, "dbo.f"), nullptr);
    EXPECT_EQ(find_sym(sql, "commented"), nullptr);
    EXPECT_EQ(find_sym(sql, "fake"), nullptr);
    EXPECT_NE(find_sym(sql, "v"), nullptr);
    EXPECT_NE(find_sym(sql, "ix"), nullptr);
    const auto mk = syms("makefile", "CC = gcc\n.PHONY: all\nall: main.o util.o\n\t$(CC) -o app\nmain.o: main.c\n# x: y\ndefine tpl\nendef\n");
    EXPECT_NE(find_sym(mk, "all"), nullptr);
    EXPECT_EQ(find_sym(mk, "all")->kind, SymbolKind::Target);
    EXPECT_NE(find_sym(mk, "main.o"), nullptr);
    EXPECT_NE(find_sym(mk, "tpl"), nullptr);
    EXPECT_EQ(find_sym(mk, "CC"), nullptr);
    EXPECT_EQ(find_sym(mk, ".PHONY"), nullptr);
    const auto cm = syms("cmake", "project(demo)\nfunction(helper arg)\nendfunction()\nadd_executable(app main.cpp)\n# add_library(no x)\n");
    EXPECT_NE(find_sym(cm, "demo"), nullptr);
    EXPECT_NE(find_sym(cm, "helper"), nullptr);
    EXPECT_NE(find_sym(cm, "app"), nullptr);
    EXPECT_EQ(find_sym(cm, "no"), nullptr);
    const auto dk = syms("dockerfile", "FROM golang:1.22 AS build\nRUN x\nFROM alpine\n");
    EXPECT_NE(find_sym(dk, "build"), nullptr);
    EXPECT_NE(find_sym(dk, "alpine"), nullptr);
}

TEST(Symbols, NoSymbolLanguagesAndUnknown) {
    EXPECT_TRUE(syms("plain", "def f(): pass").empty());
    EXPECT_TRUE(syms("json", "{\"a\": 1}").empty());
    EXPECT_TRUE(syms("nope", "x").empty());
    EXPECT_TRUE(syms("cpp", "").empty());
}

TEST(Symbols, LegacyIdsStillWork) {
    EXPECT_NE(find_sym(syms("cs", "class A {\n void F() {}\n}\n"), "F"), nullptr);
    EXPECT_NE(find_sym(syms("sh", "f() {\n}\n"), "f"), nullptr);
}

TEST(SymbolsPerformance, FiftyThousandLinesWellUnderASecond) {
    std::string cpp;
    std::string py;
    std::string js;
    for (int i = 0; i < 6000; ++i) {
        cpp += "class C" + std::to_string(i) + " {\n void m(int a) {\n  x();\n }\n};\n// c\n\"s\";\nint f" +
               std::to_string(i) + "() {\n}\n";
        py += "class C" + std::to_string(i) + ":\n    def m(self):\n        pass\n\n# c\nx = 1\ndef f():\n    return 1\n\n";
        js += "function f" + std::to_string(i) + "(a) {\n  return a;\n}\nconst g" + std::to_string(i) +
              " = (x) => x;\nclass K" + std::to_string(i) + " {\n  m() {\n  }\n}\n\n";
    }
    for (const auto& [lang, text] : {std::pair<std::string, const std::string*>{"cpp", &cpp},
                                      {"python", &py},
                                      {"javascript", &js}}) {
        const auto t0 = std::chrono::steady_clock::now();
        const auto r = syms(lang, *text);
        const double secs =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        EXPECT_GT(r.size(), 6000U) << lang;
        EXPECT_LT(secs, 1.0) << lang;
    }
}
