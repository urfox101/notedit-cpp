// Manual demo for src/win32_dialogs*.cpp. Not part of the CMake build.
//
// Build (from the repository root, MinGW-w64 g++):
//   g++ -std=c++20 -O1 -Wall -Wextra -Wpedantic -Wconversion -D_WIN32_WINNT=0x0A00 -DUNICODE -D_UNICODE -Iinclude -mwindows -static -static-libgcc -static-libstdc++ tests/manual/dialogs_demo.cpp src/win32_dialogs_base.cpp src/win32_dialogs_find.cpp src/win32_dialogs_simple.cpp src/win32_dialogs_lists.cpp src/win32_dialogs_prefs.cpp -o dialogs_demo.exe -lcomctl32 -lcomdlg32 -lgdi32 -lshell32 -ldwmapi -ladvapi32 -luser32 -lole32 -luuid
//
// One button per dialog; every callback / result is appended to the list box. The
// "深色" check box switches all dialogs (and the demo window title bar) to dark mode.
// The demo has a manifest-less process, so it calls SetProcessDpiAwarenessContext itself.
#include <windows.h>
#include <commctrl.h>

#include <string>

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
    ID_PREFS,
    ID_WINDOWS,
    ID_ABOUT,
    ID_RUN,
    ID_MACRO,
    ID_SHORTCUTS,
    ID_SUMMARY,
};

HWND g_main = nullptr;
HWND g_log = nullptr;
FindReplaceDialog g_find;
PreferencesModel g_prefs;
std::vector<std::wstring> g_run_history{L"notepad.exe $(FULL_CURRENT_PATH)", L"cmd /k cd /d $(CURRENT_DIRECTORY)"};
std::wstring g_run_cmd;
ColumnEditorResult g_col;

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
                (r.in_selection ? L" insel" : L"") + (r.bookmark_line ? L" bkmk" : L"") + L" filt='" + r.filters +
                L"' dir='" + r.directory + L"'");
            g_find.set_status(r.find_what.empty() ? L"未找到: (空)" : L"找到 3 個符合 (示範)",
                              r.find_what.empty() ? StatusKind::NotFound : StatusKind::Success);
        });
        g_find.set_find_history({L"foo", L"bar"});
        g_find.set_filter_history({L"*.*", L"*.cpp;*.hpp"});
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
    default: break;
    }
    (void)d;
}

LRESULT CALLBACK wnd_proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_COMMAND:
        if (LOWORD(wp) >= ID_FIND && HIWORD(wp) == BN_CLICKED) run_dialog(LOWORD(wp));
        if (LOWORD(wp) == ID_DARK) {
            g_find.set_dark(dark());
            const BOOL v = dark() ? TRUE : FALSE;
            ::DwmSetWindowAttributeStub(h, v);
        }
        return 0;
    case WM_DESTROY: ::PostQuitMessage(0); return 0;
    default: return ::DefWindowProcW(h, m, wp, lp);
    }
}

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    (void)inst;
    return 0;
}
