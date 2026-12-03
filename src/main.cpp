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
#include "notedit/textops.hpp"
#include "notedit/version.hpp"
#include "notedit/workspace.hpp"

#ifdef _WIN32
#include "notedit/win32_ai.hpp"
#include "notedit/win32_gui.hpp"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
// clang-format off
#include <windows.h>
#include <shellapi.h>
// clang-format on
#endif

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

#if !defined(_WIN32) && defined(NOTEDIT_HAS_CURSES)
#include <clocale>
#include <ncurses.h>
#endif

namespace {

void print_usage() {
    std::cout << "NotEdit C++20 (v" NOTEDIT_VERSION_STR ") — 現代 C++20 原生視窗版\n"
              << "用法：\n"
              << "  notedit [檔案...]                   啟動原生 Windows GUI（Linux 則啟用 TUI）\n"
              << "  notedit --version                   顯示版本資訊\n"
              << "  notedit --smoke-test                執行核心自我檢查並退出\n"
              << "  notedit --install-shell             安裝 Windows 檔案總管右鍵選單 (HKCU)\n"
              << "  notedit --uninstall-shell           移除 Windows 檔案總管右鍵選單\n"
              << "  notedit --word-count <檔案>         計算字數與中日韓字元統計\n"
              << "  notedit --format-json <檔案>        格式化 JSON 檔案\n"
              << "  notedit --minify-json <檔案>        壓縮 JSON 檔案\n"
              << "  notedit --format-xml <檔案>         格式化 XML 檔案\n"
              << "  notedit --symbols <檔案>            擷取函式／符號清單\n"
              << "  notedit --diff <檔案A> <檔案B>      比較兩個檔案差異\n"
              << "  notedit --hex <檔案>                以十六進位檢視檔案（前 32 列）\n"
              << "  notedit --find <樣式> <目錄>        在目錄中搜尋文字\n"
              << "  notedit --preview-md <檔案>         將 Markdown 轉為預覽 HTML\n";
}

int run_smoke_test() {
    notedit::TextBuffer buf("甲\n乙\n丙");
    const auto inv = notedit::bookmarks::invert(buf, {1});
    if (inv.size() != 2 || !inv.contains(0) || !inv.contains(2)) {
        std::cerr << "smoke-test failed: bookmarks\n";
        return 1;
    }
    const auto sorted = notedit::textops::reorder_lines("file10\nfile2\nfile1\n",
                                                        notedit::textops::LineOrder::Natural);
    if (sorted != "file1\nfile2\nfile10\n") {
        std::cerr << "smoke-test failed: natural sort\n";
        return 1;
    }
    const auto light = notedit::highlight::github_light_palette();
    if (notedit::highlight::contrast_ratio(light.comment, light.background) < 4.5) {
        std::cerr << "smoke-test failed: WCAG AA contrast\n";
        return 1;
    }
    std::cout << "notedit-cpp smoke-test: OK\n";
    return 0;
}

#if !defined(_WIN32) && defined(NOTEDIT_HAS_CURSES)
int run_tui(const std::filesystem::path& file_path) {
    std::setlocale(LC_ALL, "");
    notedit::file_io::LoadedDocument doc;
    if (!file_path.empty() && std::filesystem::exists(file_path)) {
        doc = notedit::file_io::load_document(file_path);
    }
    notedit::TextBuffer buf(doc.text);
    const std::string lang = notedit::highlight::detect_language(file_path.filename().string());

    initscr();
    raw();
    keypad(stdscr, TRUE);
    noecho();

    std::size_t top_line = 0;
    bool hex_mode = doc.is_binary;
    bool running = true;

    while (running) {
        erase();
        const int max_y = getmaxy(stdscr);
        const int max_x = getmaxx(stdscr);
        const int view_rows = std::max(1, max_y - 2);

        if (hex_mode && !file_path.empty() && std::filesystem::exists(file_path)) {
            const auto hex = notedit::HexBuf::map_file(file_path);
            for (int r = 0; r < view_rows; ++r) {
                const auto offset =
                    (top_line + static_cast<std::size_t>(r)) * notedit::kHexRowWidth;
                if (offset >= hex.size()) {
                    break;
                }
                mvaddnstr(r, 0, hex.format_row(offset).c_str(), max_x - 1);
            }
        } else {
            for (int r = 0; r < view_rows; ++r) {
                const std::size_t line_idx = top_line + static_cast<std::size_t>(r);
                if (line_idx >= buf.line_count()) {
                    break;
                }
                const std::string line_str =
                    std::to_string(line_idx + 1) + " │ " + std::string(buf.line_text(line_idx));
                mvaddnstr(r, 0, line_str.c_str(), max_x - 1);
            }
        }

        const std::string status =
            " NotEdit C++20 | " + (file_path.empty() ? std::string("未命名") : file_path.string()) +
            " | " + lang + " | 行數:" + std::to_string(buf.line_count()) + " | " +
            std::string(notedit::file_io::eol_label(doc.eol)) + " | " +
            std::string(notedit::file_io::encoding_label(doc.encoding)) +
            " | [q:離開 h:十六進位 上/下:捲動] ";
        attron(A_REVERSE);
        mvaddnstr(max_y - 1, 0, status.c_str(), max_x - 1);
        attroff(A_REVERSE);
        refresh();

        const int ch = getch();
        if (ch == 'q' || ch == 17) {
            running = false;
        } else if (ch == 'h') {
            hex_mode = !hex_mode;
        } else if (ch == KEY_DOWN && top_line + 1 < buf.line_count()) {
            ++top_line;
        } else if (ch == KEY_UP && top_line > 0) {
            --top_line;
        } else if (ch == KEY_NPAGE) {
            top_line = std::min(buf.line_count() > 0 ? buf.line_count() - 1 : 0,
                                top_line + static_cast<std::size_t>(view_rows));
        } else if (ch == KEY_PPAGE) {
            top_line = (top_line > static_cast<std::size_t>(view_rows))
                           ? (top_line - static_cast<std::size_t>(view_rows))
                           : 0;
        }
    }

    endwin();
    return 0;
}
#endif

int run_app(const std::vector<std::string>& args) {
    if (!args.empty() && (args[0] == "--help" || args[0] == "-h")) {
        print_usage();
        return 0;
    }
    if (!args.empty() && (args[0] == "--version" || args[0] == "-v")) {
        std::cout << "NotEdit C++20 v" NOTEDIT_VERSION_STR "\n";
        return 0;
    }
    if (!args.empty() && args[0] == "--smoke-test") {
        return run_smoke_test();
    }
#ifdef _WIN32
    if (!args.empty() && args[0] == "--install-shell") {
        std::string err;
        if (!notedit::win32::install_shell_context_menu(err)) {
            std::cerr << "安裝失敗：" << err << '\n';
            return 1;
        }
        return 0;
    }
    if (!args.empty() && args[0] == "--uninstall-shell") {
        std::string err;
        if (!notedit::win32::uninstall_shell_context_menu(err)) {
            std::cerr << "移除失敗：" << err << '\n';
            return 1;
        }
        return 0;
    }
#endif
    if (!args.empty() && args[0] == "--word-count" && args.size() >= 2) {
        const auto doc = notedit::file_io::load_document(std::filesystem::path(args[1]));
        const auto st = notedit::textops::word_count(doc.text);
        std::cout << "字數：" << st.words << "\n字元（含空白）：" << st.chars_with_spaces
                  << "\n字元（不含空白）：" << st.chars_no_spaces << "\n中日韓字元："
                  << st.cjk_chars << "\n行數：" << st.lines << "\n位元組：" << st.bytes << '\n';
        return 0;
    }
    if (!args.empty() && (args[0] == "--format-json" || args[0] == "--minify-json") &&
        args.size() >= 2) {
        const auto doc = notedit::file_io::load_document(std::filesystem::path(args[1]));
        const auto res = notedit::fmt::format_json(
            doc.text, args[0] == "--format-json" ? std::optional<std::size_t>{2} : std::nullopt);
        if (!res.ok) {
            std::cerr << res.error << '\n';
            return 1;
        }
        std::cout << res.output << '\n';
        return 0;
    }
    if (!args.empty() && args[0] == "--format-xml" && args.size() >= 2) {
        const auto doc = notedit::file_io::load_document(std::filesystem::path(args[1]));
        const auto res = notedit::fmt::format_xml(doc.text, 2);
        if (!res.ok) {
            std::cerr << res.error << '\n';
            return 1;
        }
        std::cout << res.output << '\n';
        return 0;
    }
    if (!args.empty() && args[0] == "--symbols" && args.size() >= 2) {
        const std::filesystem::path path(args[1]);
        const auto doc = notedit::file_io::load_document(path);
        const std::string lang = notedit::highlight::detect_language(path.filename().string());
        for (const auto& sym : notedit::workspace::extract_symbols(lang, doc.text)) {
            std::cout << "L" << (sym.line + 1) << "  " << std::string(sym.depth * 2, ' ')
                      << sym.name << '\n';
        }
        return 0;
    }
    if (!args.empty() && args[0] == "--diff" && args.size() >= 3) {
        const auto left = notedit::file_io::load_document(std::filesystem::path(args[1]));
        const auto right = notedit::file_io::load_document(std::filesystem::path(args[2]));
        for (const auto& row : notedit::workspace::diff_lines(left.text, right.text)) {
            char tag = ' ';
            if (row.tag == notedit::workspace::DiffTag::Added) {
                tag = '+';
            } else if (row.tag == notedit::workspace::DiffTag::Deleted) {
                tag = '-';
            } else if (row.tag == notedit::workspace::DiffTag::Changed) {
                tag = '~';
            }
            std::cout << tag << ' ' << row.left_line << ":" << row.right_line << " | "
                      << (row.tag == notedit::workspace::DiffTag::Added ? row.right_text
                                                                        : row.left_text)
                      << '\n';
        }
        return 0;
    }
    if (!args.empty() && args[0] == "--hex" && args.size() >= 2) {
        const auto hex = notedit::HexBuf::map_file(std::filesystem::path(args[1]));
        const std::uint64_t rows = std::min<std::uint64_t>(32, (hex.size() + 15) / 16);
        for (std::uint64_t r = 0; r < rows; ++r) {
            std::cout << hex.format_row(r * notedit::kHexRowWidth) << '\n';
        }
        return 0;
    }
    if (!args.empty() && args[0] == "--find" && args.size() >= 3) {
        const auto q = notedit::search::compile(args[1], {});
        const auto hits = notedit::search::find_in_files(std::filesystem::path(args[2]), q);
        for (const auto& hit : hits) {
            std::cout << hit.path.string() << ":" << hit.line << ":" << hit.col << ": "
                      << hit.preview << '\n';
        }
        return 0;
    }
    if (!args.empty() && args[0] == "--preview-md" && args.size() >= 2) {
        const auto doc = notedit::file_io::load_document(std::filesystem::path(args[1]));
        std::cout << notedit::preview::markdown_to_html(doc.text);
        return 0;
    }

#ifdef _WIN32
    bool new_instance = false;
    std::vector<std::filesystem::path> files;
    files.reserve(args.size());
    for (const auto& a : args) {
        if (a == "--new-instance") {
            new_instance = true;
        } else if (!a.empty() && a[0] != '-') {
            files.emplace_back(a);
        }
    }
    // Preferences > 其他 > 單一實例 (Settings::single_instance, default on).
    const bool single_instance =
        notedit::Settings::load(notedit::recovery::default_config_dir() / "settings.json")
            .single_instance;
    if (!new_instance && single_instance &&
        notedit::win32::try_forward_to_existing_instance(files)) {
        return 0;
    }
    return notedit::win32::run_gui(files);
#elif defined(NOTEDIT_HAS_CURSES)
    if (args.empty()) {
        print_usage();
        return 0;
    }
    return run_tui(std::filesystem::path(args[0]));
#else
    print_usage();
    return 0;
#endif
}

} // namespace

int main(int argc, char* argv[]) {
    try {
        std::vector<std::string> args;
        args.reserve(static_cast<std::size_t>(argc));
        for (int i = 1; i < argc; ++i) {
            args.emplace_back(argv[i]);
        }
        return run_app(args);
    } catch (const std::exception& e) {
        std::cerr << "錯誤：" << e.what() << '\n';
        return 1;
    }
}
