#include "notedit/folding.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <set>
#include <string>
#include <vector>

namespace fd = notedit::folding;

namespace {

using R = std::pair<std::size_t, std::size_t>;

std::vector<R> ranges(const std::string& lang, const std::string& text) {
    std::vector<R> out;
    for (const auto& r : fd::compute_fold_ranges(lang, text)) {
        out.emplace_back(r.start_line, r.end_line);
    }
    return out;
}

bool contains(const std::vector<R>& v, std::size_t a, std::size_t b) {
    for (const auto& r : v) {
        if (r.first == a && r.second == b) {
            return true;
        }
    }
    return false;
}

} // namespace

TEST(Folding, BracesIgnoreCommentsAndStrings) {
    const std::string src =
        "int main() {\n"             // 0
        "  // { not open\n"          // 1
        "  const char* s = \"{\";\n" // 2
        "  /* { */\n"                // 3
        "  if (x) {\n"               // 4
        "    y();\n"                 // 5
        "  }\n"                      // 6
        "}\n";                       // 7
    const auto r = ranges("cpp", src);
    EXPECT_TRUE(contains(r, 0, 7));
    EXPECT_TRUE(contains(r, 4, 6));
    EXPECT_EQ(r.size(), 2U);
    const auto full = fd::compute_fold_ranges("cpp", src);
    EXPECT_EQ(full[0].level, 0U);
    EXPECT_EQ(full[1].level, 1U);
    EXPECT_TRUE(std::is_sorted(full.begin(), full.end(), [](const auto& a, const auto& b) {
        return a.start_line < b.start_line;
    }));
}

TEST(Folding, ElseHeaderStaysVisible) {
    const auto r = ranges("c", "if (a) {\n  x;\n} else {\n  y;\n}\n");
    EXPECT_TRUE(contains(r, 0, 1));
    EXPECT_TRUE(contains(r, 2, 4));
}

TEST(Folding, SingleLineBracesDoNotFold) {
    EXPECT_TRUE(ranges("cpp", "int a[] = {1, 2};\nvoid f() { }\n").empty());
}

TEST(Folding, JsonFoldsBracesAndBrackets) {
    const auto r = ranges("json", "{\n  \"a\": [\n    1,\n    2\n  ],\n  \"b\": {\n    \"c\": 1\n  }\n}\n");
    EXPECT_TRUE(contains(r, 0, 8));
    EXPECT_TRUE(contains(r, 1, 4));
    EXPECT_TRUE(contains(r, 5, 7));
}

TEST(Folding, PythonIndentation) {
    const std::string src =
        "class A:\n"            // 0
        "    def f(self):\n"    // 1
        "        x = 1\n"       // 2
        "\n"                    // 3
        "        return x\n"    // 4
        "\n"                    // 5
        "    def g(self):\n"    // 6
        "        pass\n"        // 7
        "\n"                    // 8
        "y = 2\n";              // 9
    const auto r = ranges("python", src);
    EXPECT_TRUE(contains(r, 0, 7));
    EXPECT_TRUE(contains(r, 1, 4));
    EXPECT_TRUE(contains(r, 6, 7));
    EXPECT_EQ(r.size(), 3U);
}

TEST(Folding, PythonIgnoresCommentLinesBracketsAndDocstrings) {
    const std::string src =
        "def f(a,\n"                // 0
        "      b):\n"               // 1 (continuation: ignored)
        "    \"\"\"doc\n"           // 2
        "text\n"                    // 3
        "    \"\"\"\n"              // 4
        "# comment at col 0\n"      // 5
        "    return a\n"            // 6
        "x = 1\n";                  // 7
    const auto r = ranges("python", src);
    EXPECT_TRUE(contains(r, 0, 6));
    EXPECT_TRUE(contains(r, 2, 4)); // docstring (multi-line string)
}

TEST(Folding, YamlIndentation) {
    const auto r = ranges("yaml", "a:\n  b:\n    c: 1\n  d: 2\ne: 3\n");
    EXPECT_TRUE(contains(r, 0, 3));
    EXPECT_TRUE(contains(r, 1, 2));
}

TEST(Folding, XmlTags) {
    const std::string src =
        "<root>\n"             // 0
        "  <a>\n"              // 1
        "    <b/>\n"           // 2
        "    <c>x</c>\n"       // 3
        "  </a>\n"             // 4
        "</root>\n";           // 5
    const auto r = ranges("xml", src);
    EXPECT_TRUE(contains(r, 0, 5));
    EXPECT_TRUE(contains(r, 1, 4));
    EXPECT_EQ(r.size(), 2U);
}

TEST(Folding, HtmlVoidElementsAndCaseAndEmbeddedScript) {
    const std::string src =
        "<HTML>\n"                  // 0
        "<body>\n"                  // 1
        "<br>\n"                    // 2
        "<script>\n"                // 3
        "function f() {\n"          // 4
        "  x();\n"                  // 5
        "}\n"                       // 6
        "</script>\n"               // 7
        "</BODY>\n"                 // 8
        "</html>\n";                // 9
    const auto r = ranges("html", src);
    EXPECT_TRUE(contains(r, 0, 9));
    EXPECT_TRUE(contains(r, 1, 8));
    EXPECT_TRUE(contains(r, 3, 7));
    EXPECT_TRUE(contains(r, 4, 6)); // JS braces inside <script>
    EXPECT_FALSE(contains(r, 2, 3));
}

TEST(Folding, MarkdownHeadings) {
    const std::string src =
        "# One\n"          // 0
        "text\n"           // 1
        "## Two\n"         // 2
        "text\n"           // 3
        "\n"               // 4
        "## Three\n"       // 5
        "```\n"            // 6
        "# not heading\n"  // 7
        "```\n"            // 8
        "# Four\n"         // 9
        "end\n";           // 10
    const auto r = ranges("markdown", src);
    EXPECT_TRUE(contains(r, 0, 8));
    EXPECT_TRUE(contains(r, 2, 3));
    EXPECT_TRUE(contains(r, 5, 8));
    EXPECT_TRUE(contains(r, 6, 8)); // the fence itself
    EXPECT_TRUE(contains(r, 9, 10));
}

TEST(Folding, IniTomlSections) {
    const auto r = ranges("ini", "[a]\nx=1\n\n[b]\ny=2\nz=3\n");
    EXPECT_TRUE(contains(r, 0, 1));
    EXPECT_TRUE(contains(r, 3, 5));
    const auto t = ranges("toml", "[a]\nx=1\n[[b]]\ny=2\n");
    EXPECT_TRUE(contains(t, 0, 1));
    EXPECT_TRUE(contains(t, 2, 3));
}

TEST(Folding, DiffHunks) {
    const auto r = ranges("diff", "diff --git a b\n--- a\n+++ b\n@@ -1 +1 @@\n-a\n+b\n@@ -9 +9 @@\n-c\n+d\n");
    EXPECT_TRUE(contains(r, 3, 5));
    EXPECT_TRUE(contains(r, 6, 8));
    EXPECT_TRUE(contains(r, 0, 8));
}

TEST(Folding, MultiLineComments) {
    const auto r = ranges("cpp", "/* a\n b\n c */\nint x;\n");
    EXPECT_TRUE(contains(r, 0, 2));
    const auto h = ranges("html", "<!-- a\nb\nc -->\n");
    EXPECT_TRUE(contains(h, 0, 2));
    const auto l = ranges("lua", "--[[ a\nb ]]\nx=1\n");
    EXPECT_TRUE(contains(l, 0, 1));
    const auto sh = ranges("shell", "cat <<EOF\na\nb\nEOF\n");
    EXPECT_TRUE(contains(sh, 0, 3));
}

TEST(Folding, KeywordLua) {
    const std::string src =
        "local function f(x)\n"   // 0
        "  if x then\n"           // 1
        "    return 1\n"          // 2
        "  else\n"                // 3
        "    return 2\n"          // 4
        "  end\n"                 // 5
        "end\n"                   // 6
        "local t = {\n"           // 7
        "  a = 1,\n"              // 8
        "}\n";                    // 9
    const auto r = ranges("lua", src);
    EXPECT_TRUE(contains(r, 0, 6));
    EXPECT_TRUE(contains(r, 1, 5));
    EXPECT_TRUE(contains(r, 7, 9));
}

TEST(Folding, KeywordRubyShellPascalCmakeVb) {
    EXPECT_TRUE(contains(ranges("ruby", "class A\n  def f\n    x if y\n  end\nend\n"), 0, 4));
    EXPECT_TRUE(contains(ranges("ruby", "class A\n  def f\n    x if y\n  end\nend\n"), 1, 3));
    const auto sh = ranges("shell", "if [ -f a ]; then\n  for i in 1 2; do\n    echo $i\n  done\nfi\n");
    EXPECT_TRUE(contains(sh, 0, 4));
    EXPECT_TRUE(contains(sh, 1, 3));
    const auto pas = ranges("pascal", "procedure P;\nbegin\n  x := 1;\nend;\n");
    EXPECT_TRUE(contains(pas, 1, 3));
    const auto cm = ranges("cmake", "if(A)\n  foreach(x y)\n  endforeach()\nendif()\n");
    EXPECT_TRUE(contains(cm, 0, 3));
    EXPECT_TRUE(contains(cm, 1, 2));
    const auto vb = ranges("vb", "Public Sub F()\n  If x Then\n    y()\n  End If\n  If a Then b()\nEnd Sub\n");
    EXPECT_TRUE(contains(vb, 0, 5));
    EXPECT_TRUE(contains(vb, 1, 3));
    EXPECT_EQ(vb.size(), 2U);
    const auto mk = ranges("makefile", "ifeq ($(A),1)\nX=1\nendif\ndefine foo\nbar\nendef\n");
    EXPECT_TRUE(contains(mk, 0, 2));
    EXPECT_TRUE(contains(mk, 3, 5));
    const auto sql = ranges("sql", "BEGIN\n  SELECT CASE WHEN a THEN 1\n  ELSE 2 END;\nEND;\n");
    EXPECT_TRUE(contains(sql, 0, 3));
    const auto ft = ranges("fortran", "program p\n  do i=1,3\n    x=i\n  end do\nend program p\n");
    EXPECT_TRUE(contains(ft, 0, 4));
    EXPECT_TRUE(contains(ft, 1, 3));
}

TEST(Folding, PreprocessorRegionsAndIfs) {
    const std::string src =
        "#ifndef X\n"          // 0
        "#define X\n"          // 1
        "#region Stuff\n"      // 2
        "int a;\n"             // 3
        "#endregion\n"         // 4
        "#if A\n"              // 5
        "int b;\n"             // 6
        "#endif\n"             // 7
        "#endif\n";            // 8
    const auto r = ranges("cpp", src);
    EXPECT_TRUE(contains(r, 0, 8));
    EXPECT_TRUE(contains(r, 2, 4));
    EXPECT_TRUE(contains(r, 5, 7));
    const auto js = ranges("javascript", "// #region A\nx();\ny();\n// #endregion\n");
    EXPECT_TRUE(contains(js, 0, 3));
    const auto py = ranges("python", "# region A\nx = 1\n# endregion\n");
    EXPECT_TRUE(contains(py, 0, 2));
    const auto cs = ranges("csharp", "#region R\nclass A {}\n#endregion\n");
    EXPECT_TRUE(contains(cs, 0, 2));
    const auto vb = ranges("vb", "#Region \"x\"\nDim a\n#End Region\n");
    EXPECT_TRUE(contains(vb, 0, 2));
}

TEST(Folding, LatexEnvironmentsAndSections) {
    const std::string src =
        "\\section{A}\n"                // 0
        "\\begin{itemize}\n"            // 1
        "\\item x\n"                    // 2
        "\\end{itemize}\n"              // 3
        "\\subsection{B}\n"             // 4
        "text\n"                        // 5
        "\\section{C}\n"                // 6
        "more\n";                       // 7
    const auto r = ranges("latex", src);
    EXPECT_TRUE(contains(r, 0, 5));
    EXPECT_TRUE(contains(r, 1, 3));
    EXPECT_TRUE(contains(r, 4, 5));
    EXPECT_TRUE(contains(r, 6, 7));
}

TEST(Folding, LispParens) {
    const auto r = ranges("lisp", "(defun f (x)\n  (+ x\n     1))\n");
    EXPECT_TRUE(contains(r, 0, 2));
    EXPECT_TRUE(contains(r, 1, 2));
}

TEST(Folding, PlainAndUnknownHaveNoRanges) {
    EXPECT_TRUE(ranges("plain", "{\n}\n").empty());
    EXPECT_TRUE(ranges("nope", "{\n}\n").empty());
    EXPECT_TRUE(ranges("cpp", "").empty());
}

TEST(Folding, HandlesCrlf) {
    const auto r = ranges("cpp", "void f() {\r\n  x;\r\n}\r\n");
    EXPECT_TRUE(contains(r, 0, 2));
}

TEST(Folding, UnbalancedInputIsSafe) {
    EXPECT_NO_THROW(ranges("cpp", "}}}\n{{{\n"));
    EXPECT_NO_THROW(ranges("html", "</a></b><c><d>\n"));
    EXPECT_NO_THROW(ranges("lua", "end end end\nfunction\n"));
    for (const auto& r : fd::compute_fold_ranges("cpp", "}}}\n{{{\n{\n")) {
        EXPECT_LT(r.start_line, r.end_line);
    }
}

TEST(Folding, FoldRangeLookup) {
    const auto all = fd::compute_fold_ranges("cpp", "a {\n b {\n }\n}\n");
    const auto r = fd::range_starting_at(all, 1);
    ASSERT_TRUE(r.has_value());
    EXPECT_EQ(r->end_line, 2U);
    EXPECT_FALSE(fd::range_starting_at(all, 2).has_value());
}

// ------------------------------------------------------------------ FoldView

TEST(FoldView, NothingCollapsedIsIdentity) {
    const auto all = fd::compute_fold_ranges("cpp", "a {\n b\n}\nc\n");
    const fd::FoldView v(all, {}, 5);
    EXPECT_EQ(v.visible_count(), 5U);
    for (std::size_t i = 0; i < 5; ++i) {
        EXPECT_FALSE(v.is_hidden(i));
        EXPECT_EQ(*v.visible_row(i), i);
        EXPECT_EQ(v.doc_line(i), i);
    }
}

TEST(FoldView, CollapsedRangesHideLinesAndMapBothWays) {
    // lines: 0 a { | 1 b { | 2 x | 3 } | 4 } | 5 c | 6 d { | 7 y | 8 }
    const std::string src = "a {\n b {\n x\n }\n}\nc\nd {\n y\n}\n";
    const auto all = fd::compute_fold_ranges("cpp", src);
    const fd::FoldView v(all, {1, 6}, 9);
    // hidden: 2..3 and 7..8
    EXPECT_EQ(v.visible_count(), 5U);
    EXPECT_TRUE(v.is_hidden(2));
    EXPECT_TRUE(v.is_hidden(3));
    EXPECT_FALSE(v.is_hidden(4));
    EXPECT_TRUE(v.is_hidden(7));
    EXPECT_TRUE(v.is_hidden(8));
    EXPECT_EQ(*v.visible_row(0), 0U);
    EXPECT_EQ(*v.visible_row(1), 1U);
    EXPECT_FALSE(v.visible_row(2).has_value());
    EXPECT_EQ(*v.visible_row(4), 2U);
    EXPECT_EQ(*v.visible_row(5), 3U);
    EXPECT_EQ(*v.visible_row(6), 4U);
    EXPECT_EQ(v.doc_line(0), 0U);
    EXPECT_EQ(v.doc_line(1), 1U);
    EXPECT_EQ(v.doc_line(2), 4U);
    EXPECT_EQ(v.doc_line(3), 5U);
    EXPECT_EQ(v.doc_line(4), 6U);
    EXPECT_EQ(v.row_for_line(3), 1U); // hidden -> header row
    // Round trip for every visible row.
    for (std::size_t row = 0; row < v.visible_count(); ++row) {
        EXPECT_EQ(*v.visible_row(v.doc_line(row)), row);
    }
}

TEST(FoldView, NestedCollapseMergesAndIgnoresUnknownStarts) {
    const std::string src = "a {\n b {\n x\n }\n}\nc\n";
    const auto all = fd::compute_fold_ranges("cpp", src);
    const fd::FoldView v(all, {0, 1, 5, 99}, 6);
    EXPECT_EQ(v.hidden_intervals().size(), 1U);
    EXPECT_EQ(v.hidden_intervals()[0], (std::pair<std::size_t, std::size_t>{1, 4}));
    EXPECT_EQ(v.visible_count(), 2U);
    EXPECT_EQ(v.doc_line(1), 5U);
    EXPECT_EQ(v.doc_line(2), 6U); // past the end
}

// ------------------------------------------------------------------ performance

TEST(FoldingPerformance, FiftyThousandLinesWellUnderASecond) {
    std::string cpp;
    std::string py;
    std::string html;
    std::string md;
    for (int i = 0; i < 6000; ++i) {
        cpp += "void f" + std::to_string(i) + "(int a) {\n  if (a) {\n    g(a); // c\n  }\n  /* x\n y */\n  s = \"{\";\n}\n";
        py += "def f" + std::to_string(i) + "(a):\n    if a:\n        return a\n    # c\n    return 0\n\n\n\n";
        html += "<div>\n  <p class=\"a\">t</p>\n  <br>\n  <ul><li>x</li>\n  </ul>\n</div>\n\n\n";
        md += "# H" + std::to_string(i) + "\ntext\n\n## S\nmore\n\n- a\n- b\n";
    }
    for (const auto& [lang, text] : {std::pair<std::string, const std::string*>{"cpp", &cpp},
                                      {"python", &py},
                                      {"html", &html},
                                      {"markdown", &md}}) {
        const auto t0 = std::chrono::steady_clock::now();
        const auto r = fd::compute_fold_ranges(lang, *text);
        const double secs =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        EXPECT_FALSE(r.empty()) << lang;
        EXPECT_LT(secs, 1.0) << lang;
    }
}

// ------------------------------------------------------------------ fuzz / invariants

#include "notedit/highlight.hpp"
#include "notedit/workspace.hpp"

#include <algorithm>
#include <random>

namespace {

std::string random_source(std::mt19937& rng, std::size_t lines) {
    static const char* frags[] = {
        "{", "}", "(", ")", "[", "]", "<div>", "</div>", "<br>", "<!--", "-->", "/*", "*/",
        "\"\"\"", "`", "begin", "end", "if", "then", "fi", "do", "done", "function", "def",
        "class", "#if", "#endif", "#region", "#endregion", "# ", "## ", "[sec]", "@@ -1 +1 @@",
        "\\begin{x}", "\\end{x}", "\\section{S}", "    ", "\t", "x = 1;", "foo()", "namespace a",
        "<<EOF", "EOF", "'", "\"", "名前", "R\"(", ")\"", "--[[", "]]", "=begin", "=end", "sub", "proc"};
    std::string out;
    for (std::size_t i = 0; i < lines; ++i) {
        const std::size_t parts = rng() % 6;
        for (std::size_t k = 0; k < parts; ++k) {
            out += frags[rng() % std::size(frags)];
            out += rng() % 3 == 0 ? "" : " ";
        }
        out += rng() % 11 == 0 ? "\r\n" : "\n";
    }
    return out;
}

} // namespace

TEST(FoldingFuzz, RangesAreAlwaysWellFormedForEveryLanguage) {
    std::mt19937 rng(2024);
    for (const auto& li : notedit::highlight::languages()) {
        for (int iter = 0; iter < 40; ++iter) {
            const std::size_t nlines = 1 + rng() % 40;
            const std::string text = random_source(rng, nlines);
            const std::size_t total = static_cast<std::size_t>(std::count(text.begin(), text.end(), '\n')) + 1;
            const auto r = fd::compute_fold_ranges(li.id, text);
            std::size_t prev_start = 0;
            bool first = true;
            for (const auto& f : r) {
                ASSERT_LT(f.start_line, f.end_line) << li.id << "\n" << text;
                ASSERT_LT(f.end_line, total) << li.id << "\n" << text;
                if (!first) {
                    ASSERT_LT(prev_start, f.start_line) << li.id << "\n" << text;
                }
                prev_start = f.start_line;
                first = false;
            }
            // FoldView round trip with random collapsed set.
            std::set<std::size_t> collapsed;
            for (const auto& f : r) {
                if (rng() % 2 == 0) {
                    collapsed.insert(f.start_line);
                }
            }
            const fd::FoldView v(r, collapsed, total);
            ASSERT_LE(v.visible_count(), total);
            for (std::size_t row = 0; row < v.visible_count(); ++row) {
                const std::size_t line = v.doc_line(row);
                ASSERT_LT(line, total);
                ASSERT_FALSE(v.is_hidden(line));
                ASSERT_EQ(*v.visible_row(line), row);
            }
            std::size_t hidden = 0;
            for (std::size_t line = 0; line < total; ++line) {
                hidden += v.is_hidden(line) ? 1 : 0;
            }
            ASSERT_EQ(hidden + v.visible_count(), total);
        }
    }
}

TEST(SymbolsFuzz, SymbolsAreSortedAndInBounds) {
    std::mt19937 rng(99);
    for (const auto& li : notedit::highlight::languages()) {
        for (int iter = 0; iter < 40; ++iter) {
            const std::string text = random_source(rng, 1 + rng() % 40);
            const std::size_t total = static_cast<std::size_t>(std::count(text.begin(), text.end(), '\n')) + 1;
            const auto syms = notedit::workspace::extract_symbols(li.id, text);
            std::size_t prev = 0;
            for (const auto& s : syms) {
                ASSERT_LT(s.line, total) << li.id;
                ASSERT_GE(s.line, prev) << li.id;
                ASSERT_FALSE(s.name.empty()) << li.id;
                prev = s.line;
            }
        }
    }
}

TEST(Folding, CppRawStringIsNotAFoldPoint) {
    const std::string src =
        "void f() {\n"                          // 0
        "    const char* raw = R\"x(raw \"string\"\n" // 1
        "more text\n"                           // 2
        ")x\";\n"                               // 3
        "    /* multi\n"                        // 4
        "       line */\n"                      // 5
        "}\n";                                  // 6
    const auto v = ranges("cpp", src);
    EXPECT_TRUE(contains(v, 0, 6));
    EXPECT_TRUE(contains(v, 4, 5));
    for (const auto& r : v) {
        EXPECT_NE(r.first, 1U) << "raw string opened a fold at line 1";
    }
}

TEST(Folding, PythonIndentIgnoresLinesInsideMultilineString) {
    const std::string src =
        "def f():\n"          // 0
        "    return '''multi\n" // 1
        "line'''\n"           // 2
        "\n"                  // 3
        "def g():\n"          // 4
        "    pass\n";         // 5
    const auto v = ranges("python", src);
    EXPECT_TRUE(contains(v, 0, 2)) ;
    EXPECT_TRUE(contains(v, 4, 5));
    for (const auto& r : v) {
        EXPECT_NE(r.first, 2U);
        EXPECT_NE(r.first, 1U);
    }
}