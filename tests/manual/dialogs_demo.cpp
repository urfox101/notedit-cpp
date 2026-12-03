// Manual demo for src/win32_dialogs*.cpp. Not part of the CMake build.
//
// Build (from the repository root, MinGW-w64 g++):
//   g++ -std=c++20 -O1 -Wall -Wextra -Wpedantic -Wconversion -D_WIN32_WINNT=0x0A00 -DUNICODE -D_UNICODE -Iinclude -Isrc -mwindows -municode -static -static-libgcc -static-libstdc++ tests/manual/dialogs_demo.cpp src/win32_dialogs_base.cpp src/win32_dialogs_find.cpp src/win32_dialogs_simple.cpp -o dialogs_demo.exe -lcomctl32 -lcomdlg32 -lgdi32 -lshell32 -ldwmapi -ladvapi32 -luser32 -lole32 -luuid
//
// One button per dialog; every callback / result is appended to the list box. The
// "深色" check box switches all dialogs (and the demo window title bar) to dark mode.
// Command line: `--auto <name>` opens one dialog right away (find, replace, fif, mark,
// goto, input, column, about, run, macro, shortcuts, summary) for screenshots.
// The demo has a manifest-less process, so it calls SetProcessDpiAwarenessContext itself.
#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>

#include <string>
#include <vector>

#include "notedit/win32_dialogs.hpp"

using namespace notedit::win32::dialogs;

namespace {

enum : int {
    ID_LOG = 1,
    ID_DARK,
    ID_FIND,
    ID_REPLACE,
    ID_FIF,
    ID_MARK,
    ID_GOTO,
    ID_INPUT,
    ID_COLUMN,
    ID_ABOUT,
    ID_RUN,
    ID_MACRO,
    ID_SHORTCUTS,
    ID_SUMMARY,
    ID_LAST,
};

HWND g_main = nullptr;
HWND g_log = nullptr;
FindReplaceDialog g_find;
std::vector<std::wstring> g_run_history{L"notepad.exe $(FULL_CURRENT_PATH)", L"cmd /k cd /d $(CURRENT_DIRECTORY)"};
std::wstring g_run_cmd;
ColumnEditorResult g_col;
RunMacroChoice g_macro;

bool dark() { return ::SendDlgItemMessageW(g_main, ID_DARK, BM_GETCHECK, 0, 0) == BST_CHECKED; }

void log(const std::wstring& s) {
    const LRESULT i = ::SendMessageW(g_log, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(s.c_str()));
    ::SendMessageW(g_log, LB_SETTOPINDEX, static_cast<WPARAM>(i), 0);
}

const wchar_t* action_name(FindAction a) {
    switch (a) {
    case FindAction::FindNext: return L"FindNext";
    case FindAction::Count: return L"Count";
    case FindAction::FindAllCurrent: return L"FindAllCurrent";
    case FindAction::FindAllOpenDocs: return L"FindAllOpenDocs";
    case FindAction::Replace: return L"Replace";
    case FindAction::ReplaceAll: return L"ReplaceAll";
    case FindAction::ReplaceAllOpenDocs: return L"ReplaceAllOpenDocs";
    case FindAction::FindInFiles: return L"FindInFiles";
    case FindAction::ReplaceInFiles: return L"ReplaceInFiles";
    case FindAction::MarkAll: return L"MarkAll";
    case FindAction::ClearMarks: return L"ClearMarks";
    case FindAction::CopyMarked: return L"CopyMarked";
    }
    return L"?";
}

void open_find(FindTab t) {
    if (!g_find.hwnd()) {
        g_find.create(g_main);
        g_find.set_callback([](const FindRequest& r) {
            log(std::wstring(action_name(r.action)) + L" find='" + r.find_what + L"' repl='" + r.replace_with +
                L"' mode=" + std::to_wstring(static_cast<int>(r.mode)) + (r.backward ? L" back" : L"") +
                (r.match_case ? L" case" : L"") + (r.whole_word ? L" word" : L"") + (r.wrap ? L" wrap" : L"") +
                (r.in_selection ? L" insel" : L"") + (r.bookmark_line ? L" bkmk" : L"") +
                (r.purge_first ? L" purge" : L"") + (r.recursive ? L" rec" : L"") +
                (r.include_hidden ? L" hidden" : L"") + L" filt='" + r.filters + L"' dir='" + r.directory + L"'");
            g_find.set_status(r.find_what.empty() ? L"未找到: (空)" : L"找到 3 個符合 (示範)",
                              r.find_what.empty() ? StatusKind::NotFound : StatusKind::Success);
        });
        g_find.set_find_history({L"foo", L"bar"});
        g_find.set_filter_history({L"*.*", L"*.cpp;*.hpp"});
        g_find.set_filters(L"*.*");
        g_find.set_directory(L"C:\\Windows");
        g_find.set_status(L"就緒", StatusKind::Info);
    }
    g_find.set_dark(dark());
    g_find.show(t, L"sample");
}

void run_dialog(int id) {
    const bool d = dark();
    switch (id) {
    case ID_FIND: open_find(FindTab::Find); break;
    case ID_REPLACE: open_find(FindTab::Replace); break;
    case ID_FIF: open_find(FindTab::FindInFiles); break;
    case ID_MARK: open_find(FindTab::Mark); break;
    case ID_GOTO: {
        GoToRequest r;
        r.current_line = 42;
        r.max_line = 1200;
        r.current_offset = 1234;
        r.max_offset = 56789;
        if (auto res = show_goto(g_main, r, d))
            log(L"GoTo mode=" + std::to_wstring(static_cast<int>(res->mode)) + L" value=" + std::to_wstring(res->value));
        else
            log(L"GoTo cancelled");
        break;
    }
    case ID_INPUT: {
        InputBoxOptions o;
        o.title = L"重新命名";
        o.prompt = L"新名稱(&N):";
        o.initial = L"new 1";
        o.validate = [](const std::wstring& s) { return s.empty() ? std::wstring(L"名稱不可為空白") : std::wstring(); };
        if (auto res = show_input_box(g_main, o, d))
            log(L"Input '" + *res + L"'");
        else
            log(L"Input cancelled");
        break;
    }
    case ID_COLUMN: {
        if (auto res = show_column_editor(g_main, g_col, d)) {
            g_col = *res;
            std::wstring s = L"Column:";
            for (const auto& x : format_column_numbers(*res, 6)) s += L" [" + x + L"]";
            log(s);
        } else {
            log(L"Column cancelled");
        }
        break;
    }
    case ID_ABOUT: {
        AboutInfo a;
        a.icon = ::LoadIconW(nullptr, IDI_INFORMATION);
        a.app_name = L"NotEdit";
        a.version = L"版本 1.0.0 (64 位元)";
        a.build_info = L"建置時間: " __DATE__ L" " __TIME__ L"\nMinGW-w64 GCC";
        a.license_text = L"MIT License\n\nCopyright (c) NotEdit contributors\n\nPermission is hereby granted, free of "
                         L"charge, to any person obtaining a copy of this software ...";
        a.url = L"https://example.com/notedit";
        show_about(g_main, a, d);
        log(L"About closed");
        break;
    }
    case ID_RUN: {
        if (show_run_dialog(g_main, g_run_cmd, g_run_history, d)) {
            RunVariables v;
            v.full_current_path = L"C:\\src\\demo\\main.cpp";
            v.current_word = L"word";
            v.current_line = 10;
            v.current_column = 4;
            v.notedit_directory = L"C:\\NotEdit";
            log(L"Run '" + g_run_cmd + L"' -> '" + expand_run_variables(g_run_cmd, v) + L"'");
        } else {
            log(L"Run cancelled");
        }
        break;
    }
    case ID_MACRO: {
        if (auto res = show_run_macro_dialog(g_main, {L"目前錄製的巨集", L"Trim Trailing Space and Save"}, g_macro, d)) {
            g_macro = *res;
            log(L"Macro idx=" + std::to_wstring(res->macro_index) + L" times=" + std::to_wstring(res->times) +
                (res->until_end_of_file ? L" eof" : L""));
        } else {
            log(L"Macro cancelled");
        }
        break;
    }
    case ID_SHORTCUTS: {
        std::vector<ShortcutRow> rows{{L"檔案", L"開新檔案", L"Ctrl+N"},  {L"檔案", L"開啟舊檔...", L"Ctrl+O"},
                                      {L"檔案", L"儲存", L"Ctrl+S"},      {L"編輯", L"復原", L"Ctrl+Z"},
                                      {L"編輯", L"取消復原", L"Ctrl+Y"},  {L"搜尋", L"尋找...", L"Ctrl+F"},
                                      {L"搜尋", L"找下一個", L"F3"},      {L"搜尋", L"取代...", L"Ctrl+H"},
                                      {L"檢視", L"放大", L"Ctrl+Num +"}, {L"巨集", L"開始錄製", L"Ctrl+Shift+R"}};
        for (int i = 1; i <= 60; ++i) rows.push_back({L"外掛", L"Command " + std::to_wstring(i), L""});
        show_shortcut_mapper(g_main, rows, d);
        log(L"Shortcut mapper closed");
        break;
    }
    case ID_SUMMARY: {
        show_summary(g_main,
                     {{L"完整檔案路徑", L"C:\\src\\demo\\main.cpp"},
                      {L"建立時間", L"2026-12-04 03:00:00"},
                      {L"修改時間", L"2026-12-04 04:00:00"},
                      {L"字元 (不含空白)", L"1234"},
                      {L"字數", L"321"},
                      {L"行數", L"88"},
                      {L"文件長度", L"4567 位元組"}},
                     d);
        log(L"Summary closed");
        break;
    }
    default: break;
    }
}

LRESULT CALLBACK wnd_proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_COMMAND:
        if (LOWORD(wp) == ID_DARK) {
            g_find.set_dark(dark());
            const BOOL v = dark() ? TRUE : FALSE;
            ::DwmSetWindowAttribute(h, 20, &v, sizeof(v));
        } else if (LOWORD(wp) >= ID_FIND && LOWORD(wp) < ID_LAST && HIWORD(wp) == BN_CLICKED) {
            run_dialog(LOWORD(wp));
        }
        return 0;
    case WM_DESTROY: ::PostQuitMessage(0); return 0;
    default: return ::DefWindowProcW(h, m, wp, lp);
    }
}

int auto_id(const std::wstring& n) {
    const wchar_t* names[] = {L"find", L"replace", L"fif",    L"mark",  L"goto",      L"input",  L"column",
                              L"about", L"run",    L"macro", L"shortcuts", L"summary"};
    for (int i = 0; i < static_cast<int>(std::size(names)); ++i)
        if (n == names[i]) return ID_FIND + i;
    return 0;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
    ::SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_WIN95_CLASSES | ICC_STANDARD_CLASSES};
    ::InitCommonControlsEx(&icc);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = inst;
    wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"NotEditDialogsDemo";
    ::RegisterClassExW(&wc);
    g_main = ::CreateWindowExW(0, wc.lpszClassName, L"NotEdit dialogs demo", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT,
                               CW_USEDEFAULT, 900, 640, nullptr, nullptr, inst, nullptr);
    const UINT dpi = ::GetDpiForWindow(g_main);
    auto S = [dpi](int v) { return MulDiv(v, static_cast<int>(dpi), 96); };
    HFONT font = ::CreateFontW(-MulDiv(9, static_cast<int>(dpi), 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                               CLEARTYPE_QUALITY, 0, L"Microsoft JhengHei UI");
    const wchar_t* labels[] = {L"尋找",   L"取代",  L"在檔案中尋找", L"標記",       L"移至",   L"輸入框",
                               L"行編輯器", L"關於", L"執行",         L"執行巨集多次", L"快捷鍵", L"摘要"};
    auto mk = [&](const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int hh, int id) {
        HWND c = ::CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, S(x), S(y), S(w), S(hh), g_main,
                                   reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), inst, nullptr);
        ::SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
        return c;
    };
    mk(L"BUTTON", L"深色", BS_AUTOCHECKBOX | WS_TABSTOP, 10, 10, 120, 24, ID_DARK);
    for (int i = 0; i < 12; ++i)
        mk(L"BUTTON", labels[i], BS_PUSHBUTTON | WS_TABSTOP, 10, 40 + i * 30, 120, 26, ID_FIND + i);
    g_log = mk(L"LISTBOX", L"", WS_VSCROLL | WS_HSCROLL | WS_BORDER | LBS_NOINTEGRALHEIGHT, 140, 10, 720, 560, ID_LOG);
    ::SendMessageW(g_log, LB_SETHORIZONTALEXTENT, static_cast<WPARAM>(S(3000)), 0);
    ::ShowWindow(g_main, show);

    int argc = 0;
    if (wchar_t** argv = ::CommandLineToArgvW(::GetCommandLineW(), &argc)) {
        for (int i = 1; i + 1 < argc; ++i) {
            if (std::wstring(argv[i]) == L"--dark") ::SendDlgItemMessageW(g_main, ID_DARK, BM_SETCHECK, BST_CHECKED, 0);
            if (std::wstring(argv[i]) == L"--auto")
                if (const int id = auto_id(argv[i + 1])) ::PostMessageW(g_main, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), 0);
        }
        ::LocalFree(argv);
    }

    MSG msg;
    while (::GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (g_find.pre_translate(&msg)) continue;
        ::TranslateMessage(&msg);
        ::DispatchMessageW(&msg);
    }
    ::DeleteObject(font);
    return 0;
}
