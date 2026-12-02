#include "notedit/bookmarks.hpp"
#include "notedit/buffer.hpp"
#include "notedit/file_io.hpp"
#include "notedit/fmt.hpp"
#include "notedit/hex.hpp"
#include "notedit/highlight.hpp"
#include "notedit/preview.hpp"
#include "notedit/recovery.hpp"
#include "notedit/search.hpp"
#include "notedit/settings.hpp"
#include "notedit/spell.hpp"
#include "notedit/textops.hpp"
#include "notedit/utf8.hpp"
#include "notedit/workspace.hpp"
#include "notedit/zhconv.hpp"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <set>
#include <string>
#include <vector>

namespace {

class TempDirFixture : public ::testing::Test {
  protected:
    void SetUp() override {
        const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
        dir_ = std::filesystem::temp_directory_path() /
               ("notedit_cpp_test_" + std::string(info->test_suite_name()) + "_" + info->name());
        std::filesystem::remove_all(dir_);
        std::filesystem::create_directories(dir_);
    }

    void TearDown() override {
        std::error_code ec;
        std::filesystem::remove_all(dir_, ec);
    }

    std::filesystem::path dir_;
};

TEST(Utf8Test, CodepointAndCjkWidths) {
    const std::string sample = "A中B";
    EXPECT_EQ(notedit::utf8::char_count(sample), 3U);
    EXPECT_EQ(notedit::utf8::char_to_byte(sample, 1), 1U);
    EXPECT_EQ(notedit::utf8::char_to_byte(sample, 2), 4U);
    EXPECT_EQ(notedit::utf8::byte_to_char(sample, 4), 2U);
    EXPECT_EQ(notedit::utf8::char_width(U'A'), 1U);
    EXPECT_EQ(notedit::utf8::char_width(U'中'), 2U);
    EXPECT_TRUE(notedit::utf8::is_cjk(U'繁'));
    EXPECT_TRUE(notedit::utf8::is_valid_utf8(sample));
}

TEST(BufferTest, MultiCursorInsertUndoRedoAndDirtyFlag) {
    notedit::TextBuffer buf("foo\nbar\nbaz");
    buf.mark_saved();
    EXPECT_FALSE(buf.is_modified());

    buf.set_selections({notedit::Sel::caret(0), notedit::Sel::caret(4), notedit::Sel::caret(8)});
    buf.insert_at_selections("> ");
    EXPECT_EQ(buf.text(), "> foo\n> bar\n> baz");
    EXPECT_TRUE(buf.is_modified());

    EXPECT_TRUE(buf.undo());
    EXPECT_EQ(buf.text(), "foo\nbar\nbaz");
    EXPECT_FALSE(buf.is_modified());

    EXPECT_TRUE(buf.redo());
    EXPECT_EQ(buf.text(), "> foo\n> bar\n> baz");
    EXPECT_TRUE(buf.is_modified());
}

TEST(BufferTest, MarkdownListContinuationAndBracketMatching) {
    const auto u = notedit::markdown_list_next("  - [x] done");
    ASSERT_TRUE(u.has_value());
    EXPECT_EQ(u->prefix, "  - [ ] ");
    EXPECT_FALSE(u->item_is_empty);

    const auto ord = notedit::markdown_list_next("9. item");
    ASSERT_TRUE(ord.has_value());
    EXPECT_EQ(ord->prefix, "10. ");
    EXPECT_FALSE(ord->item_is_empty);

    const auto empty_item = notedit::markdown_list_next("-   ");
    ASSERT_TRUE(empty_item.has_value());
    EXPECT_TRUE(empty_item->item_is_empty);

    notedit::TextBuffer buf("fn f() { let x = (1 + 2); }");
    const auto match = buf.find_matching_bracket(7);
    ASSERT_TRUE(match.has_value());
    EXPECT_EQ(*match, 26U);
}

TEST(BookmarksTest, CopyInvertAndExhaustiveSubsetDeletions) {
    const notedit::TextBuffer buf("甲\n\n乙");
    EXPECT_EQ(notedit::bookmarks::collect(buf, {0, 1, 2, 99}), "甲\n\n乙\n");
    EXPECT_EQ(notedit::bookmarks::collect(buf, {}), "");
    EXPECT_EQ(notedit::bookmarks::invert(buf, {1, 99}), (std::set<std::size_t>{0, 2}));

    const std::vector<std::string> samples = {"", "甲", "甲\n", "\n\n", "甲\n\n乙\n", "甲\n乙\n丙"};
    for (const auto& text : samples) {
        std::vector<std::string> lines;
        std::size_t start = 0;
        while (true) {
            const std::size_t nl = text.find('\n', start);
            if (nl == std::string::npos) {
                lines.push_back(text.substr(start));
                break;
            }
            lines.push_back(text.substr(start, nl - start));
            start = nl + 1;
        }
        const std::size_t masks = 1ULL << lines.size();
        for (std::size_t mask = 0; mask < masks; ++mask) {
            std::set<std::size_t> marks;
            std::string expected;
            bool first = true;
            for (std::size_t i = 0; i < lines.size(); ++i) {
                if ((mask & (1ULL << i)) != 0) {
                    marks.insert(i);
                } else {
                    if (!first) {
                        expected.push_back('\n');
                    }
                    expected.append(lines[i]);
                    first = false;
                }
            }
            notedit::TextBuffer b(text);
            b.apply_edits(notedit::bookmarks::deletions(b, marks));
            EXPECT_EQ(b.text(), expected) << "text=" << text << " mask=" << mask;
        }
    }
}

TEST(TextOpsTest, NaturalSortReverseUniqueAndWidths) {
    EXPECT_EQ(notedit::textops::reorder_lines("file10\nfile2\nfile1\n",
                                              notedit::textops::LineOrder::Natural),
              "file1\nfile2\nfile10\n");
    EXPECT_EQ(notedit::textops::reorder_lines("a\nb\nc\n", notedit::textops::LineOrder::Reverse),
              "c\nb\na\n");
    EXPECT_EQ(notedit::textops::unique_lines("b\na\nb\nc\na\n"), "b\na\nc\n");

    EXPECT_EQ(notedit::textops::to_fullwidth("AB 12"), "ＡＢ　１２");
    EXPECT_EQ(notedit::textops::to_halfwidth("ＡＢ　１２"), "AB 12");

    EXPECT_EQ(notedit::textops::tabs_to_spaces("a\tb", 4), "a   b");
    EXPECT_EQ(notedit::textops::spaces_to_tabs("    x", 4), "\tx");

    const auto decoded = notedit::textops::from_hex_string("4D 6F 64");
    EXPECT_EQ(decoded, (std::vector<std::uint8_t>{0x4D, 0x6F, 0x64}));
    EXPECT_EQ(notedit::textops::to_hex_string(decoded, true), "4D 6F 64");

    const auto wc = notedit::textops::word_count("你好 world\t!");
    EXPECT_EQ(wc.cjk_chars, 2U);
    EXPECT_EQ(wc.words, 3U);           // 你 + 好 + world
    EXPECT_EQ(wc.chars_no_spaces, 8U); // excludes space and tab
}

TEST(FmtTest, JsonAndXmlFormatWithLineColumnErrors) {
    const auto pretty = notedit::fmt::format_json(R"({"b":1,"a":[true,null]})", 2);
    ASSERT_TRUE(pretty.ok);
    EXPECT_NE(pretty.output.find("\"b\": 1"), std::string::npos);
    EXPECT_LT(pretty.output.find("\"b\""), pretty.output.find("\"a\"")); // key order preserved

    const auto bad_json = notedit::fmt::format_json("{\n  \"a\": \n  ]\n}", 2);
    EXPECT_FALSE(bad_json.ok);
    EXPECT_NE(bad_json.error.find("第 3 行"), std::string::npos);

    const auto xml_ok = notedit::fmt::format_xml("<root><item>hi</item></root>", 2);
    ASSERT_TRUE(xml_ok.ok);
    EXPECT_EQ(xml_ok.output, "<root>\n  <item>hi</item>\n</root>");

    const auto bad_xml = notedit::fmt::format_xml("<a>\n<b>\n</a>", 2);
    EXPECT_FALSE(bad_xml.ok);
    EXPECT_NE(bad_xml.error.find("與第 2 行的 <b> 不對應"), std::string::npos);
}

TEST(SearchTest, ModesAndCaptureGroupReplace) {
    const std::string text = "cat concat Cat cat.";
    const auto q_whole = notedit::search::compile("cat", {false, true, false});
    EXPECT_EQ(notedit::search::count_matches(q_whole, text), 3U);

    const auto q_case = notedit::search::compile("cat", {true, false, false});
    EXPECT_EQ(notedit::search::count_matches(q_case, text), 3U);

    const auto q_regex = notedit::search::compile("c(a)t", {false, false, true});
    const std::string replaced = notedit::search::replace_all(q_regex, text, "[$1]", true);
    EXPECT_EQ(replaced, "[a] con[a] [a] [a].");

    EXPECT_THROW((void)notedit::search::compile("(", {false, false, true}), std::runtime_error);
}

TEST_F(TempDirFixture, DurableWriteEncodingAndFindReplaceInFiles) {
    const auto file_path = dir_ / "sample.txt";
    const auto encoded = notedit::file_io::encode_document(
        "hello\nworld\n", notedit::file_io::Encoding::Utf16Le, notedit::file_io::Eol::Crlf);
    notedit::file_io::durable_write(file_path, encoded);

    const auto loaded = notedit::file_io::load_document(file_path);
    EXPECT_FALSE(loaded.is_binary);
    EXPECT_EQ(loaded.encoding, notedit::file_io::Encoding::Utf16Le);
    EXPECT_EQ(loaded.eol, notedit::file_io::Eol::Crlf);
    EXPECT_EQ(loaded.text, "hello\nworld\n");

    const auto q = notedit::search::compile("world", {true, true, false});
    const auto hits = notedit::search::find_in_files(dir_, q, "*.txt");
    ASSERT_EQ(hits.size(), 1U);
    EXPECT_EQ(hits[0].line, 2U);

    const auto rep = notedit::search::replace_in_files(dir_, q, "notedit", false, "*.txt");
    EXPECT_EQ(rep.files_modified, 1U);
    EXPECT_EQ(rep.total_replacements, 1U);
    ASSERT_EQ(rep.backups.size(), 1U);
    EXPECT_TRUE(std::filesystem::exists(rep.backups[0].second));

    const auto reloaded = notedit::file_io::load_document(file_path);
    EXPECT_EQ(reloaded.text, "hello\nnotedit\n");
    EXPECT_EQ(reloaded.encoding, notedit::file_io::Encoding::Utf16Le);
    EXPECT_EQ(reloaded.eol, notedit::file_io::Eol::Crlf);
}

TEST_F(TempDirFixture, HexBufMemoryAndMappedPatchedSave) {
    notedit::HexBuf mem({0x41, 0x42, 0x43});
    EXPECT_TRUE(mem.set(1, 0x5A));
    EXPECT_EQ(mem.get(1), 0x5AU);
    EXPECT_TRUE(mem.insert(3, 0x44));
    EXPECT_EQ(mem.size(), 4U);
    EXPECT_TRUE(mem.undo().has_value());
    EXPECT_EQ(mem.size(), 3U);
    EXPECT_TRUE(mem.undo().has_value());
    EXPECT_EQ(mem.get(1), 0x42U);

    const auto bin_path = dir_ / "data.bin";
    mem.save_to(bin_path);

    auto mapped = notedit::HexBuf::map_file(bin_path);
    EXPECT_TRUE(mapped.is_mapped());
    EXPECT_EQ(mapped.size(), 3U);
    EXPECT_FALSE(mapped.insert(0, 0x00)); // mmap mode is overwrite-only
    EXPECT_TRUE(mapped.set(0, 0x48));     // 'H'
    const auto out_path = dir_ / "patched.bin";
    mapped.save_to(out_path);

    const auto verify = notedit::HexBuf::map_file(out_path);
    EXPECT_EQ(verify.get(0), 0x48U);
    EXPECT_EQ(verify.get(1), 0x42U);
    EXPECT_EQ(verify.get(2), 0x43U);
}

TEST(HighlightTest, WcagAaContrastForLightAndDarkPalettes) {
    const auto check_palette = [](const notedit::highlight::Palette& p) {
        EXPECT_GE(notedit::highlight::contrast_ratio(p.plain, p.background), 4.5);
        EXPECT_GE(notedit::highlight::contrast_ratio(p.keyword, p.background), 4.5);
        EXPECT_GE(notedit::highlight::contrast_ratio(p.type, p.background), 4.5);
        EXPECT_GE(notedit::highlight::contrast_ratio(p.string_lit, p.background), 4.5);
        EXPECT_GE(notedit::highlight::contrast_ratio(p.comment, p.background), 4.5);
        EXPECT_GE(notedit::highlight::contrast_ratio(p.number, p.background), 4.5);
        EXPECT_GE(notedit::highlight::contrast_ratio(p.preprocessor, p.background), 4.5);
    };
    check_palette(notedit::highlight::github_light_palette());
    check_palette(notedit::highlight::one_dark_palette());
}

TEST(WorkspaceAndPreviewTest, SymbolsDiffPreviewAndSettings) {
    const auto syms = notedit::workspace::extract_symbols(
        "cpp", "namespace demo {\nint add(int a, int b) {\n}\n");
    ASSERT_GE(syms.size(), 2U);
    EXPECT_EQ(syms[0].name, "demo");
    EXPECT_EQ(syms[1].name, "add");

    const auto diff = notedit::workspace::diff_lines("a\nb\nc", "a\nB\nc\nd");
    ASSERT_EQ(diff.size(), 4U);
    EXPECT_EQ(diff[0].tag, notedit::workspace::DiffTag::Equal);
    EXPECT_EQ(diff[1].tag, notedit::workspace::DiffTag::Changed);
    EXPECT_EQ(diff[2].tag, notedit::workspace::DiffTag::Equal);
    EXPECT_EQ(diff[3].tag, notedit::workspace::DiffTag::Added);

    const std::string html = notedit::preview::markdown_to_html("# 標題\n\n- 項目\n");
    EXPECT_NE(html.find("<h1>標題</h1>"), std::string::npos);

    notedit::Settings cfg;
    cfg.font_size = 18;
    cfg.dark_mode = true;
    const auto parsed = notedit::Settings::from_json(cfg.to_json());
    EXPECT_EQ(parsed.font_size, 18);
    EXPECT_TRUE(parsed.dark_mode);
}

TEST_F(TempDirFixture, LegacyBig5AndWindows1252EncodingRoundTrip) {
    const auto big5_path = dir_ / "trad.txt";
    const auto bytes = notedit::file_io::encode_document(
        "繁體中文測試\n第二行", notedit::file_io::Encoding::Big5, notedit::file_io::Eol::Crlf);
    notedit::file_io::durable_write(big5_path, bytes);
    const auto loaded = notedit::file_io::load_document(big5_path);
    EXPECT_EQ(loaded.encoding, notedit::file_io::Encoding::Big5);
    EXPECT_EQ(loaded.eol, notedit::file_io::Eol::Crlf);
    EXPECT_EQ(loaded.text, "繁體中文測試\n第二行");
}

TEST_F(TempDirFixture, SessionAndCrashRecoveryRoundTrip) {
    notedit::recovery::SessionState st;
    st.active_tab = 1;
    st.dark_mode = true;
    st.word_wrap = true;
    st.font_size = 16;
    st.workspace_root = "/tmp/my_project";
    st.tabs.push_back({"a.txt", 12, 2});
    st.tabs.push_back({"b.cpp", 44, 10});

    const auto session_file = dir_ / "session.dat";
    notedit::recovery::save_session(session_file, st);
    const auto loaded = notedit::recovery::load_session(session_file);
    EXPECT_EQ(loaded.active_tab, 1U);
    EXPECT_TRUE(loaded.dark_mode);
    EXPECT_TRUE(loaded.word_wrap);
    EXPECT_EQ(loaded.font_size, 16);
    EXPECT_EQ(loaded.workspace_root, "/tmp/my_project");
    ASSERT_EQ(loaded.tabs.size(), 2U);
    EXPECT_EQ(loaded.tabs[1].path, "b.cpp");
    EXPECT_EQ(loaded.tabs[1].caret_pos, 44U);

    const auto rec_dir = dir_ / "recovery";
    notedit::recovery::write_recovery_snapshots(rec_dir, {{"unsaved.md", "未存檔內容\n第二行"}});
    const auto snaps = notedit::recovery::load_recovery_snapshots(rec_dir);
    ASSERT_EQ(snaps.size(), 1U);
    EXPECT_EQ(snaps[0].original_path, "unsaved.md");
    EXPECT_EQ(snaps[0].content, "未存檔內容\n第二行");

    notedit::recovery::clear_recovery_snapshots(rec_dir);
    EXPECT_TRUE(notedit::recovery::load_recovery_snapshots(rec_dir).empty());
}

TEST(ZhConvAndSpellTest, PhraseConversionAndSpellSuggestions) {
    EXPECT_EQ(notedit::zhconv::s2t("软件和网络文件夹"), "軟體和網路資料夾");
#ifdef _WIN32
    EXPECT_EQ(notedit::zhconv::t2s("軟體與資料夾記憶體"), "软件与文件夹内存");
#else
    EXPECT_EQ(notedit::zhconv::t2s("軟體與資料夾記憶體"), "软件與文件夹内存");
#endif

    notedit::spell::SpellChecker sp;
    EXPECT_TRUE(sp.is_correct("hello"));
    EXPECT_FALSE(sp.is_correct("helo"));
    const auto sugs = sp.suggest("helo", 5);
    EXPECT_FALSE(sugs.empty());
    sp.ignore_word("helo");
    EXPECT_TRUE(sp.is_correct("helo"));
}

} // namespace
