// Manual demo for the Preferences and Windows dialogs. Not part of the CMake build.
//
// Build (from the repository root, MinGW-w64 g++):
//   g++ -std=c++20 -O1 -Wall -Wextra -Wpedantic -Wconversion -D_WIN32_WINNT=0x0A00 -DUNICODE -D_UNICODE -Iinclude -mwindows -municode -static -static-libgcc -static-libstdc++ tests/manual/dialogs2_demo.cpp src/win32_dialogs_base.cpp src/win32_dialogs_prefs.cpp src/win32_dialogs_windows.cpp -o dialogs2_demo.exe -lcomctl32 -lcomdlg32 -lgdi32 -lshell32 -ldwmapi -luser32
//
// Command line: "prefs" | "prefs-dark" | "windows" | "windows-dark" (optional "page=N" for prefs).
// Without arguments a small window offers both dialogs and a 深色 check box. Callbacks
// are logged to the list box (and to OutputDebugString).
#include <windows.h>
#include <commctrl.h>

#include <algorithm>
#include <string>
#include <vector>

#include "notedit/win32_dialogs.hpp"

using namespace notedit::win32::dialogs;

namespace {

enum : int { ID_LOG = 1, ID_DARK, ID_PREFS, ID_WINDOWS };

HWND g_main = nullptr;
HWND g_log = nullptr;
PreferencesModel g_prefs;
std::vector<WindowEntry> g_docs = {
    {1, L"main.cpp", L"C:\\src\\app\\main.cpp", L"C++ source file", 12345, true},
    {2, L"README.md", L"C:\\src\\app\\README.md", L"Markdown", 2048, false},
    {3, L"new 1", L"", L"Normal text file", 0, true},
    {4, L"build.ninja", L"C:\\src\\app\\build\\build.ninja", L"Normal text file", 987654, false, true},
    {5, L"style.css", L"C:\\src\\web\\style.css", L"CSS", 4321, false},
};

void log(const std::wstring& s) {
    ::OutputDebugStringW((s + L"\n").c_str());
    if (!g_log) return;
    const LRESULT i = ::SendMessageW(g_log, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(s.c_str()));
    ::SendMessageW(g_log, LB_SETTOPINDEX, static_cast<WPARAM>(i), 0);
}

bool dark_checked() { return g_main && ::SendDlgItemMessageW(g_main, ID_DARK, BM_GETCHECK, 0, 0) == BST_CHECKED; }

void open_prefs(HWND owner, bool dark, int page) {
    PreferencesHost host;
    host.theme_names = {L"Notepad++ 預設", L"Notepad++ 深色", L"GitHub Light", L"One Dark"};
    if (g_prefs.theme.empty()) g_prefs.theme = g_prefs.dark_mode ? L"Notepad++ 深色" : L"Notepad++ 預設";
    host.languages = {L"Normal text", L"C++", L"Python", L"Markdown"};
    host.initial_page = page;
    host.on_apply = [](const PreferencesModel& m) {
        // Like the real host: a light/dark toggle switches to the matching theme variant.
        static const std::pair<const wchar_t*, const wchar_t*> pairs[] = {{L"Notepad++ 預設", L"Notepad++ 深色"},
                                                                         {L"GitHub Light", L"One Dark"}};
        for (const auto& [light, darkv] : pairs) {
            if (m.dark_mode && g_prefs.theme == light) g_prefs.theme = darkv;
            if (!m.dark_mode && g_prefs.theme == darkv) g_prefs.theme = light;
        }
        log(L"apply: dark=" + std::to_wstring(m.dark_mode) + L" theme=" + m.theme + L" tab=" +
            std::to_wstring(m.tab_width) + L" eol=" + std::to_wstring(static_cast<int>(m.new_doc_eol)) + L" font=" +
            m.font_name + L" " + std::to_wstring(m.font_points));
    };
    host.on_shell_integration = [](bool install) { log(install ? L"shell: install" : L"shell: remove"); };
    const bool changed = show_preferences(owner, g_prefs, host, dark);
    log(changed ? L"preferences: changed" : L"preferences: unchanged");
}

std::wstring ids_text(const std::vector<std::uintptr_t>& ids) {
    std::wstring s;
    for (auto id : ids) s += std::to_wstring(id) + L" ";
    return s;
}

void open_windows(HWND owner, bool dark) {
    WindowsDialogHost host;
    host.list_documents = [] { return g_docs; };
    host.activate = [](std::uintptr_t id) { log(L"activate " + std::to_wstring(id)); };
    host.save = [](const std::vector<std::uintptr_t>& ids) {
        log(L"save " + ids_text(ids));
        for (auto& d : g_docs)
            if (std::find(ids.begin(), ids.end(), d.id) != ids.end()) d.modified = false;
    };
    host.close = [](const std::vector<std::uintptr_t>& ids) {
        log(L"close " + ids_text(ids));
        std::erase_if(g_docs, [&](const WindowEntry& d) { return std::find(ids.begin(), ids.end(), d.id) != ids.end(); });
    };
    host.sort_tabs = [](WindowsSortKey k, bool asc) {
        log(L"sort_tabs key=" + std::to_wstring(static_cast<int>(k)) + (asc ? L" asc" : L" desc"));
        std::stable_sort(g_docs.begin(), g_docs.end(), [k, asc](const WindowEntry& a, const WindowEntry& b) {
            bool lt = false;
            bool gt = false;
            switch (k) {
            case WindowsSortKey::Name: lt = a.name < b.name; gt = b.name < a.name; break;
            case WindowsSortKey::Path: lt = a.path < b.path; gt = b.path < a.path; break;
            case WindowsSortKey::Type: lt = a.type < b.type; gt = b.type < a.type; break;
            case WindowsSortKey::Size: lt = a.size < b.size; gt = b.size < a.size; break;
            }
            return asc ? lt : gt;
        });
    };
    show_windows_dialog(owner, host, dark);
}

LRESULT CALLBACK wnd_proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_COMMAND:
        if (HIWORD(wp) == BN_CLICKED && LOWORD(wp) == ID_PREFS) open_prefs(h, dark_checked(), 0);
        if (HIWORD(wp) == BN_CLICKED && LOWORD(wp) == ID_WINDOWS) open_windows(h, dark_checked());
        return 0;
    case WM_DESTROY: ::PostQuitMessage(0); return 0;
    default: return ::DefWindowProcW(h, m, wp, lp);
    }
}

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmd, int show) {
    ::SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    // No manifest: borrow shell32's Common Controls v6 manifest as the process default.
    ACTCTXW act{};
    act.cbSize = sizeof(act);
    act.dwFlags = ACTCTX_FLAG_RESOURCE_NAME_VALID | ACTCTX_FLAG_SET_PROCESS_DEFAULT;
    act.lpSource = L"shell32.dll";
    act.lpResourceName = MAKEINTRESOURCEW(124);
    ::CreateActCtxW(&act);
    INITCOMMONCONTROLSEX icc{static_cast<DWORD>(sizeof(INITCOMMONCONTROLSEX)), ICC_WIN95_CLASSES | ICC_STANDARD_CLASSES};
    ::InitCommonControlsEx(&icc);

    const std::wstring args = cmd ? cmd : L"";
    int page = 0;
    if (const auto p = args.find(L"page="); p != std::wstring::npos) page = _wtoi(args.c_str() + p + 5);
    const bool dark = args.find(L"dark") != std::wstring::npos;
    g_prefs.dark_mode = dark;
    if (args.rfind(L"prefs", 0) == 0) {
        open_prefs(nullptr, dark, page);
        return 0;
    }
    if (args.rfind(L"windows", 0) == 0) {
        open_windows(nullptr, dark);
        return 0;
    }

    WNDCLASSW wc{};
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = inst;
    wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"NotEditDialogs2Demo";
    ::RegisterClassW(&wc);
    g_main = ::CreateWindowExW(0, wc.lpszClassName, L"dialogs2 demo", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                               640, 420, nullptr, nullptr, inst, nullptr);
    auto mk = [&](const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id) {
        return ::CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, g_main,
                                 reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), inst, nullptr);
    };
    mk(L"BUTTON", L"偏好設定…", BS_PUSHBUTTON | WS_TABSTOP, 10, 10, 120, 28, ID_PREFS);
    mk(L"BUTTON", L"視窗…", BS_PUSHBUTTON | WS_TABSTOP, 140, 10, 120, 28, ID_WINDOWS);
    mk(L"BUTTON", L"深色", BS_AUTOCHECKBOX | WS_TABSTOP, 280, 14, 80, 20, ID_DARK);
    g_log = mk(L"LISTBOX", L"", WS_BORDER | WS_VSCROLL | LBS_NOINTEGRALHEIGHT, 10, 50, 600, 310, ID_LOG);
    ::ShowWindow(g_main, show);

    MSG msg;
    while (::GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (::IsDialogMessageW(g_main, &msg)) continue;
        ::TranslateMessage(&msg);
        ::DispatchMessageW(&msg);
    }
    return 0;
}
