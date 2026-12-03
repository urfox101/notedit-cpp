#ifdef _WIN32

#include "notedit/win32_gui.hpp"

#include "notedit/bookmarks.hpp"
#include "notedit/buffer.hpp"
#include "notedit/file_io.hpp"
#include "notedit/fmt.hpp"
#include "notedit/hex.hpp"
#include "notedit/highlight.hpp"
#include "notedit/preview.hpp"
#include "notedit/recovery.hpp"
#include "notedit/resource_ids.hpp"
#include "notedit/search.hpp"
#include "notedit/settings.hpp"
#include "notedit/spell.hpp"
#include "notedit/textops.hpp"
#include "notedit/utf8.hpp"
#include "notedit/win32_ai.hpp"
#include "notedit/win32_svg_icons.hpp"
#include "notedit/workspace.hpp"
#include "notedit/zhconv.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
// clang-format off
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
// clang-format on

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace notedit::win32 {

namespace {

constexpr int kIdTabCtrl = 1001;
constexpr int kIdStatusBar = 1002;
constexpr int kIdCanvasLeft = 1003;
constexpr int kIdCanvasRight = 1004;
constexpr int kIdSidebar = 1005;
constexpr int kIdBottomList = 1006;
constexpr int kIdToolbar = 1007;
constexpr UINT_PTR kTimerCaret = 2001;
constexpr UINT_PTR kTimerRecovery = 2002;
constexpr UINT kMsgFifDone = WM_APP + 101;

enum class SideMode {
    None,
    Workspace,
    Functions,
};

enum Cmd : UINT {
    kCmdFileNew = 3001,
    kCmdFileOpen,
    kCmdFileOpenWorkspace,
    kCmdFileSave,
    kCmdFileSaveAs,
    kCmdFileCloseTab,
    kCmdFileCloseOthers,
    kCmdFileCopyPath,
    kCmdFileCopyName,
    kCmdFileOpenFolder,
    kCmdFileExportHtml,
    kCmdFileExit,

    kCmdEditUndo = 3101,
    kCmdEditRedo,
    kCmdEditCut,
    kCmdEditCopy,
    kCmdEditPaste,
    kCmdEditDelete,
    kCmdEditSelectAll,
    kCmdEditDupLine,
    kCmdEditDelLine,
    kCmdEditToggleComment,

    kCmdSearchFind = 3201,
    kCmdSearchReplace,
    kCmdSearchFindNext,
    kCmdSearchFindInFiles,
    kCmdSearchUndoRif,
    kCmdSearchToggleRegex,
    kCmdSearchGotoLine,
    kCmdSearchGotoBracket,
    kCmdBookmarkToggle,
    kCmdBookmarkNext,
    kCmdBookmarkInvert,
    kCmdBookmarkCopy,
    kCmdBookmarkDelete,

    kCmdXfSortNatural = 3301,
    kCmdXfSortAsc,
    kCmdXfSortDesc,
    kCmdXfReverse,
    kCmdXfUnique,
    kCmdXfDelEmpty,
    kCmdXfTrimLead,
    kCmdXfTrimTrail,
    kCmdXfFullwidth,
    kCmdXfHalfwidth,
    kCmdXfTabToSpace,
    kCmdXfSpaceToTab,
    kCmdXfJsonPretty,
    kCmdXfJsonMinify,
    kCmdXfXmlPretty,
    kCmdXfS2T,
    kCmdXfT2S,

    kCmdViewHex = 3401,
    kCmdViewDark,
    kCmdViewLineNumbers,
    kCmdViewWordWrap,
    kCmdViewTypewriter,
    kCmdViewSpellCheck,
    kCmdViewSideWorkspace,
    kCmdViewSideFunctions,
    kCmdViewBottomPanel,
    kCmdViewSplit,
    kCmdViewSwitchPane,
    kCmdViewZoomIn,
    kCmdViewZoomOut,
    kCmdViewZoomReset,

    kCmdEncUtf8 = 3451,
    kCmdEncUtf8Bom,
    kCmdEncUtf16Le,
    kCmdEncUtf16Be,
    kCmdEncBig5,
    kCmdEncGbk,
    kCmdEncShiftJis,
    kCmdEncWin1252,
    kCmdEolCrlf,
    kCmdEolLf,
    kCmdEolCr,

    kCmdToolsWordCount = 3501,
    kCmdToolsSymbols,
    kCmdToolsCompare,
    kCmdToolsDiffNext,
    kCmdToolsDiffPrev,
    kCmdToolsAiAssistant,
    kCmdToolsInstallShell,
    kCmdToolsUninstallShell,

    kCmdHelpAbout = 3601,
    kCmdSpellSuggestBase = 3700,
    kCmdSpellIgnore = 3710,
};

struct ToolbarItem {
    bool is_separator{false};
    icons::IconId icon{icons::IconId::App};
    UINT cmd{0};
    const wchar_t* tooltip{L""};
};

constexpr ToolbarItem kToolbarItems[] = {
    {false, icons::IconId::FileNew, kCmdFileNew, L"開新檔案 (Ctrl+N)"},
    {false, icons::IconId::FileOpen, kCmdFileOpen, L"開啟檔案 (Ctrl+O)"},
    {false, icons::IconId::FolderOpen, kCmdFileOpenWorkspace, L"開啟資料夾工作區"},
    {false, icons::IconId::FileSave, kCmdFileSave, L"儲存檔案 (Ctrl+S)"},
    {true, icons::IconId::App, 0, L""},
    {false, icons::IconId::Undo, kCmdEditUndo, L"復原 (Ctrl+Z)"},
    {false, icons::IconId::Redo, kCmdEditRedo, L"取消復原 (Ctrl+Y)"},
    {false, icons::IconId::Cut, kCmdEditCut, L"剪下 (Ctrl+X)"},
    {false, icons::IconId::Copy, kCmdEditCopy, L"複製 (Ctrl+C)"},
    {false, icons::IconId::Paste, kCmdEditPaste, L"貼上 (Ctrl+V)"},
    {true, icons::IconId::App, 0, L""},
    {false, icons::IconId::Search, kCmdSearchFind, L"尋找 (Ctrl+F)"},
    {false, icons::IconId::Replace, kCmdSearchReplace, L"取代 (Ctrl+H)"},
    {false, icons::IconId::FindInFiles, kCmdSearchFindInFiles, L"在檔案中尋找／取代 (Ctrl+Shift+F)"},
    {false, icons::IconId::Bookmark, kCmdBookmarkToggle, L"切換書籤 (Ctrl+F2)"},
    {true, icons::IconId::App, 0, L""},
    {false, icons::IconId::SidebarWorkspace, kCmdViewSideWorkspace, L"資料夾工作區側邊欄"},
    {false, icons::IconId::SidebarFunctions, kCmdViewSideFunctions, L"函式清單側邊欄"},
    {false, icons::IconId::SplitView, kCmdViewSplit, L"分割檢視"},
    {false, icons::IconId::HexMode, kCmdViewHex, L"十六進位模式 (Alt+H)"},
    {false, icons::IconId::WordWrap, kCmdViewWordWrap, L"自動換行"},
    {true, icons::IconId::App, 0, L""},
    {false, icons::IconId::DiffCompare, kCmdToolsCompare, L"比較兩個檔案 (並排 Diff)"},
    {false, icons::IconId::FormatCode, kCmdXfJsonPretty, L"JSON／XML 格式化"},
    {false, icons::IconId::ZhConvert, kCmdXfS2T, L"簡體 → 繁體 (台灣詞彙)"},
    {false, icons::IconId::AiAssistant, kCmdToolsAiAssistant, L"AI 文件助手 (OpenRouter) (Ctrl+Shift+A)"},
    {true, icons::IconId::App, 0, L""},
    {false, icons::IconId::ThemeDark, kCmdViewDark, L"切換深色／淺色主題"},
};

std::wstring to_wide(std::string_view utf8_str) {
    if (utf8_str.empty()) {
        return {};
    }
    const int needed = ::MultiByteToWideChar(CP_UTF8, 0, utf8_str.data(),
                                             static_cast<int>(utf8_str.size()), nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring out(static_cast<std::size_t>(needed), L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, utf8_str.data(), static_cast<int>(utf8_str.size()),
                          out.data(), needed);
    return out;
}

std::string to_utf8(std::wstring_view wide_str) {
    if (wide_str.empty()) {
        return {};
    }
    const int needed =
        ::WideCharToMultiByte(CP_UTF8, 0, wide_str.data(), static_cast<int>(wide_str.size()),
                              nullptr, 0, nullptr, nullptr);
    if (needed <= 0) {
        return {};
    }
    std::string out(static_cast<std::size_t>(needed), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, wide_str.data(), static_cast<int>(wide_str.size()),
                          out.data(), needed, nullptr, nullptr);
    return out;
}

COLORREF to_colorref(highlight::Rgb c) noexcept {
    return RGB(c.r, c.g, c.b);
}

std::wstring language_display_name(std::string_view lang) {
    if (lang == "cpp") {
        return L"C++";
    }
    if (lang == "c") {
        return L"C";
    }
    if (lang == "rust") {
        return L"Rust";
    }
    if (lang == "python") {
        return L"Python";
    }
    if (lang == "powershell") {
        return L"PowerShell";
    }
    if (lang == "javascript") {
        return L"JavaScript";
    }
    if (lang == "typescript") {
        return L"TypeScript";
    }
    if (lang == "markdown") {
        return L"Markdown";
    }
    if (lang == "json") {
        return L"JSON";
    }
    if (lang == "xml") {
        return L"XML / HTML";
    }
    if (lang == "toml") {
        return L"TOML";
    }
    if (lang == "yaml") {
        return L"YAML";
    }
    if (lang == "shell") {
        return L"Shell";
    }
    if (lang == "sql") {
        return L"SQL";
    }
    return L"純文字";
}

std::string_view line_comment_prefix(std::string_view lang) noexcept {
    if (lang == "python" || lang == "powershell" || lang == "shell" || lang == "toml" ||
        lang == "yaml") {
        return "# ";
    }
    if (lang == "sql") {
        return "-- ";
    }
    return "// ";
}

bool is_word_codepoint(char32_t cp) noexcept {
    if (cp < 0x80U) {
        return std::isalnum(static_cast<unsigned char>(cp)) != 0 || cp == U'_';
    }
    return utf8::is_cjk(cp);
}

int hex_nibble_from_wchar(wchar_t ch) noexcept {
    if (ch >= L'0' && ch <= L'9') {
        return static_cast<int>(ch - L'0');
    }
    if (ch >= L'a' && ch <= L'f') {
        return 10 + static_cast<int>(ch - L'a');
    }
    if (ch >= L'A' && ch <= L'F') {
        return 10 + static_cast<int>(ch - L'A');
    }
    return -1;
}

class GdiObjectGuard {
  public:
    explicit GdiObjectGuard(HGDIOBJ obj) noexcept : obj_(obj) {}
    ~GdiObjectGuard() noexcept {
        if (obj_ != nullptr) {
            ::DeleteObject(obj_);
        }
    }
    GdiObjectGuard(const GdiObjectGuard&) = delete;
    GdiObjectGuard& operator=(const GdiObjectGuard&) = delete;
    HGDIOBJ get() const noexcept { return obj_; }

  private:
    HGDIOBJ obj_{nullptr};
};

class SrwLockGuard {
  public:
    explicit SrwLockGuard(SRWLOCK& lock) noexcept : lock_(lock) {
        ::AcquireSRWLockExclusive(&lock_);
    }
    ~SrwLockGuard() noexcept { ::ReleaseSRWLockExclusive(&lock_); }
    SrwLockGuard(const SrwLockGuard&) = delete;
    SrwLockGuard& operator=(const SrwLockGuard&) = delete;

  private:
    SRWLOCK& lock_;
};

struct DocumentTab {
    TextBuffer buffer{};
    std::optional<HexBuf> hex_buf{};
    std::filesystem::path path{};
    file_io::Encoding encoding{file_io::Encoding::Utf8};
    file_io::Eol eol{file_io::Eol::Crlf};
    std::string language{"plain"};
    std::set<std::size_t> bookmarks{};
    std::size_t top_line{0};
    std::size_t left_col{0};
    bool hex_mode{false};
    bool hex_modified{false};
    std::uint64_t hex_pos{0};
    bool hex_low_nibble{false};
    bool hex_ascii_pane{false};

    bool is_pristine_untitled() const noexcept {
        return path.empty() && !hex_mode && !buffer.is_modified() && buffer.byte_length() == 0;
    }

    bool is_dirty() const noexcept { return hex_mode ? hex_modified : buffer.is_modified(); }

    std::wstring tab_title() const {
        const std::wstring base = path.empty() ? L"新文件" : path.filename().wstring();
        return is_dirty() ? (L"● " + base) : base;
    }
};

std::optional<std::filesystem::path> browse_folder_dialog(HWND owner) {
    BROWSEINFOW bi{};
    bi.hwndOwner = owner;
    bi.lpszTitle = L"選擇要開啟為工作區的資料夾";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE pidl = ::SHBrowseForFolderW(&bi);
    if (pidl == nullptr) {
        return std::nullopt;
    }
    wchar_t path_buf[MAX_PATH]{};
    const BOOL ok = ::SHGetPathFromIDListW(pidl, path_buf);
    ::CoTaskMemFree(pidl);
    if (ok == 0 || path_buf[0] == L'\0') {
        return std::nullopt;
    }
    return std::filesystem::path(path_buf);
}

std::optional<std::size_t> prompt_line_number(HWND parent, std::size_t max_line) {
    struct DialogState {
        std::size_t max_line{1};
        std::optional<std::size_t> result{};
        HWND edit{nullptr};
    };

    DialogState state;
    state.max_line = max_line;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = [](HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) -> LRESULT {
        auto* st = reinterpret_cast<DialogState*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lp);
            st = static_cast<DialogState*>(cs->lpCreateParams);
            ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
        }
        if (st != nullptr) {
            if (msg == WM_COMMAND) {
                const WORD id = LOWORD(wp);
                if (id == IDOK) {
                    wchar_t buf[64]{};
                    ::GetWindowTextW(st->edit, buf, static_cast<int>(std::size(buf)));
                    try {
                        const auto val = std::stoull(to_utf8(buf));
                        if (val >= 1) {
                            st->result = std::min<std::size_t>(val, st->max_line);
                        }
                    } catch (...) {
                    }
                    ::DestroyWindow(hwnd);
                    return 0;
                }
                if (id == IDCANCEL) {
                    ::DestroyWindow(hwnd);
                    return 0;
                }
            } else if (msg == WM_CLOSE) {
                ::DestroyWindow(hwnd);
                return 0;
            }
        }
        return ::DefWindowProcW(hwnd, msg, wp, lp);
    };
    wc.hInstance = ::GetModuleHandleW(nullptr);
    wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"NotEditGotoDlg";
    ::RegisterClassExW(&wc);

    RECT prc{};
    ::GetWindowRect(parent, &prc);
    constexpr int kW = 300;
    constexpr int kH = 135;
    const int x = prc.left + (prc.right - prc.left - kW) / 2;
    const int y = prc.top + (prc.bottom - prc.top - kH) / 2;

    HWND dlg = ::CreateWindowExW(WS_EX_DLGMODALFRAME, L"NotEditGotoDlg", L"跳至行 (Ctrl+G)",
                                 WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE, x, y, kW, kH,
                                 parent, nullptr, wc.hInstance, &state);
    if (dlg == nullptr) {
        return std::nullopt;
    }

    HFONT font = static_cast<HFONT>(::GetStockObject(DEFAULT_GUI_FONT));
    const std::wstring label_txt = L"輸入行號 (1 - " + std::to_wstring(max_line) + L")：";
    HWND lbl = ::CreateWindowExW(0, L"STATIC", label_txt.c_str(), WS_CHILD | WS_VISIBLE, 14, 12,
                                 260, 20, dlg, nullptr, wc.hInstance, nullptr);
    state.edit = ::CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_NUMBER, 14, 36, 258, 24,
                                   dlg, nullptr, wc.hInstance, nullptr);
    HWND ok_btn = ::CreateWindowExW(
        0, L"BUTTON", L"確定", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 114, 70, 74,
        26, dlg, reinterpret_cast<HMENU>(IDOK), wc.hInstance, nullptr);
    HWND cancel_btn = ::CreateWindowExW(
        0, L"BUTTON", L"取消", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 198, 70, 74, 26,
        dlg, reinterpret_cast<HMENU>(IDCANCEL), wc.hInstance, nullptr);
    ::SendMessageW(lbl, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    ::SendMessageW(state.edit, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    ::SendMessageW(ok_btn, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    ::SendMessageW(cancel_btn, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);

    ::EnableWindow(parent, FALSE);
    ::SetFocus(state.edit);

    MSG msg{};
    while (::IsWindow(dlg) != 0 && ::GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN) {
            ::SendMessageW(dlg, WM_COMMAND, IDOK, 0);
            continue;
        }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
            ::SendMessageW(dlg, WM_COMMAND, IDCANCEL, 0);
            continue;
        }
        ::TranslateMessage(&msg);
        ::DispatchMessageW(&msg);
    }

    ::EnableWindow(parent, TRUE);
    ::SetForegroundWindow(parent);
    return state.result;
}

struct FifParams {
    std::string needle{};
    std::string replacement{};
    std::filesystem::path root{};
    std::string glob_filter{};
    bool use_regex{false};
    bool do_replace{false};
};

std::optional<FifParams> prompt_fif_dialog(HWND parent, const std::filesystem::path& default_dir) {
    struct DlgState {
        std::optional<FifParams> result{};
        HWND ed_needle{nullptr};
        HWND ed_replace{nullptr};
        HWND ed_dir{nullptr};
        HWND ed_filter{nullptr};
        HWND chk_regex{nullptr};
    };
    DlgState st;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = [](HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) -> LRESULT {
        auto* s = reinterpret_cast<DlgState*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lp);
            s = static_cast<DlgState*>(cs->lpCreateParams);
            ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(s));
        }
        if (s != nullptr) {
            if (msg == WM_COMMAND) {
                const WORD id = LOWORD(wp);
                if (id == IDOK || id == 100) {
                    wchar_t b1[256]{};
                    wchar_t b2[256]{};
                    wchar_t b3[1024]{};
                    wchar_t b4[256]{};
                    ::GetWindowTextW(s->ed_needle, b1, static_cast<int>(std::size(b1)));
                    ::GetWindowTextW(s->ed_replace, b2, static_cast<int>(std::size(b2)));
                    ::GetWindowTextW(s->ed_dir, b3, static_cast<int>(std::size(b3)));
                    ::GetWindowTextW(s->ed_filter, b4, static_cast<int>(std::size(b4)));
                    FifParams p;
                    p.needle = to_utf8(b1);
                    p.replacement = to_utf8(b2);
                    p.root = std::filesystem::path(b3);
                    p.glob_filter = to_utf8(b4);
                    p.use_regex = (::SendMessageW(s->chk_regex, BM_GETCHECK, 0, 0) == BST_CHECKED);
                    p.do_replace = (id == 100);
                    if (!p.needle.empty() && !p.root.empty()) {
                        s->result = std::move(p);
                    }
                    ::DestroyWindow(hwnd);
                    return 0;
                }
                if (id == IDCANCEL) {
                    ::DestroyWindow(hwnd);
                    return 0;
                }
            } else if (msg == WM_CLOSE) {
                ::DestroyWindow(hwnd);
                return 0;
            }
        }
        return ::DefWindowProcW(hwnd, msg, wp, lp);
    };
    wc.hInstance = ::GetModuleHandleW(nullptr);
    wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"NotEditFifDlg";
    ::RegisterClassExW(&wc);

    RECT prc{};
    ::GetWindowRect(parent, &prc);
    constexpr int kW = 460;
    constexpr int kH = 265;
    const int x = prc.left + (prc.right - prc.left - kW) / 2;
    const int y = prc.top + (prc.bottom - prc.top - kH) / 2;

    HWND dlg = ::CreateWindowExW(WS_EX_DLGMODALFRAME, L"NotEditFifDlg",
                                 L"在檔案中尋找／取代 (Ctrl+Shift+F)",
                                 WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE, x, y, kW, kH,
                                 parent, nullptr, wc.hInstance, &st);
    if (dlg == nullptr) {
        return std::nullopt;
    }

    HFONT font = static_cast<HFONT>(::GetStockObject(DEFAULT_GUI_FONT));
    auto mk_lbl = [&](const wchar_t* text, int row_y) {
        HWND h = ::CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE, 14, row_y + 3, 86, 20,
                                   dlg, nullptr, wc.hInstance, nullptr);
        ::SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    };
    auto mk_edit = [&](const wchar_t* init, int row_y) {
        HWND h = ::CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", init,
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 106, row_y,
                                   330, 24, dlg, nullptr, wc.hInstance, nullptr);
        ::SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        return h;
    };

    mk_lbl(L"搜尋目標：", 16);
    st.ed_needle = mk_edit(L"", 16);
    mk_lbl(L"取代為：", 48);
    st.ed_replace = mk_edit(L"", 48);
    mk_lbl(L"資料夾：", 80);
    st.ed_dir = mk_edit(default_dir.wstring().c_str(), 80);
    mk_lbl(L"檔案篩選：", 112);
    st.ed_filter = mk_edit(L"*.cpp;*.hpp;*.c;*.h;*.rs;*.py;*.ps1;*.md;*.txt", 112);

    st.chk_regex = ::CreateWindowExW(0, L"BUTTON", L"規則運算式 (Regex)",
                                     WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, 106, 146,
                                     180, 22, dlg, nullptr, wc.hInstance, nullptr);
    HWND btn_find = ::CreateWindowExW(
        0, L"BUTTON", L"全部尋找", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 130, 184,
        94, 28, dlg, reinterpret_cast<HMENU>(IDOK), wc.hInstance, nullptr);
    HWND btn_rep = ::CreateWindowExW(
        0, L"BUTTON", L"取代(.bak)", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 234, 184,
        102, 28, dlg, reinterpret_cast<HMENU>(100), wc.hInstance, nullptr);
    HWND btn_can = ::CreateWindowExW(
        0, L"BUTTON", L"取消", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, 346, 184, 90, 28,
        dlg, reinterpret_cast<HMENU>(IDCANCEL), wc.hInstance, nullptr);
    ::SendMessageW(st.chk_regex, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    ::SendMessageW(btn_find, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    ::SendMessageW(btn_rep, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    ::SendMessageW(btn_can, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);

    ::EnableWindow(parent, FALSE);
    ::SetFocus(st.ed_needle);

    MSG msg{};
    while (::IsWindow(dlg) != 0 && ::GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
            ::SendMessageW(dlg, WM_COMMAND, IDCANCEL, 0);
            continue;
        }
        ::TranslateMessage(&msg);
        ::DispatchMessageW(&msg);
    }

    ::EnableWindow(parent, TRUE);
    ::SetForegroundWindow(parent);
    return st.result;
}

struct AiDialogOutcome {
    enum class Action { None, ApplyCurrent, CreateNewTab };
    Action action{Action::None};
    std::string text{};
};

AiDialogOutcome show_ai_assistant_dialog(HWND parent, std::string_view current_doc) {
    struct DlgState {
        std::filesystem::path key_file{recovery::default_config_dir() / "openrouter-key.dpapi"};
        std::string doc_text{};
        AiDialogOutcome outcome{};
        HWND ed_key{nullptr};
        HWND ed_model{nullptr};
        HWND cb_role{nullptr};
        HWND chk_doc{nullptr};
        HWND ed_prompt{nullptr};
        HWND ed_output{nullptr};
        HWND btn_send{nullptr};
    };

    DlgState st;
    st.doc_text = std::string(current_doc);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = [](HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) -> LRESULT {
        auto* s = reinterpret_cast<DlgState*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lp);
            s = static_cast<DlgState*>(cs->lpCreateParams);
            ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(s));
        }
        if (s != nullptr) {
            if (msg == WM_COMMAND) {
                const WORD id = LOWORD(wp);
                if (id == 201) { // Save DPAPI key
                    wchar_t kb[512]{};
                    ::GetWindowTextW(s->ed_key, kb, static_cast<int>(std::size(kb)));
                    std::string err;
                    if (save_dpapi_api_key(s->key_file, to_utf8(kb), err)) {
                        ::MessageBoxW(hwnd, L"已透過 Windows DPAPI 加密儲存金鑰。", L"AI 助手",
                                      MB_ICONINFORMATION | MB_OK);
                    } else {
                        ::MessageBoxW(hwnd, to_wide(err).c_str(), L"儲存失敗",
                                      MB_ICONERROR | MB_OK);
                    }
                    return 0;
                }
                if (id == 202) { // Delete key
                    delete_dpapi_api_key(s->key_file);
                    ::SetWindowTextW(s->ed_key, L"");
                    ::MessageBoxW(hwnd, L"已刪除儲存的金鑰。", L"AI 助手",
                                  MB_ICONINFORMATION | MB_OK);
                    return 0;
                }
                if (id == 203) { // Send request
                    wchar_t kb[512]{};
                    wchar_t mb[128]{};
                    wchar_t rb[64]{};
                    wchar_t pb[2048]{};
                    ::GetWindowTextW(s->ed_key, kb, static_cast<int>(std::size(kb)));
                    ::GetWindowTextW(s->ed_model, mb, static_cast<int>(std::size(mb)));
                    ::GetWindowTextW(s->cb_role, rb, static_cast<int>(std::size(rb)));
                    ::GetWindowTextW(s->ed_prompt, pb, static_cast<int>(std::size(pb)));

                    AiRequest req;
                    req.api_key = to_utf8(kb);
                    req.model = to_utf8(mb);
                    if (req.model.empty()) {
                        req.model = "openrouter/free";
                    }
                    req.role = to_utf8(rb);
                    req.prompt = to_utf8(pb);
                    req.document_text = s->doc_text;
                    req.include_document =
                        (::SendMessageW(s->chk_doc, BM_GETCHECK, 0, 0) == BST_CHECKED);

                    ::SetWindowTextW(s->ed_output,
                                     L"正在透過 WinHTTP 連線至 OpenRouter，請稍候...");
                    ::UpdateWindow(s->ed_output);
                    const AiResponse resp = query_openrouter(req);
                    if (resp.ok) {
                        const std::string crlf =
                            file_io::convert_eol(resp.content, file_io::Eol::Crlf);
                        ::SetWindowTextW(s->ed_output, to_wide(crlf).c_str());
                    } else {
                        ::SetWindowTextW(s->ed_output, to_wide("錯誤：" + resp.error).c_str());
                    }
                    return 0;
                }
                if (id == 204 || id == 205) { // Apply or New Tab
                    const int len = ::GetWindowTextLengthW(s->ed_output);
                    if (len > 0) {
                        std::wstring buf(static_cast<std::size_t>(len), L'\0');
                        ::GetWindowTextW(s->ed_output, buf.data(), len + 1);
                        s->outcome.text = file_io::convert_eol(to_utf8(buf), file_io::Eol::Lf);
                        s->outcome.action = (id == 204) ? AiDialogOutcome::Action::ApplyCurrent
                                                        : AiDialogOutcome::Action::CreateNewTab;
                    }
                    ::DestroyWindow(hwnd);
                    return 0;
                }
                if (id == IDCANCEL) {
                    ::DestroyWindow(hwnd);
                    return 0;
                }
            } else if (msg == WM_CLOSE) {
                ::DestroyWindow(hwnd);
                return 0;
            }
        }
        return ::DefWindowProcW(hwnd, msg, wp, lp);
    };
    wc.hInstance = ::GetModuleHandleW(nullptr);
    wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"NotEditAiDlg";
    ::RegisterClassExW(&wc);

    RECT prc{};
    ::GetWindowRect(parent, &prc);
    constexpr int kW = 600;
    constexpr int kH = 520;
    const int x = prc.left + (prc.right - prc.left - kW) / 2;
    const int y = prc.top + (prc.bottom - prc.top - kH) / 2;

    HWND dlg = ::CreateWindowExW(WS_EX_DLGMODALFRAME, L"NotEditAiDlg",
                                 L"AI 文件助手 (OpenRouter + Windows DPAPI)",
                                 WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE, x, y, kW, kH,
                                 parent, nullptr, wc.hInstance, &st);
    if (dlg == nullptr) {
        return {};
    }

    HFONT font = static_cast<HFONT>(::GetStockObject(DEFAULT_GUI_FONT));
    auto setf = [&](HWND h) {
        ::SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    };

    HWND l1 = ::CreateWindowExW(0, L"STATIC", L"API 金鑰：", WS_CHILD | WS_VISIBLE, 14, 15, 76, 20,
                                dlg, nullptr, wc.hInstance, nullptr);
    const auto saved_key = load_dpapi_api_key(st.key_file).value_or("");
    st.ed_key = ::CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", to_wide(saved_key).c_str(),
                                  WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_PASSWORD | ES_AUTOHSCROLL,
                                  92, 12, 290, 24, dlg, nullptr, wc.hInstance, nullptr);
    HWND b_save =
        ::CreateWindowExW(0, L"BUTTON", L"DPAPI 儲存", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 390, 12,
                          92, 24, dlg, reinterpret_cast<HMENU>(201), wc.hInstance, nullptr);
    HWND b_del =
        ::CreateWindowExW(0, L"BUTTON", L"刪除", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 488, 12, 82,
                          24, dlg, reinterpret_cast<HMENU>(202), wc.hInstance, nullptr);

    HWND l2 = ::CreateWindowExW(0, L"STATIC", L"模型：", WS_CHILD | WS_VISIBLE, 14, 47, 76, 20, dlg,
                                nullptr, wc.hInstance, nullptr);
    st.ed_model = ::CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"openrouter/free",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 92, 44,
                                    200, 24, dlg, nullptr, wc.hInstance, nullptr);
    HWND l3 = ::CreateWindowExW(0, L"STATIC", L"角色：", WS_CHILD | WS_VISIBLE, 304, 47, 46, 20,
                                dlg, nullptr, wc.hInstance, nullptr);
    st.cb_role = ::CreateWindowExW(0, L"COMBOBOX", L"",
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST, 354, 44,
                                   216, 180, dlg, nullptr, wc.hInstance, nullptr);
    for (const wchar_t* r : {L"通用助手", L"校稿", L"翻譯", L"文字潤飾", L"摘要", L"格式整理"}) {
        ::SendMessageW(st.cb_role, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(r));
    }
    ::SendMessageW(st.cb_role, CB_SETCURSEL, 0, 0);

    st.chk_doc = ::CreateWindowExW(0, L"BUTTON", L"傳送目前文件內容",
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX, 92, 76,
                                   180, 22, dlg, nullptr, wc.hInstance, nullptr);
    ::SendMessageW(st.chk_doc, BM_SETCHECK, BST_CHECKED, 0);

    HWND l4 = ::CreateWindowExW(0, L"STATIC", L"指令：", WS_CHILD | WS_VISIBLE, 14, 108, 76, 20,
                                dlg, nullptr, wc.hInstance, nullptr);
    st.ed_prompt = ::CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                     WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 92, 104,
                                     380, 24, dlg, nullptr, wc.hInstance, nullptr);
    st.btn_send = ::CreateWindowExW(
        0, L"BUTTON", L"送出請求", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 480, 104,
        90, 24, dlg, reinterpret_cast<HMENU>(203), wc.hInstance, nullptr);

    st.ed_output = ::CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                     WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE |
                                         ES_AUTOVSCROLL | ES_READONLY,
                                     14, 140, 556, 290, dlg, nullptr, wc.hInstance, nullptr);

    HWND b_apply = ::CreateWindowExW(0, L"BUTTON", L"套用到目前文件 (Ctrl+Z可復原)",
                                     WS_CHILD | WS_VISIBLE | WS_TABSTOP, 14, 442, 220, 28, dlg,
                                     reinterpret_cast<HMENU>(204), wc.hInstance, nullptr);
    HWND b_new =
        ::CreateWindowExW(0, L"BUTTON", L"建立新分頁", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 244, 442,
                          120, 28, dlg, reinterpret_cast<HMENU>(205), wc.hInstance, nullptr);
    HWND b_close =
        ::CreateWindowExW(0, L"BUTTON", L"關閉", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 480, 442, 90,
                          28, dlg, reinterpret_cast<HMENU>(IDCANCEL), wc.hInstance, nullptr);

    for (HWND h : {l1, st.ed_key, b_save, b_del, l2, st.ed_model, l3, st.cb_role, st.chk_doc, l4,
                   st.ed_prompt, st.btn_send, st.ed_output, b_apply, b_new, b_close}) {
        setf(h);
    }

    ::EnableWindow(parent, FALSE);
    ::SetFocus(st.ed_prompt);

    MSG msg{};
    while (::IsWindow(dlg) != 0 && ::GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
            ::SendMessageW(dlg, WM_COMMAND, IDCANCEL, 0);
            continue;
        }
        ::TranslateMessage(&msg);
        ::DispatchMessageW(&msg);
    }

    ::EnableWindow(parent, TRUE);
    ::SetForegroundWindow(parent);
    return st.outcome;
}

class MainWindow {
  public:
    explicit MainWindow(HINSTANCE hinst) : hinst_(hinst) {}

    bool create(const std::vector<std::filesystem::path>& initial_files) {
        register_classes();

        hwnd_ = ::CreateWindowExW(WS_EX_ACCEPTFILES, L"NotEditMainWindow", L"NotEdit C++20",
                                  WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT,
                                  CW_USEDEFAULT, 1280, 820, nullptr, build_menu(), hinst_, this);
        if (hwnd_ == nullptr) {
            return false;
        }

        dpi_ = query_window_dpi(hwnd_);
        find_msg_id_ = ::RegisterWindowMessageW(FINDMSGSTRINGW);

        toolbar_hwnd_ = ::CreateWindowExW(
            0, L"NotEditToolbar", L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 0, 0, 0,
            hwnd_, reinterpret_cast<HMENU>(kIdToolbar), hinst_, this);
        if (toolbar_hwnd_ != nullptr) {
            tooltip_hwnd_ = ::CreateWindowExW(
                WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
                WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, CW_USEDEFAULT, CW_USEDEFAULT,
                CW_USEDEFAULT, CW_USEDEFAULT, toolbar_hwnd_, nullptr, hinst_, nullptr);
            if (tooltip_hwnd_ != nullptr) {
                ::SetWindowPos(tooltip_hwnd_, HWND_TOPMOST, 0, 0, 0, 0,
                               SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                init_toolbar_tooltips();
            }
        }

        tab_hwnd_ = ::CreateWindowExW(
            0, WC_TABCONTROLW, L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | TCS_TABS, 0, 0, 0, 0,
            hwnd_, reinterpret_cast<HMENU>(kIdTabCtrl), hinst_, nullptr);
        status_hwnd_ = ::CreateWindowExW(0, STATUSCLASSNAMEW, L"",
                                         WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP, 0, 0, 0, 0, hwnd_,
                                         reinterpret_cast<HMENU>(kIdStatusBar), hinst_, nullptr);
        side_hwnd_ =
            ::CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                              WS_CHILD | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 0, 0, 0, 0,
                              hwnd_, reinterpret_cast<HMENU>(kIdSidebar), hinst_, nullptr);
        bottom_hwnd_ = ::CreateWindowExW(
            WS_EX_CLIENTEDGE, L"LISTBOX", L"",
            WS_CHILD | WS_VSCROLL | WS_HSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 0, 0, 0, 0,
            hwnd_, reinterpret_cast<HMENU>(kIdBottomList), hinst_, nullptr);
        canvas_left_ = ::CreateWindowExW(
            0, L"NotEditCanvas", L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | WS_TABSTOP,
            0, 0, 0, 0, hwnd_, reinterpret_cast<HMENU>(kIdCanvasLeft), hinst_, this);
        canvas_right_ = ::CreateWindowExW(
            0, L"NotEditCanvas", L"", WS_CHILD | WS_VSCROLL | WS_HSCROLL | WS_TABSTOP, 0, 0, 0, 0,
            hwnd_, reinterpret_cast<HMENU>(kIdCanvasRight), hinst_, this);

        restore_session_and_recovery(initial_files);

        rebuild_fonts();
        apply_dark_titlebar();
        update_toolbar_theme_tooltip();

        if (tabs_.empty()) {
            add_new_tab();
        }
        if (side_mode_ != SideMode::None) {
            refresh_sidebar();
        }

        layout_children();
        ::ShowWindow(hwnd_, SW_SHOW);
        ::UpdateWindow(hwnd_);
        ::SetFocus(canvas_left_);
        ::SetTimer(hwnd_, kTimerCaret, 530, nullptr);
        ::SetTimer(hwnd_, kTimerRecovery, 30000, nullptr);
        return true;
    }

    int message_loop() {
        HACCEL accel = build_accelerators();
        MSG msg{};
        while (::GetMessageW(&msg, nullptr, 0, 0) > 0) {
            if (find_dlg_ != nullptr && ::IsDialogMessageW(find_dlg_, &msg) != 0) {
                continue;
            }
            if (accel != nullptr && ::TranslateAcceleratorW(hwnd_, accel, &msg) != 0) {
                continue;
            }
            ::TranslateMessage(&msg);
            ::DispatchMessageW(&msg);
        }
        if (accel != nullptr) {
            ::DestroyAcceleratorTable(accel);
        }
        wait_fif_thread();
        return static_cast<int>(msg.wParam);
    }

    ~MainWindow() noexcept {
        wait_fif_thread();
        destroy_fonts();
    }

  private:
    int dpi_scale(int px) const noexcept { return ::MulDiv(px, dpi_, 96); }

    static int query_window_dpi(HWND hwnd) noexcept {
        using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
        if (HMODULE user32 = ::GetModuleHandleW(L"user32.dll"); user32 != nullptr) {
            const auto fn = reinterpret_cast<GetDpiForWindowFn>(
                reinterpret_cast<void*>(::GetProcAddress(user32, "GetDpiForWindow")));
            if (fn != nullptr) {
                const UINT d = fn(hwnd);
                if (d >= 72) {
                    return static_cast<int>(d);
                }
            }
        }
        HDC hdc = ::GetDC(hwnd);
        const int d = ::GetDeviceCaps(hdc, LOGPIXELSY);
        ::ReleaseDC(hwnd, hdc);
        return d > 0 ? d : 96;
    }

    void restore_session_and_recovery(const std::vector<std::filesystem::path>& initial_files) {
        const auto cfg_dir = recovery::default_config_dir();
        const auto rec_dir = cfg_dir / "recovery";
        const auto snaps = recovery::load_recovery_snapshots(rec_dir);
        if (!snaps.empty()) {
            const std::wstring prompt = L"偵測到上次異常結束時有 " + std::to_wstring(snaps.size()) +
                                        L" 份尚未存檔的文件，是否還原？";
            if (::MessageBoxW(hwnd_, prompt.c_str(), L"當機自動還原", MB_ICONQUESTION | MB_YESNO) ==
                IDYES) {
                for (const auto& sn : snaps) {
                    DocumentTab tab;
                    if (!sn.original_path.empty()) {
                        tab.path = std::filesystem::path(sn.original_path);
                        tab.language = highlight::detect_language(tab.path.filename().string());
                    }
                    tab.buffer.set_text(sn.content);
                    tabs_.push_back(std::move(tab));
                }
            }
            recovery::clear_recovery_snapshots(rec_dir);
        }

        const auto sess = recovery::load_session(cfg_dir / "session.dat");
        settings_.dark_mode = sess.dark_mode;
        settings_.word_wrap = sess.word_wrap;
        settings_.font_size = std::clamp(sess.font_size, 9, 48);
        if (!sess.workspace_root.empty() &&
            std::filesystem::is_directory(std::filesystem::path(sess.workspace_root))) {
            workspace_root_ = std::filesystem::path(sess.workspace_root);
            side_mode_ = SideMode::Workspace;
        }

        if (!initial_files.empty()) {
            for (const auto& p : initial_files) {
                if (std::filesystem::is_directory(p)) {
                    workspace_root_ = p;
                    side_mode_ = SideMode::Workspace;
                } else if (std::filesystem::is_regular_file(p)) {
                    open_file_path(p);
                }
            }
        } else if (tabs_.empty()) {
            for (const auto& t : sess.tabs) {
                const std::filesystem::path p(t.path);
                if (!t.path.empty() && std::filesystem::is_regular_file(p)) {
                    open_file_path(p);
                    if (!tabs_.empty()) {
                        tabs_.back().buffer.set_selections({Sel::caret(t.caret_pos)});
                        tabs_.back().top_line = t.top_line;
                    }
                }
            }
            if (!tabs_.empty()) {
                active_idx_ = std::min(sess.active_tab, tabs_.size() - 1);
            }
        }
    }

    void save_session_on_exit() {
        const auto cfg_dir = recovery::default_config_dir();
        recovery::SessionState st;
        st.active_tab = active_idx_;
        st.dark_mode = settings_.dark_mode;
        st.word_wrap = settings_.word_wrap;
        st.font_size = settings_.font_size;
        st.workspace_root = workspace_root_.string();
        for (const auto& tab : tabs_) {
            if (!tab.path.empty()) {
                const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
                st.tabs.push_back(
                    recovery::SessionTabEntry{tab.path.string(), sel.head, tab.top_line});
            }
        }
        try {
            recovery::save_session(cfg_dir / "session.dat", st);
            recovery::clear_recovery_snapshots(cfg_dir / "recovery");
        } catch (...) {
        }
    }

    void write_periodic_recovery() {
        std::vector<recovery::RecoveryEntry> dirty;
        for (const auto& tab : tabs_) {
            if (!tab.hex_mode && tab.buffer.is_modified()) {
                dirty.push_back(recovery::RecoveryEntry{tab.path.string(), tab.buffer.text()});
            }
        }
        try {
            recovery::write_recovery_snapshots(recovery::default_config_dir() / "recovery", dirty);
        } catch (...) {
        }
    }

    void destroy_fonts() noexcept {
        for (HFONT* f : {&editor_font_, &editor_font_bold_, &cjk_font_, &ui_font_}) {
            if (*f != nullptr) {
                ::DeleteObject(*f);
                *f = nullptr;
            }
        }
    }

    void rebuild_fonts() {
        destroy_fonts();

        const int scaled_px = ::MulDiv(settings_.font_size, dpi_, 96);
        editor_font_ = ::CreateFontW(-scaled_px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                     DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                     CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
        editor_font_bold_ = ::CreateFontW(-scaled_px, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                          DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                          CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
        cjk_font_ =
            ::CreateFontW(-scaled_px, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                          DEFAULT_PITCH | FF_SWISS, L"Microsoft JhengHei");
        ui_font_ =
            ::CreateFontW(-::MulDiv(12, dpi_, 96), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                          DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                          CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Microsoft JhengHei UI");

        for (HWND h : {tab_hwnd_, status_hwnd_, side_hwnd_, bottom_hwnd_}) {
            if (h != nullptr) {
                ::SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(ui_font_), TRUE);
            }
        }

        const HDC hdc = ::GetDC(canvas_left_);
        HGDIOBJ old = ::SelectObject(hdc, editor_font_);
        ::GetTextMetricsW(hdc, &tm_latin_);
        SIZE m_sz{};
        ::GetTextExtentPoint32W(hdc, L"M", 1, &m_sz);
        char_w_ = std::max(6, static_cast<int>(m_sz.cx));

        ::SelectObject(hdc, cjk_font_);
        ::GetTextMetricsW(hdc, &tm_cjk_);
        ::SelectObject(hdc, old);
        ::ReleaseDC(canvas_left_, hdc);

        const int natural_h =
            std::max(static_cast<int>(tm_latin_.tmHeight), static_cast<int>(tm_cjk_.tmHeight));
        const int spaced_h =
            static_cast<int>(std::round(static_cast<double>(scaled_px) * settings_.line_spacing));
        line_h_ = std::max(spaced_h, natural_h + dpi_scale(6));
    }

    int compute_gutter_width(const DocumentTab& tab) const noexcept {
        if (!settings_.show_line_numbers || tab.hex_mode) {
            return 0;
        }
        std::size_t n = std::max<std::size_t>(1, tab.buffer.line_count());
        int digits = 0;
        while (n > 0) {
            n /= 10;
            ++digits;
        }
        digits = std::max(4, digits);
        return dpi_scale(22) + digits * char_w_ + dpi_scale(14);
    }

    HWND active_canvas() const noexcept {
        return (split_view_ && active_pane_ == 1) ? canvas_right_ : canvas_left_;
    }

    std::size_t tab_index_for_pane(int pane) const noexcept {
        if (pane == 1 && split_view_ && right_tab_idx_ < tabs_.size()) {
            return right_tab_idx_;
        }
        return std::min(active_idx_, tabs_.empty() ? 0 : tabs_.size() - 1);
    }

    DocumentTab& active_tab() { return tabs_[tab_index_for_pane(active_pane_)]; }

    std::size_t current_wrap_cols(HWND canvas, const DocumentTab& tab) const noexcept {
        if (!settings_.word_wrap || tab.hex_mode || canvas == nullptr) {
            return 0;
        }
        RECT rc{};
        ::GetClientRect(canvas, &rc);
        const int avail_px = static_cast<int>(rc.right) - compute_gutter_width(tab) - dpi_scale(20);
        return static_cast<std::size_t>(std::max(16, avail_px / char_w_));
    }

    void register_classes() {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &MainWindow::main_wnd_proc;
        wc.hInstance = hinst_;
        wc.hIcon = static_cast<HICON>(::LoadImageW(
            hinst_, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, ::GetSystemMetrics(SM_CXICON),
            ::GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR | LR_SHARED));
        wc.hIconSm = static_cast<HICON>(::LoadImageW(
            hinst_, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, ::GetSystemMetrics(SM_CXSMICON),
            ::GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR | LR_SHARED));
        wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
        wc.lpszClassName = L"NotEditMainWindow";
        ::RegisterClassExW(&wc);

        WNDCLASSEXW tb{};
        tb.cbSize = sizeof(tb);
        tb.lpfnWndProc = &MainWindow::toolbar_wnd_proc;
        tb.hInstance = hinst_;
        tb.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
        tb.lpszClassName = L"NotEditToolbar";
        ::RegisterClassExW(&tb);

        WNDCLASSEXW cv{};
        cv.cbSize = sizeof(cv);
        cv.style = CS_DBLCLKS;
        cv.lpfnWndProc = &MainWindow::canvas_wnd_proc;
        cv.hInstance = hinst_;
        cv.hCursor = ::LoadCursorW(nullptr, IDC_IBEAM);
        cv.lpszClassName = L"NotEditCanvas";
        ::RegisterClassExW(&cv);
    }

    HMENU build_menu() {
        HMENU bar = ::CreateMenu();

        HMENU m_file = ::CreatePopupMenu();
        ::AppendMenuW(m_file, MF_STRING, kCmdFileNew, L"開新檔案(&N)\tCtrl+N");
        ::AppendMenuW(m_file, MF_STRING, kCmdFileOpen, L"開啟檔案(&O)...\tCtrl+O");
        ::AppendMenuW(m_file, MF_STRING, kCmdFileOpenWorkspace, L"開啟資料夾作為工作區...");
        ::AppendMenuW(m_file, MF_STRING, kCmdFileSave, L"儲存(&S)\tCtrl+S");
        ::AppendMenuW(m_file, MF_STRING, kCmdFileSaveAs, L"另存新檔(&A)...\tCtrl+Shift+S");
        ::AppendMenuW(m_file, MF_SEPARATOR, 0, nullptr);
        ::AppendMenuW(m_file, MF_STRING, kCmdFileExportHtml, L"匯出 Markdown 為 HTML...");
        ::AppendMenuW(m_file, MF_STRING, kCmdFileCloseTab, L"關閉分頁(&W)\tCtrl+W");
        ::AppendMenuW(m_file, MF_SEPARATOR, 0, nullptr);
        ::AppendMenuW(m_file, MF_STRING, kCmdFileExit, L"結束(&X)\tAlt+F4");
        ::AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(m_file), L"檔案(&F)");

        HMENU m_edit = ::CreatePopupMenu();
        ::AppendMenuW(m_edit, MF_STRING, kCmdEditUndo, L"復原(&U)\tCtrl+Z");
        ::AppendMenuW(m_edit, MF_STRING, kCmdEditRedo, L"取消復原(&R)\tCtrl+Y");
        ::AppendMenuW(m_edit, MF_SEPARATOR, 0, nullptr);
        ::AppendMenuW(m_edit, MF_STRING, kCmdEditCut, L"剪下(&T)\tCtrl+X");
        ::AppendMenuW(m_edit, MF_STRING, kCmdEditCopy, L"複製(&C)\tCtrl+C");
        ::AppendMenuW(m_edit, MF_STRING, kCmdEditPaste, L"貼上(&P)\tCtrl+V");
        ::AppendMenuW(m_edit, MF_STRING, kCmdEditSelectAll, L"全選(&A)\tCtrl+A");
        ::AppendMenuW(m_edit, MF_SEPARATOR, 0, nullptr);
        ::AppendMenuW(m_edit, MF_STRING, kCmdEditDupLine, L"複製目前行\tCtrl+D");
        ::AppendMenuW(m_edit, MF_STRING, kCmdEditDelLine, L"刪除目前行");
        ::AppendMenuW(m_edit, MF_STRING, kCmdEditToggleComment, L"切換單行註解\tCtrl+Q");
        ::AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(m_edit), L"編輯(&E)");

        HMENU m_search = ::CreatePopupMenu();
        ::AppendMenuW(m_search, MF_STRING, kCmdSearchFind, L"尋找(&F)...\tCtrl+F");
        ::AppendMenuW(m_search, MF_STRING, kCmdSearchReplace, L"取代(&R)...\tCtrl+H");
        ::AppendMenuW(m_search, MF_STRING, kCmdSearchFindNext, L"尋找下一個\tF3");
        ::AppendMenuW(m_search, MF_STRING, kCmdSearchFindInFiles,
                      L"在檔案中尋找／取代...\tCtrl+Shift+F");
        ::AppendMenuW(m_search, MF_STRING, kCmdSearchUndoRif, L"復原檔案取代 (.bak)");
        ::AppendMenuW(m_search, MF_STRING, kCmdSearchToggleRegex, L"使用規則運算式搜尋 (Regex)");
        ::AppendMenuW(m_search, MF_SEPARATOR, 0, nullptr);
        ::AppendMenuW(m_search, MF_STRING, kCmdSearchGotoLine, L"跳至行(&G)...\tCtrl+G");
        ::AppendMenuW(m_search, MF_STRING, kCmdSearchGotoBracket, L"跳至對應括號\tCtrl+B");
        ::AppendMenuW(m_search, MF_SEPARATOR, 0, nullptr);
        ::AppendMenuW(m_search, MF_STRING, kCmdBookmarkToggle, L"切換書籤\tCtrl+F2");
        ::AppendMenuW(m_search, MF_STRING, kCmdBookmarkNext, L"下一個書籤\tF2");
        ::AppendMenuW(m_search, MF_STRING, kCmdBookmarkInvert, L"反轉書籤");
        ::AppendMenuW(m_search, MF_STRING, kCmdBookmarkCopy, L"複製書籤行");
        ::AppendMenuW(m_search, MF_STRING, kCmdBookmarkDelete, L"刪除書籤行");
        ::AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(m_search), L"搜尋(&S)");

        HMENU m_xf = ::CreatePopupMenu();
        ::AppendMenuW(m_xf, MF_STRING, kCmdXfSortNatural, L"自然排序行");
        ::AppendMenuW(m_xf, MF_STRING, kCmdXfSortAsc, L"遞增排序行");
        ::AppendMenuW(m_xf, MF_STRING, kCmdXfSortDesc, L"遞減排序行");
        ::AppendMenuW(m_xf, MF_STRING, kCmdXfReverse, L"反轉行順序");
        ::AppendMenuW(m_xf, MF_STRING, kCmdXfUnique, L"移除重複行");
        ::AppendMenuW(m_xf, MF_STRING, kCmdXfDelEmpty, L"刪除空行");
        ::AppendMenuW(m_xf, MF_SEPARATOR, 0, nullptr);
        ::AppendMenuW(m_xf, MF_STRING, kCmdXfTrimLead, L"移除行首空白");
        ::AppendMenuW(m_xf, MF_STRING, kCmdXfTrimTrail, L"移除行尾空白");
        ::AppendMenuW(m_xf, MF_STRING, kCmdXfFullwidth, L"半形轉全形");
        ::AppendMenuW(m_xf, MF_STRING, kCmdXfHalfwidth, L"全形轉半形");
        ::AppendMenuW(m_xf, MF_STRING, kCmdXfTabToSpace, L"Tab 轉空白");
        ::AppendMenuW(m_xf, MF_STRING, kCmdXfSpaceToTab, L"空白轉 Tab");
        ::AppendMenuW(m_xf, MF_SEPARATOR, 0, nullptr);
        ::AppendMenuW(m_xf, MF_STRING, kCmdXfJsonPretty, L"JSON 格式化");
        ::AppendMenuW(m_xf, MF_STRING, kCmdXfJsonMinify, L"JSON 壓縮");
        ::AppendMenuW(m_xf, MF_STRING, kCmdXfXmlPretty, L"XML 格式化");
        ::AppendMenuW(m_xf, MF_SEPARATOR, 0, nullptr);
        ::AppendMenuW(m_xf, MF_STRING, kCmdXfS2T, L"簡體 → 繁體 (台灣詞彙)");
        ::AppendMenuW(m_xf, MF_STRING, kCmdXfT2S, L"繁體 → 簡體 (詞彙轉換)");
        ::AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(m_xf), L"轉換(&C)");

        HMENU m_enc = ::CreatePopupMenu();
        ::AppendMenuW(m_enc, MF_STRING, kCmdEncUtf8, L"轉換為 UTF-8");
        ::AppendMenuW(m_enc, MF_STRING, kCmdEncUtf8Bom, L"轉換為 UTF-8-BOM");
        ::AppendMenuW(m_enc, MF_STRING, kCmdEncUtf16Le, L"轉換為 UTF-16 LE");
        ::AppendMenuW(m_enc, MF_STRING, kCmdEncUtf16Be, L"轉換為 UTF-16 BE");
        ::AppendMenuW(m_enc, MF_SEPARATOR, 0, nullptr);
        ::AppendMenuW(m_enc, MF_STRING, kCmdEncBig5, L"轉換為 Big5 (繁體中文)");
        ::AppendMenuW(m_enc, MF_STRING, kCmdEncGbk, L"轉換為 GBK (簡體中文)");
        ::AppendMenuW(m_enc, MF_STRING, kCmdEncShiftJis, L"轉換為 Shift-JIS (日文)");
        ::AppendMenuW(m_enc, MF_STRING, kCmdEncWin1252, L"轉換為 Windows-1252");
        ::AppendMenuW(m_enc, MF_SEPARATOR, 0, nullptr);
        ::AppendMenuW(m_enc, MF_STRING, kCmdEolCrlf, L"換行格式：Windows (CR LF)");
        ::AppendMenuW(m_enc, MF_STRING, kCmdEolLf, L"換行格式：Unix (LF)");
        ::AppendMenuW(m_enc, MF_STRING, kCmdEolCr, L"換行格式：Macintosh (CR)");
        ::AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(m_enc), L"編碼(&O)");

        HMENU m_view = ::CreatePopupMenu();
        ::AppendMenuW(m_view, MF_STRING, kCmdViewSideWorkspace, L"資料夾工作區側邊欄");
        ::AppendMenuW(m_view, MF_STRING, kCmdViewSideFunctions, L"函式清單側邊欄");
        ::AppendMenuW(m_view, MF_STRING, kCmdViewBottomPanel, L"搜尋結果面板");
        ::AppendMenuW(m_view, MF_SEPARATOR, 0, nullptr);
        ::AppendMenuW(m_view, MF_STRING, kCmdViewSplit, L"分割檢視");
        ::AppendMenuW(m_view, MF_STRING, kCmdViewSwitchPane, L"切換左右檢視\tF8");
        ::AppendMenuW(m_view, MF_SEPARATOR, 0, nullptr);
        ::AppendMenuW(m_view, MF_STRING, kCmdViewHex, L"十六進位模式(&H)\tAlt+H");
        ::AppendMenuW(m_view, MF_STRING, kCmdViewDark, L"深色主題 (One Dark)");
        ::AppendMenuW(m_view, MF_STRING, kCmdViewLineNumbers, L"顯示行號");
        ::AppendMenuW(m_view, MF_STRING, kCmdViewWordWrap, L"自動換行 (Word Wrap)");
        ::AppendMenuW(m_view, MF_STRING, kCmdViewTypewriter, L"打字機模式（游標置中）");
        ::AppendMenuW(m_view, MF_STRING, kCmdViewSpellCheck, L"拼字檢查 (英文)");
        ::AppendMenuW(m_view, MF_SEPARATOR, 0, nullptr);
        ::AppendMenuW(m_view, MF_STRING, kCmdViewZoomIn, L"放大字體\tCtrl++");
        ::AppendMenuW(m_view, MF_STRING, kCmdViewZoomOut, L"縮小字體\tCtrl+-");
        ::AppendMenuW(m_view, MF_STRING, kCmdViewZoomReset, L"重設縮放 (15px)\tCtrl+0");
        ::AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(m_view), L"檢視(&V)");

        HMENU m_tools = ::CreatePopupMenu();
        ::AppendMenuW(m_tools, MF_STRING, kCmdToolsCompare, L"比較兩個檔案 (並排 Diff)");
        ::AppendMenuW(m_tools, MF_STRING, kCmdToolsDiffNext, L"下一個差異\tF7");
        ::AppendMenuW(m_tools, MF_STRING, kCmdToolsDiffPrev, L"上一個差異\tShift+F7");
        ::AppendMenuW(m_tools, MF_SEPARATOR, 0, nullptr);
        ::AppendMenuW(m_tools, MF_STRING, kCmdToolsAiAssistant,
                      L"AI 文件助手 (OpenRouter)...\tCtrl+Shift+A");
        ::AppendMenuW(m_tools, MF_SEPARATOR, 0, nullptr);
        ::AppendMenuW(m_tools, MF_STRING, kCmdToolsWordCount, L"字數統計 (中日韓)");
        ::AppendMenuW(m_tools, MF_STRING, kCmdToolsSymbols, L"函式清單彈窗");
        ::AppendMenuW(m_tools, MF_SEPARATOR, 0, nullptr);
        ::AppendMenuW(m_tools, MF_STRING, kCmdToolsInstallShell, L"安裝檔案總管右鍵選單");
        ::AppendMenuW(m_tools, MF_STRING, kCmdToolsUninstallShell, L"移除檔案總管右鍵選單");
        ::AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(m_tools), L"工具(&T)");

        HMENU m_help = ::CreatePopupMenu();
        ::AppendMenuW(m_help, MF_STRING, kCmdHelpAbout, L"關於 NotEdit C++20...");
        ::AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(m_help), L"說明(&H)");

        menu_bar_ = bar;
        return bar;
    }

    void sync_menu_checks() {
        if (menu_bar_ == nullptr || tabs_.empty()) {
            return;
        }
        const auto& tab = active_tab();
        auto set_check = [&](UINT cmd, bool checked) {
            ::CheckMenuItem(menu_bar_, cmd, MF_BYCOMMAND | (checked ? MF_CHECKED : MF_UNCHECKED));
        };
        set_check(kCmdViewHex, tab.hex_mode);
        set_check(kCmdViewDark, settings_.dark_mode);
        set_check(kCmdViewLineNumbers, settings_.show_line_numbers);
        set_check(kCmdViewWordWrap, settings_.word_wrap);
        set_check(kCmdViewTypewriter, settings_.typewriter_mode);
        set_check(kCmdViewSpellCheck, spell_check_enabled_);
        set_check(kCmdViewSideWorkspace, side_mode_ == SideMode::Workspace);
        set_check(kCmdViewSideFunctions, side_mode_ == SideMode::Functions);
        set_check(kCmdViewBottomPanel, show_bottom_panel_);
        set_check(kCmdViewSplit, split_view_);
        set_check(kCmdToolsCompare, diff_mode_);
        set_check(kCmdSearchToggleRegex, use_regex_search_);
    }

    HACCEL build_accelerators() {
        ACCEL acc[] = {
            {FCONTROL | FVIRTKEY, 'N', kCmdFileNew},
            {FCONTROL | FVIRTKEY, 'O', kCmdFileOpen},
            {FCONTROL | FVIRTKEY, 'S', kCmdFileSave},
            {FCONTROL | FSHIFT | FVIRTKEY, 'S', kCmdFileSaveAs},
            {FCONTROL | FVIRTKEY, 'W', kCmdFileCloseTab},
            {FCONTROL | FVIRTKEY, 'Z', kCmdEditUndo},
            {FCONTROL | FVIRTKEY, 'Y', kCmdEditRedo},
            {FCONTROL | FVIRTKEY, 'X', kCmdEditCut},
            {FCONTROL | FVIRTKEY, 'C', kCmdEditCopy},
            {FCONTROL | FVIRTKEY, 'V', kCmdEditPaste},
            {FCONTROL | FVIRTKEY, 'A', kCmdEditSelectAll},
            {FCONTROL | FVIRTKEY, 'D', kCmdEditDupLine},
            {FCONTROL | FVIRTKEY, 'Q', kCmdEditToggleComment},
            {FCONTROL | FVIRTKEY, 'F', kCmdSearchFind},
            {FCONTROL | FSHIFT | FVIRTKEY, 'F', kCmdSearchFindInFiles},
            {FCONTROL | FSHIFT | FVIRTKEY, 'A', kCmdToolsAiAssistant},
            {FCONTROL | FVIRTKEY, 'H', kCmdSearchReplace},
            {FCONTROL | FVIRTKEY, 'G', kCmdSearchGotoLine},
            {FCONTROL | FVIRTKEY, 'B', kCmdSearchGotoBracket},
            {FVIRTKEY, VK_F3, kCmdSearchFindNext},
            {FCONTROL | FVIRTKEY, VK_F2, kCmdBookmarkToggle},
            {FVIRTKEY, VK_F2, kCmdBookmarkNext},
            {FVIRTKEY, VK_F7, kCmdToolsDiffNext},
            {FSHIFT | FVIRTKEY, VK_F7, kCmdToolsDiffPrev},
            {FVIRTKEY, VK_F8, kCmdViewSwitchPane},
            {FALT | FVIRTKEY, 'H', kCmdViewHex},
            {FCONTROL | FVIRTKEY, VK_OEM_PLUS, kCmdViewZoomIn},
            {FCONTROL | FVIRTKEY, VK_OEM_MINUS, kCmdViewZoomOut},
            {FCONTROL | FVIRTKEY, '0', kCmdViewZoomReset},
        };
        return ::CreateAcceleratorTableW(acc, static_cast<int>(std::size(acc)));
    }

    void apply_dark_titlebar() {
        const BOOL dark = settings_.dark_mode ? TRUE : FALSE;
        constexpr DWORD kDwmwaUseImmersiveDarkMode = 20;
        ::DwmSetWindowAttribute(hwnd_, kDwmwaUseImmersiveDarkMode, &dark, sizeof(dark));
    }

    void recompute_diff() {
        diff_left_tags_.clear();
        diff_right_tags_.clear();
        diff_hunks_.clear();
        diff_added_ = 0;
        diff_deleted_ = 0;
        diff_changed_ = 0;
        if (!diff_mode_ || !split_view_ || tabs_.empty()) {
            return;
        }
        const auto& left_tab = tabs_[tab_index_for_pane(0)];
        const auto& right_tab = tabs_[tab_index_for_pane(1)];
        const auto rows = workspace::diff_lines(left_tab.buffer.text(), right_tab.buffer.text());
        for (const auto& r : rows) {
            if (r.tag == workspace::DiffTag::Equal) {
                continue;
            }
            if (r.tag == workspace::DiffTag::Added) {
                ++diff_added_;
                if (r.right_line > 0) {
                    diff_right_tags_[r.right_line - 1] = workspace::DiffTag::Added;
                }
            } else if (r.tag == workspace::DiffTag::Deleted) {
                ++diff_deleted_;
                if (r.left_line > 0) {
                    diff_left_tags_[r.left_line - 1] = workspace::DiffTag::Deleted;
                }
            } else if (r.tag == workspace::DiffTag::Changed) {
                ++diff_changed_;
                if (r.left_line > 0) {
                    diff_left_tags_[r.left_line - 1] = workspace::DiffTag::Changed;
                }
                if (r.right_line > 0) {
                    diff_right_tags_[r.right_line - 1] = workspace::DiffTag::Changed;
                }
            }
            const std::size_t ll = r.left_line > 0 ? (r.left_line - 1) : 0;
            const std::size_t rl = r.right_line > 0 ? (r.right_line - 1) : 0;
            if (diff_hunks_.empty() ||
                (ll != diff_hunks_.back().first + 1 && rl != diff_hunks_.back().second + 1)) {
                diff_hunks_.emplace_back(ll, rl);
            }
        }
    }

    void refresh_sidebar() {
        if (side_hwnd_ == nullptr) {
            return;
        }
        ::SendMessageW(side_hwnd_, LB_RESETCONTENT, 0, 0);
        side_tree_rows_.clear();
        side_symbols_.clear();

        if (side_mode_ == SideMode::Workspace) {
            if (workspace_root_.empty()) {
                ::SendMessageW(
                    side_hwnd_, LB_ADDSTRING, 0,
                    reinterpret_cast<LPARAM>(L"（請從「檔案 → 開啟資料夾作為工作區」選擇資料夾）"));
                return;
            }
            side_tree_rows_ = workspace::flatten_tree(workspace_root_, workspace_expanded_, 4000);
            for (const auto& row : side_tree_rows_) {
                std::wstring label(row.depth * 2, L' ');
                if (row.is_dir) {
                    label += row.is_open ? L"▾ " : L"▸ ";
                } else {
                    label += L"  ";
                }
                label += row.path.filename().wstring();
                ::SendMessageW(side_hwnd_, LB_ADDSTRING, 0,
                               reinterpret_cast<LPARAM>(label.c_str()));
            }
        } else if (side_mode_ == SideMode::Functions && !tabs_.empty()) {
            const auto& tab = active_tab();
            side_symbols_ = workspace::extract_symbols(tab.language, tab.buffer.text());
            if (side_symbols_.empty()) {
                ::SendMessageW(side_hwnd_, LB_ADDSTRING, 0,
                               reinterpret_cast<LPARAM>(L"（目前文件無偵測到的函式／標題）"));
                return;
            }
            for (const auto& sym : side_symbols_) {
                std::wstring label(sym.depth * 2, L' ');
                label += to_wide(sym.name) + L"  (L" + std::to_wstring(sym.line + 1) + L")";
                ::SendMessageW(side_hwnd_, LB_ADDSTRING, 0,
                               reinterpret_cast<LPARAM>(label.c_str()));
            }
        }
    }

    void update_status_bar_parts() {
        if (status_hwnd_ == nullptr) {
            return;
        }
        RECT rc{};
        ::GetClientRect(hwnd_, &rc);
        const int w = rc.right;
        const int p5 = dpi_scale(88);
        const int p4 = dpi_scale(112);
        const int p3 = dpi_scale(132);
        const int p2 = dpi_scale(150);
        const int p1 = dpi_scale(200);
        int parts[6] = {
            std::max(dpi_scale(100), w - p1 - p2 - p3 - p4 - p5),
            std::max(dpi_scale(180), w - p2 - p3 - p4 - p5),
            std::max(dpi_scale(260), w - p3 - p4 - p5),
            std::max(dpi_scale(340), w - p4 - p5),
            std::max(dpi_scale(420), w - p5),
            -1,
        };
        ::SendMessageW(status_hwnd_, SB_SETPARTS, 6, reinterpret_cast<LPARAM>(parts));
    }

    void update_status_bar() {
        if (tabs_.empty() || status_hwnd_ == nullptr) {
            return;
        }
        const auto& tab = active_tab();
        std::wstring s0 = L" " + language_display_name(tab.language);
        if (diff_mode_) {
            s0 += L" | Diff: +" + std::to_wstring(diff_added_) + L" -" +
                  std::to_wstring(diff_deleted_) + L" ~" + std::to_wstring(diff_changed_);
        }
        std::wstring s1;
        std::wstring s2;
        if (tab.hex_mode && tab.hex_buf.has_value()) {
            s1 = L" 位元組: " + std::to_wstring(tab.hex_buf->size());
            std::ostringstream oss;
            oss << " Offset: 0x" << std::uppercase << std::hex << tab.hex_pos
                << (tab.hex_ascii_pane ? " [ASCII]" : " [HEX]");
            s2 = to_wide(oss.str());
        } else {
            const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
            const std::size_t line = tab.buffer.char_to_line(sel.head);
            const std::size_t col = sel.head - tab.buffer.line_to_char(line);
            s1 = L" 行數: " + std::to_wstring(tab.buffer.line_count()) + L"   字元: " +
                 std::to_wstring(tab.buffer.char_length());
            s2 = L" Ln " + std::to_wstring(line + 1) + L", Col " + std::to_wstring(col + 1);
            if (split_view_) {
                s2 += (active_pane_ == 0 ? L" [左]" : L" [右]");
            }
        }
        const std::wstring s3 = L" " + to_wide(file_io::eol_label(tab.eol));
        const std::wstring s4 = L" " + to_wide(file_io::encoding_label(tab.encoding));
        const std::wstring s5 = tab.hex_mode ? (overwrite_mode_ ? L" HEX OVR" : L" HEX INS")
                                             : (overwrite_mode_ ? L" OVR" : L" INS");

        ::SendMessageW(status_hwnd_, SB_SETTEXTW, 0, reinterpret_cast<LPARAM>(s0.c_str()));
        ::SendMessageW(status_hwnd_, SB_SETTEXTW, 1, reinterpret_cast<LPARAM>(s1.c_str()));
        ::SendMessageW(status_hwnd_, SB_SETTEXTW, 2, reinterpret_cast<LPARAM>(s2.c_str()));
        ::SendMessageW(status_hwnd_, SB_SETTEXTW, 3, reinterpret_cast<LPARAM>(s3.c_str()));
        ::SendMessageW(status_hwnd_, SB_SETTEXTW, 4, reinterpret_cast<LPARAM>(s4.c_str()));
        ::SendMessageW(status_hwnd_, SB_SETTEXTW, 5, reinterpret_cast<LPARAM>(s5.c_str()));
    }

    int visible_line_count(HWND canvas) const noexcept {
        RECT rc{};
        ::GetClientRect(canvas, &rc);
        return std::max(1, static_cast<int>((rc.bottom - rc.top) / line_h_));
    }

    void update_scrollbars_for(HWND canvas, DocumentTab& tab) {
        if (canvas == nullptr) {
            return;
        }
        const int page_lines = visible_line_count(canvas);
        std::size_t total_rows = tab.buffer.line_count();
        if (tab.hex_mode && tab.hex_buf.has_value()) {
            total_rows =
                static_cast<std::size_t>((tab.hex_buf->size() + kHexRowWidth - 1) / kHexRowWidth);
        } else if (settings_.word_wrap) {
            total_rows =
                tab.buffer.build_layout(current_wrap_cols(canvas, tab), settings_.tab_width).size();
        }

        const std::size_t max_top = total_rows > static_cast<std::size_t>(page_lines)
                                        ? (total_rows - static_cast<std::size_t>(page_lines) + 2)
                                        : 0;
        tab.top_line = std::min(tab.top_line, max_top);

        SCROLLINFO siv{};
        siv.cbSize = sizeof(siv);
        siv.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
        siv.nMin = 0;
        siv.nMax = static_cast<int>(std::max<std::size_t>(1, total_rows + 1));
        siv.nPage = static_cast<UINT>(page_lines);
        siv.nPos = static_cast<int>(tab.top_line);
        ::SetScrollInfo(canvas, SB_VERT, &siv, TRUE);

        RECT rc{};
        ::GetClientRect(canvas, &rc);
        const int text_w = std::max(1, static_cast<int>(rc.right) - compute_gutter_width(tab));
        const int page_cols = std::max(1, text_w / char_w_);
        if (settings_.word_wrap) {
            tab.left_col = 0;
        }

        SCROLLINFO sih{};
        sih.cbSize = sizeof(sih);
        sih.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
        sih.nMin = 0;
        sih.nMax = settings_.word_wrap ? 0 : 240;
        sih.nPage = static_cast<UINT>(page_cols);
        sih.nPos = static_cast<int>(tab.left_col);
        ::SetScrollInfo(canvas, SB_HORZ, &sih, TRUE);
    }

    void update_scrollbars() {
        if (tabs_.empty()) {
            return;
        }
        update_scrollbars_for(canvas_left_, tabs_[tab_index_for_pane(0)]);
        if (split_view_) {
            update_scrollbars_for(canvas_right_, tabs_[tab_index_for_pane(1)]);
        }
    }

    void ensure_caret_visible() {
        if (tabs_.empty()) {
            return;
        }
        auto& tab = active_tab();
        const std::size_t page = static_cast<std::size_t>(visible_line_count(active_canvas()));
        if (tab.hex_mode) {
            const std::size_t row = static_cast<std::size_t>(tab.hex_pos / kHexRowWidth);
            if (row < tab.top_line) {
                tab.top_line = row;
            } else if (row >= tab.top_line + page) {
                tab.top_line = row - page + 1;
            }
            return;
        }
        const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
        const std::size_t line = tab.buffer.char_to_line(sel.head);
        if (settings_.typewriter_mode) {
            tab.top_line = line > page / 2 ? (line - page / 2) : 0;
        } else if (line < tab.top_line) {
            tab.top_line = line;
        } else if (line >= tab.top_line + page) {
            tab.top_line = line - page + 1;
        }
    }

    void invalidate_toolbar() noexcept {
        if (toolbar_hwnd_ != nullptr) {
            ::InvalidateRect(toolbar_hwnd_, nullptr, FALSE);
        }
    }

    int toolbar_height() const noexcept {
        return (toolbar_hwnd_ != nullptr) ? dpi_scale(38) : 0;
    }

    RECT toolbar_item_rect(int target_idx) const noexcept {
        const int bar_h = dpi_scale(38);
        const int btn_w = dpi_scale(30);
        const int btn_h = dpi_scale(28);
        const int btn_y = (bar_h - btn_h) / 2;
        const int gap = dpi_scale(2);
        const int sep_w = dpi_scale(9);
        int x = dpi_scale(8);
        const int count = static_cast<int>(std::size(kToolbarItems));
        for (int i = 0; i < count; ++i) {
            const auto& item = kToolbarItems[i];
            if (item.is_separator) {
                if (i == target_idx) {
                    return RECT{x, dpi_scale(8), x + sep_w, bar_h - dpi_scale(8)};
                }
                x += sep_w;
            } else {
                if (i == target_idx) {
                    return RECT{x, btn_y, x + btn_w, btn_y + btn_h};
                }
                x += btn_w + gap;
            }
        }
        return RECT{};
    }

    int hit_test_toolbar_button(int x, int y) const noexcept {
        const int count = static_cast<int>(std::size(kToolbarItems));
        const POINT pt{x, y};
        for (int i = 0; i < count; ++i) {
            if (kToolbarItems[i].is_separator) {
                continue;
            }
            const RECT rc = toolbar_item_rect(i);
            if (::PtInRect(&rc, pt) != 0) {
                return i;
            }
        }
        return -1;
    }

    const wchar_t* theme_tooltip_text() const noexcept {
        return settings_.dark_mode ? L"切換淺色主題 (GitHub Light)"
                                   : L"切換深色主題 (One Dark)";
    }

    icons::IconId toolbar_icon_for_item(const ToolbarItem& item) const noexcept {
        if (item.cmd == kCmdViewDark) {
            return settings_.dark_mode ? icons::IconId::ThemeLight : icons::IconId::ThemeDark;
        }
        return item.icon;
    }

    bool is_toolbar_item_active(const ToolbarItem& item) const noexcept {
        switch (item.cmd) {
        case kCmdViewSideWorkspace:
            return side_mode_ == SideMode::Workspace;
        case kCmdViewSideFunctions:
            return side_mode_ == SideMode::Functions;
        case kCmdViewSplit:
            return split_view_;
        case kCmdViewHex:
            return !tabs_.empty() && tabs_[tab_index_for_pane(active_pane_)].hex_mode;
        case kCmdViewWordWrap:
            return settings_.word_wrap;
        case kCmdToolsCompare:
            return diff_mode_;
        default:
            return false;
        }
    }

    TOOLINFOW make_toolbar_toolinfo(int idx) const noexcept {
        TOOLINFOW ti{};
        ti.cbSize = sizeof(TOOLINFOW);
        ti.uFlags = TTF_SUBCLASS;
        ti.hwnd = toolbar_hwnd_;
        ti.uId = static_cast<UINT_PTR>(idx);
        ti.hinst = hinst_;
        ti.rect = toolbar_item_rect(idx);
        const auto& item = kToolbarItems[idx];
        ti.lpszText = const_cast<LPWSTR>(
            item.cmd == kCmdViewDark ? theme_tooltip_text() : item.tooltip);
        return ti;
    }

    void init_toolbar_tooltips() {
        if (tooltip_hwnd_ == nullptr || toolbar_hwnd_ == nullptr) {
            return;
        }
        const int count = static_cast<int>(std::size(kToolbarItems));
        for (int i = 0; i < count; ++i) {
            if (kToolbarItems[i].is_separator) {
                continue;
            }
            TOOLINFOW ti = make_toolbar_toolinfo(i);
            ::SendMessageW(tooltip_hwnd_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
        }
    }

    void refresh_toolbar_tooltips() {
        if (tooltip_hwnd_ == nullptr || toolbar_hwnd_ == nullptr) {
            return;
        }
        const int count = static_cast<int>(std::size(kToolbarItems));
        for (int i = 0; i < count; ++i) {
            if (kToolbarItems[i].is_separator) {
                continue;
            }
            TOOLINFOW ti = make_toolbar_toolinfo(i);
            ::SendMessageW(tooltip_hwnd_, TTM_NEWTOOLRECTW, 0, reinterpret_cast<LPARAM>(&ti));
        }
    }

    void update_toolbar_theme_tooltip() {
        if (tooltip_hwnd_ == nullptr || toolbar_hwnd_ == nullptr) {
            return;
        }
        const int count = static_cast<int>(std::size(kToolbarItems));
        for (int i = 0; i < count; ++i) {
            if (!kToolbarItems[i].is_separator && kToolbarItems[i].cmd == kCmdViewDark) {
                TOOLINFOW ti = make_toolbar_toolinfo(i);
                ::SendMessageW(tooltip_hwnd_, TTM_UPDATETIPTEXTW, 0,
                               reinterpret_cast<LPARAM>(&ti));
            }
        }
    }

    void paint_toolbar(HDC hdc, const RECT& rc) {
        const int w = rc.right - rc.left;
        const int h = rc.bottom - rc.top;
        if (w <= 0 || h <= 0) {
            return;
        }

        HDC mem_dc = ::CreateCompatibleDC(hdc);
        GdiObjectGuard bmp(::CreateCompatibleBitmap(hdc, w, h));
        HGDIOBJ old_bmp = ::SelectObject(mem_dc, bmp.get());

        const bool dark = settings_.dark_mode;
        const COLORREF bg_col = dark ? RGB(0x21, 0x25, 0x2B) : RGB(0xF6, 0xF8, 0xFA);
        const COLORREF hairline_col = dark ? RGB(0x3E, 0x44, 0x51) : RGB(0xD0, 0xD7, 0xDE);
        const COLORREF hover_col = dark ? RGB(0x2C, 0x31, 0x3C) : RGB(0xE6, 0xED, 0xF3);
        const COLORREF active_col = dark ? RGB(0x1F, 0x3A, 0x5F) : RGB(0xDB, 0xEA, 0xFE);
        const COLORREF active_border_col = dark ? RGB(0x3B, 0x82, 0xF6) : RGB(0x93, 0xC5, 0xFD);
        const std::optional<COLORREF> icon_tint =
            dark ? std::optional<COLORREF>{RGB(0xE6, 0xED, 0xF3)} : std::nullopt;

        GdiObjectGuard bg_brush(::CreateSolidBrush(bg_col));
        ::FillRect(mem_dc, &rc, static_cast<HBRUSH>(bg_brush.get()));

        {
            GdiObjectGuard line_pen(::CreatePen(PS_SOLID, 1, hairline_col));
            HGDIOBJ old_pen = ::SelectObject(mem_dc, line_pen.get());
            ::MoveToEx(mem_dc, 0, h - 1, nullptr);
            ::LineTo(mem_dc, w, h - 1);
            ::SelectObject(mem_dc, old_pen);
        }

        const int icon_sz = dpi_scale(18);
        const int corner = std::max(4, dpi_scale(6));
        const int count = static_cast<int>(std::size(kToolbarItems));
        for (int i = 0; i < count; ++i) {
            const auto& item = kToolbarItems[i];
            const RECT item_rc = toolbar_item_rect(i);
            if (item_rc.right > w) {
                break;
            }
            if (item.is_separator) {
                const int sx = (item_rc.left + item_rc.right) / 2;
                GdiObjectGuard sep_pen(::CreatePen(PS_SOLID, 1, hairline_col));
                HGDIOBJ old_pen = ::SelectObject(mem_dc, sep_pen.get());
                ::MoveToEx(mem_dc, sx, item_rc.top, nullptr);
                ::LineTo(mem_dc, sx, item_rc.bottom);
                ::SelectObject(mem_dc, old_pen);
                continue;
            }

            const bool hovered = (toolbar_hover_idx_ == i);
            const bool pressed = (toolbar_press_idx_ == i && hovered);
            const bool active = is_toolbar_item_active(item);
            if (pressed || active || hovered) {
                const COLORREF fill_col = (pressed || active) ? active_col : hover_col;
                const COLORREF edge_col = (pressed || active) ? active_border_col : hairline_col;
                GdiObjectGuard fill_brush(::CreateSolidBrush(fill_col));
                GdiObjectGuard edge_pen(::CreatePen(PS_SOLID, 1, edge_col));
                HGDIOBJ old_b = ::SelectObject(mem_dc, fill_brush.get());
                HGDIOBJ old_p = ::SelectObject(mem_dc, edge_pen.get());
                ::RoundRect(mem_dc, item_rc.left, item_rc.top, item_rc.right, item_rc.bottom,
                            corner, corner);
                ::SelectObject(mem_dc, old_p);
                ::SelectObject(mem_dc, old_b);
            }

            const int ix = item_rc.left + ((item_rc.right - item_rc.left) - icon_sz) / 2;
            const int iy = item_rc.top + ((item_rc.bottom - item_rc.top) - icon_sz) / 2 +
                           (pressed ? 1 : 0);
            const RECT icon_rc{ix, iy, ix + icon_sz, iy + icon_sz};
            icon_registry_.draw(mem_dc, toolbar_icon_for_item(item), icon_rc, icon_tint);
        }

        ::BitBlt(hdc, 0, 0, w, h, mem_dc, 0, 0, SRCCOPY);
        ::SelectObject(mem_dc, old_bmp);
        ::DeleteDC(mem_dc);
    }

    void invalidate_canvases() {
        ::InvalidateRect(canvas_left_, nullptr, FALSE);
        if (split_view_) {
            ::InvalidateRect(canvas_right_, nullptr, FALSE);
        }
    }

    void sync_tabs_ui() {
        TabCtrl_DeleteAllItems(tab_hwnd_);
        for (std::size_t i = 0; i < tabs_.size(); ++i) {
            std::wstring title = tabs_[i].tab_title();
            TCITEMW item{};
            item.mask = TCIF_TEXT;
            item.pszText = title.data();
            TabCtrl_InsertItem(tab_hwnd_, static_cast<int>(i), &item);
        }
        TabCtrl_SetCurSel(tab_hwnd_, static_cast<int>(tab_index_for_pane(active_pane_)));
        const std::wstring win_title = active_tab().tab_title() + L" — NotEdit C++20";
        ::SetWindowTextW(hwnd_, win_title.c_str());
        if (diff_mode_) {
            recompute_diff();
        }
        if (side_mode_ == SideMode::Functions) {
            refresh_sidebar();
        }
        sync_menu_checks();
        update_status_bar();
        update_scrollbars();
        invalidate_toolbar();
        invalidate_canvases();
    }

    void layout_children() {
        RECT rc{};
        ::GetClientRect(hwnd_, &rc);
        ::SendMessageW(status_hwnd_, WM_SIZE, 0, 0);
        update_status_bar_parts();

        RECT sb_rc{};
        ::GetWindowRect(status_hwnd_, &sb_rc);
        const int sb_h = sb_rc.bottom - sb_rc.top;
        const int toolbar_h = toolbar_height();
        const int tab_h = dpi_scale(30);
        const int content_top = toolbar_h + tab_h;
        const int side_w = (side_mode_ != SideMode::None) ? dpi_scale(240) : 0;
        const int bot_h = show_bottom_panel_ ? dpi_scale(170) : 0;
        const int total_h = std::max(0, static_cast<int>(rc.bottom) - content_top - sb_h);
        const int editor_h = std::max(0, total_h - bot_h);
        const int editor_w = std::max(0, static_cast<int>(rc.right) - side_w);

        if (toolbar_hwnd_ != nullptr) {
            ::MoveWindow(toolbar_hwnd_, 0, 0, rc.right, toolbar_h, TRUE);
        }
        ::MoveWindow(tab_hwnd_, 0, toolbar_h, rc.right, tab_h, TRUE);

        if (side_w > 0) {
            ::ShowWindow(side_hwnd_, SW_SHOW);
            ::MoveWindow(side_hwnd_, 0, content_top, side_w, total_h, TRUE);
        } else {
            ::ShowWindow(side_hwnd_, SW_HIDE);
        }

        if (split_view_) {
            const int half = editor_w / 2;
            const int gap = dpi_scale(2);
            ::MoveWindow(canvas_left_, side_w, content_top, std::max(0, half - gap / 2), editor_h,
                         TRUE);
            ::ShowWindow(canvas_right_, SW_SHOW);
            ::MoveWindow(canvas_right_, side_w + half + gap / 2, content_top,
                         std::max(0, editor_w - half - gap / 2), editor_h, TRUE);
        } else {
            ::ShowWindow(canvas_right_, SW_HIDE);
            ::MoveWindow(canvas_left_, side_w, content_top, editor_w, editor_h, TRUE);
        }

        if (bot_h > 0) {
            ::ShowWindow(bottom_hwnd_, SW_SHOW);
            ::MoveWindow(bottom_hwnd_, side_w, content_top + editor_h, editor_w, bot_h, TRUE);
        } else {
            ::ShowWindow(bottom_hwnd_, SW_HIDE);
        }

        update_scrollbars();
    }

    void add_new_tab() {
        tabs_.emplace_back();
        active_idx_ = tabs_.size() - 1;
        sync_tabs_ui();
    }

    void open_file_path(const std::filesystem::path& path) {
        for (std::size_t i = 0; i < tabs_.size(); ++i) {
            if (!tabs_[i].path.empty() && tabs_[i].path == path) {
                if (split_view_ && active_pane_ == 1) {
                    right_tab_idx_ = i;
                } else {
                    active_idx_ = i;
                }
                sync_tabs_ui();
                return;
            }
        }
        try {
            const auto loaded = file_io::load_document(path);
            DocumentTab tab;
            tab.path = path;
            tab.encoding = loaded.encoding;
            tab.eol = loaded.eol;
            tab.language = highlight::detect_language(path.filename().string());
            if (loaded.is_binary) {
                tab.hex_mode = true;
                tab.hex_buf = HexBuf::map_file(path);
            } else {
                tab.buffer = TextBuffer(loaded.text);
                tab.buffer.mark_saved();
            }

            if (tabs_.size() == 1 && tabs_[0].is_pristine_untitled()) {
                tabs_[0] = std::move(tab);
                active_idx_ = 0;
            } else {
                tabs_.push_back(std::move(tab));
                if (split_view_ && active_pane_ == 1) {
                    right_tab_idx_ = tabs_.size() - 1;
                } else {
                    active_idx_ = tabs_.size() - 1;
                }
            }
            sync_tabs_ui();
        } catch (const std::exception& e) {
            ::MessageBoxW(hwnd_, to_wide(e.what()).c_str(), L"開啟失敗", MB_ICONERROR | MB_OK);
        }
    }

    void cmd_file_open() {
        wchar_t file_buf[4096]{};
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = hwnd_;
        ofn.lpstrFilter = L"所有檔案 "
                          L"(*.*)\0*.*\0文字與程式碼\0*.txt;*.md;*.ps1;*.cpp;*.hpp;*.c;*.h;*.rs;*."
                          L"py;*.json;*.xml\0";
        ofn.lpstrFile = file_buf;
        ofn.nMaxFile = static_cast<DWORD>(std::size(file_buf));
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
        if (::GetOpenFileNameW(&ofn) != 0) {
            open_file_path(std::filesystem::path(file_buf));
        }
    }

    void cmd_file_save(bool save_as) {
        auto& tab = active_tab();
        std::filesystem::path target = tab.path;
        if (save_as || target.empty()) {
            wchar_t file_buf[4096]{};
            if (!target.empty()) {
                const std::wstring w = target.wstring();
                std::wcsncpy(file_buf, w.c_str(), std::size(file_buf) - 1);
            }
            OPENFILENAMEW ofn{};
            ofn.lStructSize = sizeof(ofn);
            ofn.hwndOwner = hwnd_;
            ofn.lpstrFilter = L"所有檔案 (*.*)\0*.*\0";
            ofn.lpstrFile = file_buf;
            ofn.nMaxFile = static_cast<DWORD>(std::size(file_buf));
            ofn.Flags = OFN_OVERWRITEPROMPT;
            if (::GetSaveFileNameW(&ofn) == 0) {
                return;
            }
            target = std::filesystem::path(file_buf);
        }
        try {
            if (tab.hex_mode && tab.hex_buf.has_value()) {
                tab.hex_buf->save_to(target);
                tab.hex_modified = false;
            } else {
                const auto bytes =
                    file_io::encode_document(tab.buffer.text(), tab.encoding, tab.eol);
                file_io::durable_write(target, bytes);
                tab.buffer.mark_saved();
            }
            tab.path = target;
            tab.language = highlight::detect_language(target.filename().string());
            sync_tabs_ui();
        } catch (const std::exception& e) {
            ::MessageBoxW(hwnd_, to_wide(e.what()).c_str(), L"儲存失敗", MB_ICONERROR | MB_OK);
        }
    }

    void wait_fif_thread() noexcept {
        if (fif_thread_ != nullptr) {
            ::WaitForSingleObject(fif_thread_, INFINITE);
            ::CloseHandle(fif_thread_);
            fif_thread_ = nullptr;
        }
    }

    struct FifWorkerArg {
        MainWindow* self{nullptr};
        FifParams params{};
    };

    static DWORD WINAPI fif_worker_proc(LPVOID raw) {
        std::unique_ptr<FifWorkerArg> arg(static_cast<FifWorkerArg*>(raw));
        FifAsyncResult res;
        try {
            const auto q = search::compile(
                arg->params.needle, search::SearchOptions{false, false, arg->params.use_regex});
            if (arg->params.do_replace) {
                res.is_replace = true;
                res.report =
                    search::replace_in_files(arg->params.root, q, arg->params.replacement,
                                             arg->params.use_regex, arg->params.glob_filter);
            } else {
                res.hits = search::find_in_files(arg->params.root, q, arg->params.glob_filter);
            }
        } catch (const std::exception& e) {
            res.error = e.what();
        }
        {
            SrwLockGuard lock(arg->self->fif_lock_);
            arg->self->fif_pending_ = std::move(res);
        }
        ::PostMessageW(arg->self->hwnd_, kMsgFifDone, 0, 0);
        return 0;
    }

    void start_fif_async(const FifParams& params) {
        wait_fif_thread();
        show_bottom_panel_ = true;
        layout_children();
        ::SendMessageW(bottom_hwnd_, LB_RESETCONTENT, 0, 0);
        ::SendMessageW(bottom_hwnd_, LB_ADDSTRING, 0,
                       reinterpret_cast<LPARAM>(L"正在背景執行跨檔搜尋／取代，請稍候..."));

        auto arg = std::make_unique<FifWorkerArg>(FifWorkerArg{this, params});
        fif_thread_ =
            ::CreateThread(nullptr, 0, &MainWindow::fif_worker_proc, arg.get(), 0, nullptr);
        if (fif_thread_ != nullptr) {
            (void)arg.release();
        }
    }

    void handle_fif_done() {
        wait_fif_thread();
        FifAsyncResult res;
        {
            SrwLockGuard lock(fif_lock_);
            res = std::move(fif_pending_);
        }
        ::SendMessageW(bottom_hwnd_, LB_RESETCONTENT, 0, 0);
        fif_hits_.clear();

        if (!res.error.empty()) {
            ::SendMessageW(bottom_hwnd_, LB_ADDSTRING, 0,
                           reinterpret_cast<LPARAM>(to_wide("錯誤：" + res.error).c_str()));
            return;
        }
        if (res.is_replace) {
            last_rif_backups_ = std::move(res.report.backups);
            const std::wstring summary =
                L"取代完成：掃描 " + std::to_wstring(res.report.files_scanned) + L" 檔，修改 " +
                std::to_wstring(res.report.files_modified) + L" 檔（共 " +
                std::to_wstring(res.report.total_replacements) + L" 處，已建立 .bak 備份）";
            ::SendMessageW(bottom_hwnd_, LB_ADDSTRING, 0,
                           reinterpret_cast<LPARAM>(summary.c_str()));
            for (const auto& [orig, bak] : last_rif_backups_) {
                const std::wstring line =
                    L"已修改：" + orig.wstring() + L"  (備份：" + bak.filename().wstring() + L")";
                ::SendMessageW(bottom_hwnd_, LB_ADDSTRING, 0,
                               reinterpret_cast<LPARAM>(line.c_str()));
            }
            return;
        }

        fif_hits_ = std::move(res.hits);
        if (fif_hits_.empty()) {
            ::SendMessageW(bottom_hwnd_, LB_ADDSTRING, 0,
                           reinterpret_cast<LPARAM>(L"找不到任何符合項目。"));
            return;
        }
        for (const auto& h : fif_hits_) {
            const std::wstring row = h.path.wstring() + L":" + std::to_wstring(h.line) + L":" +
                                     std::to_wstring(h.col) + L"  " + to_wide(h.preview);
            ::SendMessageW(bottom_hwnd_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(row.c_str()));
        }
    }

    void set_clipboard_utf8(std::string_view utf8_text) {
        const std::wstring wide = to_wide(utf8_text);
        if (::OpenClipboard(hwnd_) == 0) {
            return;
        }
        ::EmptyClipboard();
        const std::size_t bytes = (wide.size() + 1) * sizeof(wchar_t);
        HGLOBAL hmem = ::GlobalAlloc(GMEM_MOVEABLE, bytes);
        if (hmem != nullptr) {
            void* dst = ::GlobalLock(hmem);
            if (dst != nullptr) {
                std::memcpy(dst, wide.c_str(), bytes);
                ::GlobalUnlock(hmem);
                ::SetClipboardData(CF_UNICODETEXT, hmem);
            }
        }
        ::CloseClipboard();
    }

    std::string get_clipboard_utf8() {
        if (::OpenClipboard(hwnd_) == 0) {
            return {};
        }
        std::string result;
        HANDLE hdata = ::GetClipboardData(CF_UNICODETEXT);
        if (hdata != nullptr) {
            const auto* ptr = static_cast<const wchar_t*>(::GlobalLock(hdata));
            if (ptr != nullptr) {
                result = file_io::convert_eol(to_utf8(ptr), file_io::Eol::Lf);
                ::GlobalUnlock(hdata);
            }
        }
        ::CloseClipboard();
        return result;
    }

    void transform_document(const std::function<std::string(std::string_view)>& fn) {
        auto& tab = active_tab();
        if (tab.hex_mode) {
            ::MessageBoxW(hwnd_, L"請先切回文字模式。", L"NotEdit", MB_ICONINFORMATION | MB_OK);
            return;
        }
        const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
        if (!sel.is_empty()) {
            const std::size_t b0 = utf8::char_to_byte(tab.buffer.text(), sel.start());
            const std::size_t b1 = utf8::char_to_byte(tab.buffer.text(), sel.end());
            const std::string piece = fn(std::string_view{tab.buffer.text()}.substr(b0, b1 - b0));
            tab.buffer.apply_edits({TextEdit{sel.start(), sel.end(), piece}});
            tab.buffer.set_selections(
                {Sel::range(sel.start(), sel.start() + utf8::char_count(piece))});
            sync_tabs_ui();
            return;
        }
        const std::string out = fn(tab.buffer.text());
        if (out != tab.buffer.text()) {
            tab.buffer.set_text(out);
            sync_tabs_ui();
        }
    }

    void cmd_format(const std::function<fmt::FormatResult(std::string_view)>& fn) {
        auto& tab = active_tab();
        if (tab.hex_mode) {
            return;
        }
        const auto res = fn(tab.buffer.text());
        if (!res.ok) {
            ::MessageBoxW(hwnd_, to_wide(res.error).c_str(), L"格式錯誤", MB_ICONWARNING | MB_OK);
            return;
        }
        tab.buffer.set_text(res.output);
        sync_tabs_ui();
    }

    void toggle_hex_mode() {
        auto& tab = active_tab();
        if (!tab.hex_mode) {
            if (!tab.path.empty() && !tab.buffer.is_modified() &&
                std::filesystem::exists(tab.path)) {
                tab.hex_buf = HexBuf::map_file(tab.path);
            } else {
                const auto bytes =
                    file_io::encode_document(tab.buffer.text(), tab.encoding, tab.eol);
                tab.hex_buf = HexBuf(bytes);
            }
            tab.hex_mode = true;
            tab.hex_pos = 0;
            tab.hex_low_nibble = false;
            tab.top_line = 0;
        } else {
            if (tab.hex_modified && tab.hex_buf.has_value() && !tab.hex_buf->is_mapped()) {
                const auto bytes =
                    tab.hex_buf->read(0, static_cast<std::size_t>(tab.hex_buf->size()));
                if (!file_io::is_binary_bytes(bytes)) {
                    const std::string decoded = file_io::decode_bytes(bytes, tab.encoding);
                    tab.buffer.set_text(file_io::convert_eol(decoded, file_io::Eol::Lf));
                }
            }
            tab.hex_mode = false;
            tab.top_line = 0;
        }
        sync_tabs_ui();
    }

    void toggle_line_comment() {
        auto& tab = active_tab();
        if (tab.hex_mode) {
            return;
        }
        const std::string_view prefix = line_comment_prefix(tab.language);
        const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
        const std::size_t l0 = tab.buffer.char_to_line(sel.start());
        const std::size_t l1 = tab.buffer.char_to_line(sel.end());

        std::vector<TextEdit> edits;
        for (std::size_t l = l0; l <= l1; ++l) {
            const std::string_view lt = tab.buffer.line_text(l);
            std::size_t indent = 0;
            while (indent < lt.size() && (lt[indent] == ' ' || lt[indent] == '\t')) {
                ++indent;
            }
            const std::size_t line_c0 = tab.buffer.line_to_char(l) + indent;
            if (lt.substr(indent).starts_with(prefix)) {
                edits.push_back(TextEdit{line_c0, line_c0 + prefix.size(), {}});
            } else {
                edits.push_back(TextEdit{line_c0, line_c0, std::string(prefix)});
            }
        }
        if (!edits.empty()) {
            tab.buffer.apply_edits(edits);
            sync_tabs_ui();
        }
    }

    void jump_diff(bool forward) {
        if (!diff_mode_ || diff_hunks_.empty()) {
            return;
        }
        if (forward) {
            diff_hunk_cursor_ = (diff_hunk_cursor_ + 1) % diff_hunks_.size();
        } else {
            diff_hunk_cursor_ =
                (diff_hunk_cursor_ == 0) ? (diff_hunks_.size() - 1) : (diff_hunk_cursor_ - 1);
        }
        const auto [ll, rl] = diff_hunks_[diff_hunk_cursor_];
        auto& lt = tabs_[tab_index_for_pane(0)];
        auto& rt = tabs_[tab_index_for_pane(1)];
        lt.buffer.set_selections({Sel::caret(lt.buffer.line_to_char(ll))});
        rt.buffer.set_selections({Sel::caret(rt.buffer.line_to_char(rl))});
        lt.top_line = ll > 3 ? (ll - 3) : 0;
        rt.top_line = rl > 3 ? (rl - 3) : 0;
        sync_tabs_ui();
    }

    void show_editor_context_menu(POINT screen_pt) {
        const auto& tab = active_tab();
        const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
        const bool has_sel = !sel.is_empty();
        const bool can_undo = tab.hex_mode ? (tab.hex_buf.has_value() && tab.hex_buf->can_undo())
                                           : tab.buffer.can_undo();
        const bool can_redo = tab.hex_mode ? (tab.hex_buf.has_value() && tab.hex_buf->can_redo())
                                           : tab.buffer.can_redo();

        HMENU m = ::CreatePopupMenu();
        spell_ctx_word_.clear();
        spell_ctx_suggestions_.clear();
        if (spell_check_enabled_ && !tab.hex_mode &&
            (tab.language == "plain" || tab.language == "markdown")) {
            const std::size_t line_idx = tab.buffer.char_to_line(sel.head);
            const std::size_t line_c0 = tab.buffer.line_to_char(line_idx);
            const std::string_view lt = tab.buffer.line_text(line_idx);
            const std::size_t col_b = utf8::char_to_byte(lt, sel.head - line_c0);
            for (const auto& ms : spell_.check_line(lt)) {
                if (col_b >= ms.byte_start && col_b <= ms.byte_end) {
                    spell_ctx_word_ = ms.word;
                    spell_ctx_start_ = line_c0 + utf8::byte_to_char(lt, ms.byte_start);
                    spell_ctx_end_ = line_c0 + utf8::byte_to_char(lt, ms.byte_end);
                    spell_ctx_suggestions_ = spell_.suggest(ms.word, 5);
                    for (std::size_t si = 0; si < spell_ctx_suggestions_.size(); ++si) {
                        const std::wstring lbl = L"建議：" + to_wide(spell_ctx_suggestions_[si]);
                        ::AppendMenuW(m, MF_STRING, kCmdSpellSuggestBase + static_cast<UINT>(si),
                                      lbl.c_str());
                    }
                    ::AppendMenuW(m, MF_STRING, kCmdSpellIgnore, L"忽略此字");
                    ::AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
                    break;
                }
            }
        }
        ::AppendMenuW(m, MF_STRING | (can_undo ? 0 : MF_GRAYED), kCmdEditUndo, L"復原\tCtrl+Z");
        ::AppendMenuW(m, MF_STRING | (can_redo ? 0 : MF_GRAYED), kCmdEditRedo, L"取消復原\tCtrl+Y");
        ::AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        ::AppendMenuW(m, MF_STRING | (has_sel && !tab.hex_mode ? 0 : MF_GRAYED), kCmdEditCut,
                      L"剪下\tCtrl+X");
        ::AppendMenuW(m, MF_STRING | (has_sel && !tab.hex_mode ? 0 : MF_GRAYED), kCmdEditCopy,
                      L"複製\tCtrl+C");
        ::AppendMenuW(m, MF_STRING | (!tab.hex_mode ? 0 : MF_GRAYED), kCmdEditPaste,
                      L"貼上\tCtrl+V");
        ::AppendMenuW(m, MF_STRING | (has_sel && !tab.hex_mode ? 0 : MF_GRAYED), kCmdEditDelete,
                      L"刪除");
        ::AppendMenuW(m, MF_STRING | (!tab.hex_mode ? 0 : MF_GRAYED), kCmdEditSelectAll,
                      L"全選\tCtrl+A");
        ::AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        ::AppendMenuW(m, MF_STRING | (!tab.hex_mode ? 0 : MF_GRAYED), kCmdEditDupLine,
                      L"複製目前行\tCtrl+D");
        ::AppendMenuW(m, MF_STRING | (!tab.hex_mode ? 0 : MF_GRAYED), kCmdEditDelLine,
                      L"刪除目前行");
        ::AppendMenuW(m, MF_STRING | (!tab.hex_mode ? 0 : MF_GRAYED), kCmdEditToggleComment,
                      L"切換註解\tCtrl+Q");
        ::AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        ::AppendMenuW(m, MF_STRING | (!tab.hex_mode ? 0 : MF_GRAYED), kCmdBookmarkToggle,
                      L"切換書籤\tCtrl+F2");
        ::AppendMenuW(m, MF_STRING, kCmdToolsWordCount, L"字數統計");

        ::TrackPopupMenu(m, TPM_RIGHTBUTTON, screen_pt.x, screen_pt.y, 0, hwnd_, nullptr);
        ::DestroyMenu(m);
    }

    void show_tab_context_menu(POINT screen_pt) {
        const auto& tab = active_tab();
        const bool has_path = !tab.path.empty();
        HMENU m = ::CreatePopupMenu();
        ::AppendMenuW(m, MF_STRING, kCmdFileCloseTab, L"關閉分頁\tCtrl+W");
        ::AppendMenuW(m, MF_STRING | (tabs_.size() > 1 ? 0 : MF_GRAYED), kCmdFileCloseOthers,
                      L"關閉其他分頁");
        ::AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        ::AppendMenuW(m, MF_STRING, kCmdFileSave, L"儲存\tCtrl+S");
        ::AppendMenuW(m, MF_STRING, kCmdFileSaveAs, L"另存新檔...");
        ::AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        ::AppendMenuW(m, MF_STRING | (has_path ? 0 : MF_GRAYED), kCmdFileCopyPath, L"複製完整路徑");
        ::AppendMenuW(m, MF_STRING | (has_path ? 0 : MF_GRAYED), kCmdFileCopyName, L"複製檔名");
        ::AppendMenuW(m, MF_STRING | (has_path ? 0 : MF_GRAYED), kCmdFileOpenFolder,
                      L"開啟所在資料夾");
        ::TrackPopupMenu(m, TPM_RIGHTBUTTON, screen_pt.x, screen_pt.y, 0, hwnd_, nullptr);
        ::DestroyMenu(m);
    }

    void open_find_or_replace(bool is_replace) {
        if (find_dlg_ != nullptr) {
            ::DestroyWindow(find_dlg_);
            find_dlg_ = nullptr;
        }
        find_fr_ = FINDREPLACEW{};
        find_fr_.lStructSize = sizeof(find_fr_);
        find_fr_.hwndOwner = hwnd_;
        find_fr_.lpstrFindWhat = find_buf_;
        find_fr_.wFindWhatLen = static_cast<WORD>(std::size(find_buf_));
        find_fr_.lpstrReplaceWith = replace_buf_;
        find_fr_.wReplaceWithLen = static_cast<WORD>(std::size(replace_buf_));
        find_fr_.Flags = FR_DOWN;
        find_dlg_ = is_replace ? ::ReplaceTextW(&find_fr_) : ::FindTextW(&find_fr_);
    }

    void handle_command(UINT id) {
        auto& tab = active_tab();
        switch (id) {
        case kCmdFileNew:
            add_new_tab();
            break;
        case kCmdFileOpen:
            cmd_file_open();
            break;
        case kCmdFileOpenWorkspace:
            if (const auto dir = browse_folder_dialog(hwnd_); dir.has_value()) {
                workspace_root_ = *dir;
                workspace_expanded_.clear();
                side_mode_ = SideMode::Workspace;
                refresh_sidebar();
                layout_children();
                sync_menu_checks();
            }
            break;
        case kCmdFileSave:
            cmd_file_save(false);
            break;
        case kCmdFileSaveAs:
            cmd_file_save(true);
            break;
        case kCmdFileCloseTab:
            if (tabs_.size() > 1) {
                const std::size_t idx = tab_index_for_pane(active_pane_);
                tabs_.erase(tabs_.begin() + static_cast<std::ptrdiff_t>(idx));
                active_idx_ = std::min(active_idx_, tabs_.size() - 1);
                right_tab_idx_ = std::min(right_tab_idx_, tabs_.size() - 1);
                sync_tabs_ui();
            } else {
                tabs_[0] = DocumentTab{};
                sync_tabs_ui();
            }
            break;
        case kCmdFileCloseOthers:
            if (tabs_.size() > 1) {
                DocumentTab kept = std::move(tabs_[tab_index_for_pane(active_pane_)]);
                tabs_.clear();
                tabs_.push_back(std::move(kept));
                active_idx_ = 0;
                right_tab_idx_ = 0;
                diff_mode_ = false;
                sync_tabs_ui();
            }
            break;
        case kCmdFileCopyPath:
            if (!tab.path.empty()) {
                set_clipboard_utf8(tab.path.string());
            }
            break;
        case kCmdFileCopyName:
            if (!tab.path.empty()) {
                set_clipboard_utf8(tab.path.filename().string());
            }
            break;
        case kCmdFileOpenFolder:
            if (!tab.path.empty()) {
                const std::wstring arg = L"/select,\"" + tab.path.wstring() + L"\"";
                ::ShellExecuteW(hwnd_, L"open", L"explorer.exe", arg.c_str(), nullptr,
                                SW_SHOWNORMAL);
            }
            break;
        case kCmdFileExportHtml: {
            const std::string html = preview::markdown_to_html(tab.buffer.text());
            const auto out = tab.path.empty()
                                 ? (std::filesystem::temp_directory_path() / "notedit_preview.html")
                                 : tab.path.parent_path() / (tab.path.stem().string() + ".html");
            file_io::durable_write(
                out, std::span<const std::uint8_t>(
                         reinterpret_cast<const std::uint8_t*>(html.data()), html.size()));
            ::ShellExecuteW(hwnd_, L"open", out.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            break;
        }
        case kCmdFileExit:
            ::PostMessageW(hwnd_, WM_CLOSE, 0, 0);
            break;
        case kCmdEditUndo:
            if (tab.hex_mode && tab.hex_buf.has_value()) {
                if (const auto p = tab.hex_buf->undo(); p.has_value()) {
                    tab.hex_pos = *p;
                    tab.hex_low_nibble = false;
                    sync_tabs_ui();
                }
            } else if (tab.buffer.undo()) {
                ensure_caret_visible();
                sync_tabs_ui();
            }
            break;
        case kCmdEditRedo:
            if (tab.hex_mode && tab.hex_buf.has_value()) {
                if (const auto p = tab.hex_buf->redo(); p.has_value()) {
                    tab.hex_pos = *p;
                    tab.hex_low_nibble = false;
                    sync_tabs_ui();
                }
            } else if (tab.buffer.redo()) {
                ensure_caret_visible();
                sync_tabs_ui();
            }
            break;
        case kCmdEditCopy:
        case kCmdEditCut: {
            if (tab.hex_mode) {
                break;
            }
            const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
            if (!sel.is_empty()) {
                const std::size_t b0 = utf8::char_to_byte(tab.buffer.text(), sel.start());
                const std::size_t b1 = utf8::char_to_byte(tab.buffer.text(), sel.end());
                set_clipboard_utf8(std::string_view{tab.buffer.text()}.substr(b0, b1 - b0));
                if (id == kCmdEditCut) {
                    tab.buffer.insert_at_selections("");
                    sync_tabs_ui();
                }
            }
            break;
        }
        case kCmdEditPaste: {
            if (tab.hex_mode) {
                break;
            }
            const std::string clip = get_clipboard_utf8();
            if (!clip.empty()) {
                tab.buffer.insert_at_selections(clip);
                ensure_caret_visible();
                sync_tabs_ui();
            }
            break;
        }
        case kCmdEditDelete:
            if (!tab.hex_mode) {
                tab.buffer.insert_at_selections("");
                sync_tabs_ui();
            }
            break;
        case kCmdEditSelectAll:
            if (!tab.hex_mode) {
                tab.buffer.set_selections({Sel::range(0, tab.buffer.char_length())});
                sync_tabs_ui();
            }
            break;
        case kCmdEditDupLine: {
            if (tab.hex_mode) {
                break;
            }
            const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
            const std::size_t line = tab.buffer.char_to_line(sel.head);
            const std::string line_copy = std::string(tab.buffer.line_text(line)) + "\n";
            const std::size_t pos = tab.buffer.line_to_char(line);
            tab.buffer.apply_edits({TextEdit{pos, pos, line_copy}});
            sync_tabs_ui();
            break;
        }
        case kCmdEditDelLine: {
            if (tab.hex_mode) {
                break;
            }
            const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
            const std::size_t line = tab.buffer.char_to_line(sel.head);
            tab.buffer.apply_edits(bookmarks::deletions(tab.buffer, {line}));
            sync_tabs_ui();
            break;
        }
        case kCmdEditToggleComment:
            toggle_line_comment();
            break;
        case kCmdSearchFind:
            open_find_or_replace(false);
            break;
        case kCmdSearchReplace:
            open_find_or_replace(true);
            break;
        case kCmdSearchFindNext:
            run_find_next(true);
            break;
        case kCmdSearchFindInFiles: {
            std::filesystem::path def_dir = workspace_root_;
            if (def_dir.empty() && !tab.path.empty()) {
                def_dir = tab.path.parent_path();
            }
            if (def_dir.empty()) {
                def_dir = std::filesystem::current_path();
            }
            if (const auto params = prompt_fif_dialog(hwnd_, def_dir); params.has_value()) {
                start_fif_async(*params);
            }
            break;
        }
        case kCmdSearchUndoRif: {
            if (last_rif_backups_.empty()) {
                ::MessageBoxW(hwnd_, L"目前沒有可復原的檔案取代備份。", L"復原檔案取代",
                              MB_ICONINFORMATION | MB_OK);
                break;
            }
            std::size_t restored = 0;
            for (const auto& [orig, bak] : last_rif_backups_) {
                std::error_code ec;
                if (std::filesystem::exists(bak, ec)) {
                    std::filesystem::copy_file(
                        bak, orig, std::filesystem::copy_options::overwrite_existing, ec);
                    if (!ec) {
                        std::filesystem::remove(bak, ec);
                        ++restored;
                    }
                }
            }
            last_rif_backups_.clear();
            const std::wstring msg = L"已從 .bak 還原 " + std::to_wstring(restored) + L" 個檔案。";
            ::MessageBoxW(hwnd_, msg.c_str(), L"復原檔案取代", MB_ICONINFORMATION | MB_OK);
            break;
        }
        case kCmdSearchToggleRegex:
            use_regex_search_ = !use_regex_search_;
            sync_menu_checks();
            break;
        case kCmdSearchGotoLine: {
            if (tab.hex_mode) {
                break;
            }
            if (const auto target = prompt_line_number(hwnd_, tab.buffer.line_count());
                target.has_value()) {
                const std::size_t idx = *target - 1;
                tab.buffer.set_selections({Sel::caret(tab.buffer.line_to_char(idx))});
                tab.top_line = idx > 3 ? (idx - 3) : 0;
                sync_tabs_ui();
            }
            break;
        }
        case kCmdSearchGotoBracket: {
            if (tab.hex_mode) {
                break;
            }
            const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
            auto m = tab.buffer.find_matching_bracket(sel.head);
            if (!m.has_value() && sel.head > 0) {
                m = tab.buffer.find_matching_bracket(sel.head - 1);
            }
            if (m.has_value()) {
                tab.buffer.set_selections({Sel::caret(*m)});
                ensure_caret_visible();
                sync_tabs_ui();
            }
            break;
        }
        case kCmdBookmarkToggle: {
            const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
            const std::size_t line = tab.buffer.char_to_line(sel.head);
            if (!tab.bookmarks.erase(line)) {
                tab.bookmarks.insert(line);
            }
            invalidate_canvases();
            break;
        }
        case kCmdBookmarkNext: {
            if (tab.bookmarks.empty()) {
                break;
            }
            const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
            const std::size_t cur = tab.buffer.char_to_line(sel.head);
            auto it = tab.bookmarks.upper_bound(cur);
            if (it == tab.bookmarks.end()) {
                it = tab.bookmarks.begin();
            }
            tab.buffer.set_selections({Sel::caret(tab.buffer.line_to_char(*it))});
            tab.top_line = *it > 3 ? (*it - 3) : 0;
            sync_tabs_ui();
            break;
        }
        case kCmdBookmarkInvert:
            tab.bookmarks = bookmarks::invert(tab.buffer, tab.bookmarks);
            invalidate_canvases();
            break;
        case kCmdBookmarkCopy:
            set_clipboard_utf8(bookmarks::collect(tab.buffer, tab.bookmarks));
            break;
        case kCmdBookmarkDelete:
            tab.buffer.apply_edits(bookmarks::deletions(tab.buffer, tab.bookmarks));
            tab.bookmarks.clear();
            sync_tabs_ui();
            break;
        case kCmdXfSortNatural:
            transform_document([](std::string_view s) {
                return textops::reorder_lines(s, textops::LineOrder::Natural);
            });
            break;
        case kCmdXfSortAsc:
            transform_document([](std::string_view s) {
                return textops::reorder_lines(s, textops::LineOrder::Ascending);
            });
            break;
        case kCmdXfSortDesc:
            transform_document([](std::string_view s) {
                return textops::reorder_lines(s, textops::LineOrder::Descending);
            });
            break;
        case kCmdXfReverse:
            transform_document([](std::string_view s) {
                return textops::reorder_lines(s, textops::LineOrder::Reverse);
            });
            break;
        case kCmdXfUnique:
            transform_document(textops::unique_lines);
            break;
        case kCmdXfDelEmpty:
            transform_document(
                [](std::string_view s) { return textops::delete_empty_lines(s, true); });
            break;
        case kCmdXfTrimLead:
            transform_document(textops::trim_leading);
            break;
        case kCmdXfTrimTrail:
            transform_document(textops::trim_trailing);
            break;
        case kCmdXfFullwidth:
            transform_document(textops::to_fullwidth);
            break;
        case kCmdXfHalfwidth:
            transform_document(textops::to_halfwidth);
            break;
        case kCmdXfTabToSpace:
            transform_document([this](std::string_view s) {
                return textops::tabs_to_spaces(s, settings_.tab_width);
            });
            break;
        case kCmdXfSpaceToTab:
            transform_document([this](std::string_view s) {
                return textops::spaces_to_tabs(s, settings_.tab_width);
            });
            break;
        case kCmdXfJsonPretty:
            cmd_format([](std::string_view s) { return fmt::format_json(s, 2); });
            break;
        case kCmdXfJsonMinify:
            cmd_format([](std::string_view s) { return fmt::format_json(s, std::nullopt); });
            break;
        case kCmdXfXmlPretty:
            cmd_format([](std::string_view s) { return fmt::format_xml(s, 2); });
            break;
        case kCmdXfS2T:
            transform_document(zhconv::s2t);
            break;
        case kCmdXfT2S:
            transform_document(zhconv::t2s);
            break;
        case kCmdViewSpellCheck:
            spell_check_enabled_ = !spell_check_enabled_;
            sync_menu_checks();
            invalidate_canvases();
            break;
        case kCmdToolsAiAssistant: {
            const auto out = show_ai_assistant_dialog(hwnd_, tab.buffer.text());
            if (out.action == AiDialogOutcome::Action::ApplyCurrent && !out.text.empty()) {
                tab.buffer.set_text(out.text);
                sync_tabs_ui();
            } else if (out.action == AiDialogOutcome::Action::CreateNewTab && !out.text.empty()) {
                add_new_tab();
                active_tab().buffer.set_text(out.text);
                sync_tabs_ui();
            }
            break;
        }
        case kCmdSpellIgnore:
            if (!spell_ctx_word_.empty()) {
                spell_.ignore_word(spell_ctx_word_);
                invalidate_canvases();
            }
            break;
        case kCmdEncUtf8:
            tab.encoding = file_io::Encoding::Utf8;
            sync_tabs_ui();
            break;
        case kCmdEncUtf8Bom:
            tab.encoding = file_io::Encoding::Utf8Bom;
            sync_tabs_ui();
            break;
        case kCmdEncUtf16Le:
            tab.encoding = file_io::Encoding::Utf16Le;
            sync_tabs_ui();
            break;
        case kCmdEncUtf16Be:
            tab.encoding = file_io::Encoding::Utf16Be;
            sync_tabs_ui();
            break;
        case kCmdEncBig5:
            tab.encoding = file_io::Encoding::Big5;
            sync_tabs_ui();
            break;
        case kCmdEncGbk:
            tab.encoding = file_io::Encoding::Gbk;
            sync_tabs_ui();
            break;
        case kCmdEncShiftJis:
            tab.encoding = file_io::Encoding::ShiftJis;
            sync_tabs_ui();
            break;
        case kCmdEncWin1252:
            tab.encoding = file_io::Encoding::Windows1252;
            sync_tabs_ui();
            break;
        case kCmdEolCrlf:
            tab.eol = file_io::Eol::Crlf;
            sync_tabs_ui();
            break;
        case kCmdEolLf:
            tab.eol = file_io::Eol::Lf;
            sync_tabs_ui();
            break;
        case kCmdEolCr:
            tab.eol = file_io::Eol::Cr;
            sync_tabs_ui();
            break;
        case kCmdViewSideWorkspace:
            side_mode_ = (side_mode_ == SideMode::Workspace) ? SideMode::None : SideMode::Workspace;
            refresh_sidebar();
            layout_children();
            sync_menu_checks();
            invalidate_toolbar();
            break;
        case kCmdViewSideFunctions:
            side_mode_ = (side_mode_ == SideMode::Functions) ? SideMode::None : SideMode::Functions;
            refresh_sidebar();
            layout_children();
            sync_menu_checks();
            invalidate_toolbar();
            break;
        case kCmdViewBottomPanel:
            show_bottom_panel_ = !show_bottom_panel_;
            layout_children();
            sync_menu_checks();
            break;
        case kCmdViewSplit:
            split_view_ = !split_view_;
            if (!split_view_) {
                active_pane_ = 0;
                diff_mode_ = false;
            } else {
                right_tab_idx_ =
                    tabs_.size() > 1 ? ((active_idx_ + 1) % tabs_.size()) : active_idx_;
            }
            layout_children();
            sync_tabs_ui();
            break;
        case kCmdViewSwitchPane:
            if (split_view_) {
                active_pane_ = 1 - active_pane_;
                ::SetFocus(active_canvas());
                sync_tabs_ui();
            }
            break;
        case kCmdViewHex:
            toggle_hex_mode();
            break;
        case kCmdViewDark:
            settings_.dark_mode = !settings_.dark_mode;
            apply_dark_titlebar();
            sync_menu_checks();
            update_toolbar_theme_tooltip();
            invalidate_toolbar();
            invalidate_canvases();
            break;
        case kCmdViewLineNumbers:
            settings_.show_line_numbers = !settings_.show_line_numbers;
            sync_tabs_ui();
            break;
        case kCmdViewWordWrap:
            settings_.word_wrap = !settings_.word_wrap;
            sync_tabs_ui();
            break;
        case kCmdViewTypewriter:
            settings_.typewriter_mode = !settings_.typewriter_mode;
            ensure_caret_visible();
            sync_tabs_ui();
            break;
        case kCmdViewZoomIn:
            settings_.font_size = std::min(48, settings_.font_size + 2);
            rebuild_fonts();
            sync_tabs_ui();
            break;
        case kCmdViewZoomOut:
            settings_.font_size = std::max(9, settings_.font_size - 2);
            rebuild_fonts();
            sync_tabs_ui();
            break;
        case kCmdViewZoomReset:
            settings_.font_size = 15;
            rebuild_fonts();
            sync_tabs_ui();
            break;
        case kCmdToolsCompare:
            if (diff_mode_) {
                diff_mode_ = false;
                sync_tabs_ui();
                break;
            }
            if (tabs_.size() < 2) {
                cmd_file_open();
            }
            if (tabs_.size() >= 2) {
                split_view_ = true;
                right_tab_idx_ = (active_idx_ + 1) % tabs_.size();
                diff_mode_ = true;
                diff_hunk_cursor_ = 0;
                layout_children();
                sync_tabs_ui();
            }
            break;
        case kCmdToolsDiffNext:
            jump_diff(true);
            break;
        case kCmdToolsDiffPrev:
            jump_diff(false);
            break;
        case kCmdToolsWordCount: {
            const auto st = textops::word_count(tab.buffer.text());
            std::ostringstream oss;
            oss << "字數（含中日韓每字計 1 字）：" << st.words << "\n字元（含空白）："
                << st.chars_with_spaces << "\n字元（不含空白）：" << st.chars_no_spaces
                << "\n中日韓字元：" << st.cjk_chars << "\n行數：" << st.lines << "\n位元組："
                << st.bytes;
            ::MessageBoxW(hwnd_, to_wide(oss.str()).c_str(), L"字數統計",
                          MB_ICONINFORMATION | MB_OK);
            break;
        }
        case kCmdToolsSymbols: {
            const auto syms = workspace::extract_symbols(tab.language, tab.buffer.text());
            std::ostringstream oss;
            if (syms.empty()) {
                oss << "目前語言 (" << tab.language << ") 未偵測到函式或標題符號。";
            } else {
                for (const auto& sym : syms) {
                    oss << "第 " << (sym.line + 1) << " 行  " << std::string(sym.depth * 2, ' ')
                        << sym.name << '\n';
                }
            }
            ::MessageBoxW(hwnd_, to_wide(oss.str()).c_str(), L"函式清單",
                          MB_ICONINFORMATION | MB_OK);
            break;
        }
        case kCmdToolsInstallShell: {
            std::string err;
            if (install_shell_context_menu(err)) {
                ::MessageBoxW(hwnd_, L"已成功安裝「使用 NotEdit 開啟」右鍵選單（僅目前使用者）。",
                              L"NotEdit", MB_ICONINFORMATION | MB_OK);
            } else {
                ::MessageBoxW(hwnd_, to_wide(err).c_str(), L"安裝失敗", MB_ICONERROR | MB_OK);
            }
            break;
        }
        case kCmdToolsUninstallShell: {
            std::string err;
            if (uninstall_shell_context_menu(err)) {
                ::MessageBoxW(hwnd_, L"已移除檔案總管右鍵選單。", L"NotEdit",
                              MB_ICONINFORMATION | MB_OK);
            } else {
                ::MessageBoxW(hwnd_, to_wide(err).c_str(), L"移除失敗", MB_ICONERROR | MB_OK);
            }
            break;
        }
        case kCmdHelpAbout:
            ::MessageBoxW(
                hwnd_,
                L"NotEdit C++20 (v0.8.0 — Full Parity)\n以現代 C++20 與原生 Windows Win32 "
                L"API 重新改寫。\n\n"
                L"支援資料夾工作區與函式清單側邊欄、跨檔尋找／取代背景面板、分割檢視與並"
                L"排 Diff (F7/F8)、工作階段與當機自動還原，並內建 28 枚 Fluent 風格高 DPI "
                L"SVG 向量圖示集與 GDI+ 工具列。",
                L"關於 NotEdit C++20", MB_ICONINFORMATION | MB_OK);
            break;
        default:
            if (id >= kCmdSpellSuggestBase &&
                id < kCmdSpellSuggestBase + spell_ctx_suggestions_.size()) {
                const std::string& rep = spell_ctx_suggestions_[id - kCmdSpellSuggestBase];
                tab.buffer.apply_edits({TextEdit{spell_ctx_start_, spell_ctx_end_, rep}});
                sync_tabs_ui();
            }
            break;
        }
    }

    search::SearchOptions current_search_options() const noexcept {
        return search::SearchOptions{
            .match_case = (find_fr_.Flags & FR_MATCHCASE) != 0,
            .whole_word = (find_fr_.Flags & FR_WHOLEWORD) != 0,
            .use_regex = use_regex_search_,
        };
    }

    void run_find_next(bool forward) {
        const std::string needle = to_utf8(find_buf_);
        if (needle.empty()) {
            return;
        }
        auto& tab = active_tab();
        try {
            const auto q = search::compile(needle, current_search_options());
            const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
            const std::size_t b0 = utf8::char_to_byte(tab.buffer.text(), sel.start());
            const std::size_t b1 = utf8::char_to_byte(tab.buffer.text(), sel.end());
            const auto match = search::find_next(q, tab.buffer.text(), b0, b1, forward);
            if (!match.has_value()) {
                ::MessageBoxW(hwnd_, L"找不到符合的文字。", L"尋找", MB_ICONINFORMATION | MB_OK);
                return;
            }
            const std::size_t c0 = utf8::byte_to_char(tab.buffer.text(), match->start);
            const std::size_t c1 = utf8::byte_to_char(tab.buffer.text(), match->end);
            tab.buffer.set_selections({Sel::range(c0, c1)});
            ensure_caret_visible();
            sync_tabs_ui();
        } catch (const std::exception& e) {
            ::MessageBoxW(hwnd_, to_wide(e.what()).c_str(), L"搜尋錯誤", MB_ICONWARNING | MB_OK);
        }
    }

    void run_replace(bool replace_all_flag) {
        const std::string needle = to_utf8(find_buf_);
        const std::string rep = to_utf8(replace_buf_);
        if (needle.empty()) {
            return;
        }
        auto& tab = active_tab();
        if (tab.hex_mode) {
            return;
        }
        try {
            const auto q = search::compile(needle, current_search_options());
            if (replace_all_flag) {
                const std::size_t count = search::count_matches(q, tab.buffer.text());
                if (count == 0) {
                    ::MessageBoxW(hwnd_, L"找不到符合的文字。", L"全部取代",
                                  MB_ICONINFORMATION | MB_OK);
                    return;
                }
                const std::string updated =
                    search::replace_all(q, tab.buffer.text(), rep, use_regex_search_);
                tab.buffer.set_text(updated);
                sync_tabs_ui();
                const std::wstring msg = L"已完成取代，共 " + std::to_wstring(count) + L" 處。";
                ::MessageBoxW(hwnd_, msg.c_str(), L"全部取代", MB_ICONINFORMATION | MB_OK);
                return;
            }

            const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
            if (!sel.is_empty()) {
                const std::size_t b0 = utf8::char_to_byte(tab.buffer.text(), sel.start());
                const std::size_t b1 = utf8::char_to_byte(tab.buffer.text(), sel.end());
                const std::string_view selected =
                    std::string_view{tab.buffer.text()}.substr(b0, b1 - b0);
                if (search::count_matches(q, selected) == 1) {
                    const std::string repl =
                        search::replace_all(q, selected, rep, use_regex_search_);
                    tab.buffer.insert_at_selections(repl);
                    sync_tabs_ui();
                }
            }
            run_find_next(true);
        } catch (const std::exception& e) {
            ::MessageBoxW(hwnd_, to_wide(e.what()).c_str(), L"取代錯誤", MB_ICONWARNING | MB_OK);
        }
    }

    std::size_t char_index_to_cell_col(std::string_view line,
                                       std::size_t char_index) const noexcept {
        const std::size_t tab_w = std::max<std::size_t>(1, settings_.tab_width);
        std::size_t col = 0;
        std::size_t pos = 0;
        std::size_t idx = 0;
        while (pos < line.size() && idx < char_index) {
            const char32_t cp = utf8::next_codepoint(line, pos);
            col += (cp == U'\t') ? (tab_w - (col % tab_w)) : utf8::char_width(cp);
            ++idx;
        }
        return col;
    }

    std::size_t cell_col_to_char_index(std::string_view line,
                                       std::size_t target_col) const noexcept {
        const std::size_t tab_w = std::max<std::size_t>(1, settings_.tab_width);
        std::size_t col = 0;
        std::size_t pos = 0;
        std::size_t idx = 0;
        while (pos < line.size()) {
            const char32_t cp = utf8::next_codepoint(line, pos);
            const std::size_t w = (cp == U'\t') ? (tab_w - (col % tab_w)) : utf8::char_width(cp);
            if (col + (w + 1) / 2 > target_col) {
                return idx;
            }
            col += w;
            ++idx;
        }
        return idx;
    }

    std::size_t hit_test_char_pos(HWND canvas, const DocumentTab& tab, int x, int y) const {
        const int top_pad = dpi_scale(4);
        const int gutter_w = compute_gutter_width(tab);
        const int text_origin_x = gutter_w + dpi_scale(12);
        const std::size_t row_idx =
            tab.top_line + static_cast<std::size_t>(std::max(0, y - top_pad) / line_h_);

        if (settings_.word_wrap) {
            const auto rows =
                tab.buffer.build_layout(current_wrap_cols(canvas, tab), settings_.tab_width);
            if (rows.empty()) {
                return 0;
            }
            const auto& vr = rows[std::min(row_idx, rows.size() - 1)];
            const std::string_view lt = tab.buffer.line_text(vr.line);
            const std::size_t line_c0 = tab.buffer.line_to_char(vr.line);
            const std::size_t seg_c0 = vr.char_start - line_c0;
            const std::size_t seg_c1 = vr.char_end - line_c0;
            const std::size_t b0 = utf8::char_to_byte(lt, seg_c0);
            const std::size_t b1 = utf8::char_to_byte(lt, seg_c1);
            const std::size_t cell_col =
                static_cast<std::size_t>(std::max(0, x - text_origin_x) / char_w_);
            return vr.char_start + cell_col_to_char_index(lt.substr(b0, b1 - b0), cell_col);
        }

        const std::size_t line = std::min(tab.buffer.line_count() - 1, row_idx);
        const std::size_t cell_col =
            tab.left_col + static_cast<std::size_t>(std::max(0, x - text_origin_x) / char_w_);
        return tab.buffer.line_to_char(line) +
               cell_col_to_char_index(tab.buffer.line_text(line), cell_col);
    }

    void draw_grid_segment(HDC hdc, int origin_x, int row_y, std::string_view seg,
                           std::size_t& cell_col, std::size_t left_col, int max_x,
                           highlight::Rgb color) const {
        if (seg.empty()) {
            return;
        }
        const std::size_t tab_w = std::max<std::size_t>(1, settings_.tab_width);
        const int y_latin =
            row_y + std::max(0, (line_h_ - static_cast<int>(tm_latin_.tmHeight)) / 2);
        const int y_cjk = row_y + std::max(0, (line_h_ - static_cast<int>(tm_cjk_.tmHeight)) / 2);
        ::SetTextColor(hdc, to_colorref(color));

        std::size_t pos = 0;
        std::wstring latin_run;
        int latin_start_x = 0;

        auto flush_latin = [&]() {
            if (latin_run.empty()) {
                return;
            }
            ::SelectObject(hdc, editor_font_);
            ::TextOutW(hdc, latin_start_x, y_latin, latin_run.c_str(),
                       static_cast<int>(latin_run.size()));
            latin_run.clear();
        };

        while (pos < seg.size()) {
            const char32_t cp = utf8::next_codepoint(seg, pos);
            if (cp == U'\t') {
                flush_latin();
                cell_col += tab_w - (cell_col % tab_w);
                continue;
            }
            const std::size_t w = utf8::char_width(cp);
            if (w == 0) {
                continue;
            }
            const int x =
                origin_x + (static_cast<int>(cell_col) - static_cast<int>(left_col)) * char_w_;
            if (x > max_x) {
                flush_latin();
                cell_col += w;
                continue;
            }
            if (cell_col + w <= left_col) {
                cell_col += w;
                continue;
            }

            if (w == 1 && cp < 0x80U) {
                if (latin_run.empty()) {
                    latin_start_x = x;
                }
                latin_run.push_back(static_cast<wchar_t>(cp));
            } else {
                flush_latin();
                std::string single_u8;
                utf8::append_codepoint(single_u8, cp);
                const std::wstring ws = to_wide(single_u8);
                ::SelectObject(hdc, w == 2 ? cjk_font_ : editor_font_);
                SIZE sz{};
                ::GetTextExtentPoint32W(hdc, ws.c_str(), static_cast<int>(ws.size()), &sz);
                const int box_w = static_cast<int>(w) * char_w_;
                const int offset_x = std::max(0, (box_w - static_cast<int>(sz.cx)) / 2);
                ::TextOutW(hdc, x + offset_x, w == 2 ? y_cjk : y_latin, ws.c_str(),
                           static_cast<int>(ws.size()));
            }
            cell_col += w;
        }
        flush_latin();
    }

    void paint_hex_view(HDC mem_dc, const DocumentTab& tab, const highlight::Palette& pal, int h) {
        const int top_pad = dpi_scale(4);
        const int visible_rows = (h / line_h_) + 2;
        const int y_off = std::max(0, (line_h_ - static_cast<int>(tm_latin_.tmHeight)) / 2);
        const COLORREF active_bg =
            settings_.dark_mode ? RGB(0x26, 0x4F, 0x78) : RGB(0xB6, 0xD7, 0xFF);
        const COLORREF companion_bg =
            settings_.dark_mode ? RGB(0x3A, 0x4A, 0x3A) : RGB(0xE2, 0xEC, 0xF8);

        GdiObjectGuard act_brush(::CreateSolidBrush(active_bg));
        GdiObjectGuard comp_brush(::CreateSolidBrush(companion_bg));
        ::SelectObject(mem_dc, editor_font_);

        const int origin_x = dpi_scale(12);
        for (int r = 0; r < visible_rows; ++r) {
            const auto offset = (tab.top_line + static_cast<std::size_t>(r)) * kHexRowWidth;
            if (offset >= tab.hex_buf->size() && !(r == 0 && tab.hex_buf->size() == 0)) {
                break;
            }
            const int y = top_pad + r * line_h_;

            if (tab.hex_pos >= offset && tab.hex_pos < offset + kHexRowWidth) {
                const int col_in_row = static_cast<int>(tab.hex_pos - offset);
                const int hex_char_col = 10 + col_in_row * 3 + (col_in_row >= 8 ? 1 : 0);
                const int ascii_char_col = 10 + 16 * 3 + 3 + col_in_row;
                RECT hex_rc{origin_x + hex_char_col * char_w_, y,
                            origin_x + (hex_char_col + 2) * char_w_, y + line_h_};
                RECT asc_rc{origin_x + ascii_char_col * char_w_, y,
                            origin_x + (ascii_char_col + 1) * char_w_, y + line_h_};
                ::FillRect(
                    mem_dc, &hex_rc,
                    static_cast<HBRUSH>(tab.hex_ascii_pane ? comp_brush.get() : act_brush.get()));
                ::FillRect(
                    mem_dc, &asc_rc,
                    static_cast<HBRUSH>(tab.hex_ascii_pane ? act_brush.get() : comp_brush.get()));
            }

            ::SetTextColor(mem_dc, to_colorref(pal.plain));
            const std::wstring row_w = to_wide(tab.hex_buf->format_row(offset));
            ::TextOutW(mem_dc, origin_x, y + y_off, row_w.c_str(), static_cast<int>(row_w.size()));
        }
    }

    void paint_canvas(HWND canvas, HDC hdc, const RECT& rc) {
        const int w = rc.right - rc.left;
        const int h = rc.bottom - rc.top;
        if (w <= 0 || h <= 0 || tabs_.empty()) {
            return;
        }
        const int pane = (canvas == canvas_right_) ? 1 : 0;
        const auto& tab = tabs_[tab_index_for_pane(pane)];
        const bool is_focused_pane = (pane == active_pane_);

        HDC mem_dc = ::CreateCompatibleDC(hdc);
        GdiObjectGuard bmp(::CreateCompatibleBitmap(hdc, w, h));
        HGDIOBJ old_bmp = ::SelectObject(mem_dc, bmp.get());
        HGDIOBJ old_font = ::SelectObject(mem_dc, editor_font_);

        const highlight::Palette pal =
            settings_.dark_mode ? highlight::one_dark_palette() : highlight::github_light_palette();
        const COLORREF bg_col = to_colorref(pal.background);
        const COLORREF gutter_bg =
            settings_.dark_mode ? RGB(0x1E, 0x1E, 0x1E) : RGB(0xF6, 0xF8, 0xFA);
        const COLORREF gutter_fg =
            settings_.dark_mode ? RGB(0x85, 0x85, 0x85) : RGB(0x6E, 0x77, 0x81);
        const COLORREF gutter_active_fg =
            settings_.dark_mode ? RGB(0xE6, 0xED, 0xF3) : RGB(0x24, 0x29, 0x2F);
        const COLORREF border_col =
            is_focused_pane && split_view_
                ? RGB(0x2F, 0x81, 0xF7)
                : (settings_.dark_mode ? RGB(0x3C, 0x3C, 0x3C) : RGB(0xD0, 0xD7, 0xDE));
        const COLORREF curline_bg =
            settings_.dark_mode ? RGB(0x2A, 0x2D, 0x2E) : RGB(0xEE, 0xF4, 0xFC);
        const COLORREF sel_bg = settings_.dark_mode ? RGB(0x26, 0x4F, 0x78) : RGB(0xB6, 0xD7, 0xFF);
        const COLORREF mark_bg =
            settings_.dark_mode ? RGB(0x3A, 0x5A, 0x3A) : RGB(0xB4, 0xF0, 0xB4);
        const COLORREF bracket_bg =
            settings_.dark_mode ? RGB(0x5A, 0x4A, 0x20) : RGB(0xFF, 0xD9, 0x7A);
        const COLORREF diff_add_bg =
            settings_.dark_mode ? RGB(0x1F, 0x4A, 0x2A) : RGB(0xD4, 0xF8, 0xD4);
        const COLORREF diff_del_bg =
            settings_.dark_mode ? RGB(0x5A, 0x2A, 0x2A) : RGB(0xFF, 0xD7, 0xD7);
        const COLORREF diff_chg_bg =
            settings_.dark_mode ? RGB(0x4A, 0x45, 0x20) : RGB(0xFF, 0xF3, 0xC4);

        GdiObjectGuard bg_brush(::CreateSolidBrush(bg_col));
        ::FillRect(mem_dc, &rc, static_cast<HBRUSH>(bg_brush.get()));

        const int gutter_w = compute_gutter_width(tab);
        const int text_origin_x = gutter_w + dpi_scale(12);

        if (gutter_w > 0) {
            RECT gr{0, 0, gutter_w, h};
            GdiObjectGuard gb(::CreateSolidBrush(gutter_bg));
            ::FillRect(mem_dc, &gr, static_cast<HBRUSH>(gb.get()));
        }

        {
            GdiObjectGuard bpen(
                ::CreatePen(PS_SOLID, is_focused_pane && split_view_ ? 2 : 1, border_col));
            HGDIOBJ op = ::SelectObject(mem_dc, bpen.get());
            ::MoveToEx(mem_dc, 0, 0, nullptr);
            ::LineTo(mem_dc, w, 0);
            if (gutter_w > 0) {
                GdiObjectGuard gpen(::CreatePen(PS_SOLID, 1,
                                                settings_.dark_mode ? RGB(0x3C, 0x3C, 0x3C)
                                                                    : RGB(0xD0, 0xD7, 0xDE)));
                ::SelectObject(mem_dc, gpen.get());
                ::MoveToEx(mem_dc, gutter_w - 1, 0, nullptr);
                ::LineTo(mem_dc, gutter_w - 1, h);
            }
            ::SelectObject(mem_dc, op);
        }

        ::SetBkMode(mem_dc, TRANSPARENT);
        if (tab.hex_mode && tab.hex_buf.has_value()) {
            paint_hex_view(mem_dc, tab, pal, h);
        } else {
            const int top_pad = dpi_scale(4);
            const int visible_rows = (h / line_h_) + 2;
            const auto& sels = tab.buffer.selections();
            const Sel primary_sel = sels[tab.buffer.primary_selection()];
            const std::size_t caret_line = tab.buffer.char_to_line(primary_sel.head);

            std::optional<std::pair<std::size_t, std::size_t>> bracket_pair;
            if (const auto m = tab.buffer.find_matching_bracket(primary_sel.head); m.has_value()) {
                bracket_pair = {primary_sel.head, *m};
            } else if (primary_sel.head > 0) {
                if (const auto m2 = tab.buffer.find_matching_bracket(primary_sel.head - 1);
                    m2.has_value()) {
                    bracket_pair = {primary_sel.head - 1, *m2};
                }
            }

            std::string mark_needle;
            if (!primary_sel.is_empty() && (primary_sel.end() - primary_sel.start()) >= 2 &&
                (primary_sel.end() - primary_sel.start()) <= 64) {
                const std::size_t b0 = utf8::char_to_byte(tab.buffer.text(), primary_sel.start());
                const std::size_t b1 = utf8::char_to_byte(tab.buffer.text(), primary_sel.end());
                const std::string_view sv = std::string_view{tab.buffer.text()}.substr(b0, b1 - b0);
                if (sv.find('\n') == std::string_view::npos &&
                    sv.find(' ') == std::string_view::npos) {
                    mark_needle = std::string(sv);
                }
            }

            GdiObjectGuard cur_brush(::CreateSolidBrush(curline_bg));
            GdiObjectGuard sel_brush(::CreateSolidBrush(sel_bg));
            GdiObjectGuard mark_brush(::CreateSolidBrush(mark_bg));
            GdiObjectGuard brk_brush(::CreateSolidBrush(bracket_bg));
            GdiObjectGuard add_brush(::CreateSolidBrush(diff_add_bg));
            GdiObjectGuard del_brush(::CreateSolidBrush(diff_del_bg));
            GdiObjectGuard chg_brush(::CreateSolidBrush(diff_chg_bg));
            GdiObjectGuard bm_brush(::CreateSolidBrush(RGB(0x2F, 0x81, 0xF7)));
            GdiObjectGuard bm_pen(::CreatePen(PS_SOLID, 1, RGB(0x2F, 0x81, 0xF7)));

            const auto& diff_map = (pane == 0) ? diff_left_tags_ : diff_right_tags_;

            std::vector<VisualRow> layout_rows;
            if (settings_.word_wrap) {
                layout_rows =
                    tab.buffer.build_layout(current_wrap_cols(canvas, tab), settings_.tab_width);
            }

            for (int r = 0; r < visible_rows; ++r) {
                const std::size_t row_idx = tab.top_line + static_cast<std::size_t>(r);
                VisualRow vr{};
                if (settings_.word_wrap) {
                    if (row_idx >= layout_rows.size()) {
                        break;
                    }
                    vr = layout_rows[row_idx];
                } else {
                    if (row_idx >= tab.buffer.line_count()) {
                        break;
                    }
                    const std::size_t c0 = tab.buffer.line_to_char(row_idx);
                    vr = VisualRow{row_idx, c0,
                                   c0 + utf8::char_count(tab.buffer.line_text(row_idx)), false};
                }

                const int y = top_pad + r * line_h_;
                const bool is_cur_line = (vr.line == caret_line);

                if (diff_mode_) {
                    if (const auto dit = diff_map.find(vr.line); dit != diff_map.end()) {
                        RECT lr{gutter_w, y, w, y + line_h_};
                        HBRUSH b = static_cast<HBRUSH>(chg_brush.get());
                        if (dit->second == workspace::DiffTag::Added) {
                            b = static_cast<HBRUSH>(add_brush.get());
                        } else if (dit->second == workspace::DiffTag::Deleted) {
                            b = static_cast<HBRUSH>(del_brush.get());
                        }
                        ::FillRect(mem_dc, &lr, b);
                    } else if (is_cur_line) {
                        RECT lr{gutter_w, y, w, y + line_h_};
                        ::FillRect(mem_dc, &lr, static_cast<HBRUSH>(cur_brush.get()));
                    }
                } else if (is_cur_line) {
                    RECT lr{gutter_w, y, w, y + line_h_};
                    ::FillRect(mem_dc, &lr, static_cast<HBRUSH>(cur_brush.get()));
                }

                if (gutter_w > 0 && !vr.is_continuation) {
                    if (tab.bookmarks.contains(vr.line)) {
                        const int rad = std::max(3, dpi_scale(4));
                        const int cx = dpi_scale(10);
                        const int cy = y + line_h_ / 2;
                        HGDIOBJ ob = ::SelectObject(mem_dc, bm_brush.get());
                        HGDIOBJ op = ::SelectObject(mem_dc, bm_pen.get());
                        ::Ellipse(mem_dc, cx - rad, cy - rad, cx + rad, cy + rad);
                        ::SelectObject(mem_dc, op);
                        ::SelectObject(mem_dc, ob);
                    }
                    ::SelectObject(mem_dc, is_cur_line ? editor_font_bold_ : editor_font_);
                    ::SetTextColor(mem_dc, is_cur_line ? gutter_active_fg : gutter_fg);
                    const std::wstring lnum = std::to_wstring(vr.line + 1);
                    RECT nr{dpi_scale(18), y, gutter_w - dpi_scale(10), y + line_h_};
                    ::DrawTextW(mem_dc, lnum.c_str(), static_cast<int>(lnum.size()), &nr,
                                DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                }

                const std::string_view full_line = tab.buffer.line_text(vr.line);
                const std::size_t line_c0 = tab.buffer.line_to_char(vr.line);
                const std::size_t seg_c0 = vr.char_start - line_c0;
                const std::size_t seg_c1 = vr.char_end - line_c0;
                const std::size_t seg_b0 = utf8::char_to_byte(full_line, seg_c0);
                const std::size_t seg_b1 = utf8::char_to_byte(full_line, seg_c1);
                const std::string_view seg_line = full_line.substr(seg_b0, seg_b1 - seg_b0);

                const int saved_dc = ::SaveDC(mem_dc);
                ::IntersectClipRect(mem_dc, gutter_w, y, w, y + line_h_);

                if (!mark_needle.empty()) {
                    std::size_t find_pos = 0;
                    while ((find_pos = seg_line.find(mark_needle, find_pos)) !=
                           std::string_view::npos) {
                        const std::size_t mc0 = utf8::byte_to_char(seg_line, find_pos);
                        const std::size_t mc1 =
                            utf8::byte_to_char(seg_line, find_pos + mark_needle.size());
                        const std::size_t col0 = char_index_to_cell_col(seg_line, mc0);
                        const std::size_t col1 = char_index_to_cell_col(seg_line, mc1);
                        RECT mr{
                            text_origin_x +
                                (static_cast<int>(col0) - static_cast<int>(tab.left_col)) * char_w_,
                            y,
                            text_origin_x +
                                (static_cast<int>(col1) - static_cast<int>(tab.left_col)) * char_w_,
                            y + line_h_};
                        ::FillRect(mem_dc, &mr, static_cast<HBRUSH>(mark_brush.get()));
                        find_pos += mark_needle.size();
                    }
                }

                if (bracket_pair.has_value()) {
                    for (const std::size_t bp : {bracket_pair->first, bracket_pair->second}) {
                        if (bp >= vr.char_start && bp < vr.char_end) {
                            const std::size_t col0 =
                                char_index_to_cell_col(seg_line, bp - vr.char_start);
                            RECT br{text_origin_x +
                                        (static_cast<int>(col0) - static_cast<int>(tab.left_col)) *
                                            char_w_,
                                    y,
                                    text_origin_x + (static_cast<int>(col0 + 1) -
                                                     static_cast<int>(tab.left_col)) *
                                                        char_w_,
                                    y + line_h_};
                            ::FillRect(mem_dc, &br, static_cast<HBRUSH>(brk_brush.get()));
                        }
                    }
                }

                for (const Sel& sel : sels) {
                    if (!sel.is_empty() && sel.end() > vr.char_start && sel.start() < vr.char_end) {
                        const std::size_t s0 = std::max(sel.start(), vr.char_start) - vr.char_start;
                        const std::size_t s1 = std::min(sel.end(), vr.char_end) - vr.char_start;
                        const std::size_t col0 = char_index_to_cell_col(seg_line, s0);
                        const std::size_t col1 = char_index_to_cell_col(seg_line, s1);
                        RECT sr{
                            text_origin_x +
                                (static_cast<int>(col0) - static_cast<int>(tab.left_col)) * char_w_,
                            y,
                            text_origin_x +
                                (static_cast<int>(col1) - static_cast<int>(tab.left_col)) * char_w_,
                            y + line_h_};
                        if (sr.right > sr.left) {
                            ::FillRect(mem_dc, &sr, static_cast<HBRUSH>(sel_brush.get()));
                        }
                    }
                }

                const auto toks = highlight::tokenize_line(tab.language, full_line);
                std::size_t cell_col = 0;
                std::size_t byte_cursor = seg_b0;
                for (const auto& tok : toks) {
                    const std::size_t t0 = std::max(tok.start, seg_b0);
                    const std::size_t t1 = std::min(tok.start + tok.length, seg_b1);
                    if (t1 <= t0) {
                        continue;
                    }
                    if (t0 > byte_cursor) {
                        draw_grid_segment(mem_dc, text_origin_x, y,
                                          full_line.substr(byte_cursor, t0 - byte_cursor), cell_col,
                                          tab.left_col, w, pal.plain);
                    }
                    highlight::Rgb col = pal.plain;
                    switch (tok.kind) {
                    case highlight::TokenKind::Keyword:
                        col = pal.keyword;
                        break;
                    case highlight::TokenKind::Type:
                        col = pal.type;
                        break;
                    case highlight::TokenKind::String:
                        col = pal.string_lit;
                        break;
                    case highlight::TokenKind::Comment:
                        col = pal.comment;
                        break;
                    case highlight::TokenKind::Number:
                        col = pal.number;
                        break;
                    case highlight::TokenKind::Preprocessor:
                        col = pal.preprocessor;
                        break;
                    default:
                        col = pal.plain;
                        break;
                    }
                    draw_grid_segment(mem_dc, text_origin_x, y, full_line.substr(t0, t1 - t0),
                                      cell_col, tab.left_col, w, col);
                    byte_cursor = t1;
                }
                if (byte_cursor < seg_b1) {
                    draw_grid_segment(mem_dc, text_origin_x, y,
                                      full_line.substr(byte_cursor, seg_b1 - byte_cursor), cell_col,
                                      tab.left_col, w, pal.plain);
                }

                if (spell_check_enabled_ &&
                    (tab.language == "plain" || tab.language == "markdown")) {
                    const auto errs = spell_.check_line(seg_line);
                    if (!errs.empty()) {
                        GdiObjectGuard sp_pen(::CreatePen(
                            PS_DOT, 1,
                            settings_.dark_mode ? RGB(0xF8, 0x51, 0x49) : RGB(0xD1, 0x24, 0x2F)));
                        HGDIOBJ op = ::SelectObject(mem_dc, sp_pen.get());
                        const int uy = y + line_h_ - dpi_scale(2);
                        for (const auto& ms : errs) {
                            const std::size_t mc0 = utf8::byte_to_char(seg_line, ms.byte_start);
                            const std::size_t mc1 = utf8::byte_to_char(seg_line, ms.byte_end);
                            const int x0 =
                                text_origin_x +
                                (static_cast<int>(char_index_to_cell_col(seg_line, mc0)) -
                                 static_cast<int>(tab.left_col)) *
                                    char_w_;
                            const int x1 =
                                text_origin_x +
                                (static_cast<int>(char_index_to_cell_col(seg_line, mc1)) -
                                 static_cast<int>(tab.left_col)) *
                                    char_w_;
                            ::MoveToEx(mem_dc, x0, uy, nullptr);
                            ::LineTo(mem_dc, x1, uy);
                        }
                        ::SelectObject(mem_dc, op);
                    }
                }

                if (caret_visible_ && is_focused_pane) {
                    GdiObjectGuard caret_brush(::CreateSolidBrush(to_colorref(pal.plain)));
                    for (const Sel& sel : sels) {
                        if (sel.head >= vr.char_start && sel.head <= vr.char_end &&
                            !(vr.is_continuation && sel.head == vr.char_start)) {
                            const std::size_t caret_col =
                                char_index_to_cell_col(seg_line, sel.head - vr.char_start);
                            const int cx = text_origin_x + (static_cast<int>(caret_col) -
                                                            static_cast<int>(tab.left_col)) *
                                                               char_w_;
                            if (cx >= gutter_w && cx < w) {
                                const int cw =
                                    overwrite_mode_ ? char_w_ : std::max(2, dpi_scale(2));
                                RECT cr{cx, y + dpi_scale(2), cx + cw, y + line_h_ - dpi_scale(2)};
                                ::FillRect(mem_dc, &cr, static_cast<HBRUSH>(caret_brush.get()));
                            }
                        }
                    }
                }
                ::RestoreDC(mem_dc, saved_dc);
            }
        }

        ::BitBlt(hdc, 0, 0, w, h, mem_dc, 0, 0, SRCCOPY);
        ::SelectObject(mem_dc, old_font);
        ::SelectObject(mem_dc, old_bmp);
        ::DeleteDC(mem_dc);
    }

    void handle_hex_char(wchar_t wch) {
        auto& tab = active_tab();
        if (!tab.hex_buf.has_value()) {
            return;
        }
        if (wch == L'\t') {
            tab.hex_ascii_pane = !tab.hex_ascii_pane;
            tab.hex_low_nibble = false;
            sync_tabs_ui();
            return;
        }
        if (wch == L'\b') {
            if (!tab.hex_buf->is_mapped() && tab.hex_pos > 0) {
                --tab.hex_pos;
                if (tab.hex_buf->erase(tab.hex_pos)) {
                    tab.hex_modified = true;
                    sync_tabs_ui();
                }
            }
            return;
        }
        if (tab.hex_ascii_pane) {
            if (wch >= 0x20 && wch <= 0x7E) {
                const auto byte = static_cast<std::uint8_t>(wch);
                const bool ok = overwrite_mode_ ? tab.hex_buf->set(tab.hex_pos, byte)
                                                : tab.hex_buf->insert(tab.hex_pos, byte);
                if (ok) {
                    tab.hex_modified = true;
                    if (tab.hex_pos + 1 < tab.hex_buf->size()) {
                        ++tab.hex_pos;
                    }
                    ensure_caret_visible();
                    sync_tabs_ui();
                }
            }
            return;
        }
        const int nib = hex_nibble_from_wchar(wch);
        if (nib < 0) {
            return;
        }
        const auto cur = tab.hex_buf->get(tab.hex_pos).value_or(0);
        const std::uint8_t next_val =
            tab.hex_low_nibble
                ? static_cast<std::uint8_t>((cur & 0xF0U) | static_cast<std::uint8_t>(nib))
                : static_cast<std::uint8_t>((static_cast<std::uint8_t>(nib) << 4U) | (cur & 0x0FU));
        if (tab.hex_buf->set(tab.hex_pos, next_val)) {
            tab.hex_modified = true;
            if (tab.hex_low_nibble) {
                tab.hex_low_nibble = false;
                if (tab.hex_pos + 1 < tab.hex_buf->size()) {
                    ++tab.hex_pos;
                }
            } else {
                tab.hex_low_nibble = true;
            }
            ensure_caret_visible();
            sync_tabs_ui();
        }
    }

    void handle_char(wchar_t wch) {
        auto& tab = active_tab();
        if (tab.hex_mode) {
            handle_hex_char(wch);
            return;
        }
        if (wch == L'\r') {
            const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
            const std::size_t line = tab.buffer.char_to_line(sel.head);
            std::string insert_str = "\n";
            if (tab.language == "markdown") {
                if (const auto cont = markdown_list_next(tab.buffer.line_text(line));
                    cont.has_value() && !cont->item_is_empty) {
                    insert_str += cont->prefix;
                }
            }
            tab.buffer.insert_at_selections(insert_str);
            ensure_caret_visible();
            sync_tabs_ui();
            return;
        }
        if (wch == L'\b') {
            auto sels = tab.buffer.selections();
            for (Sel& s : sels) {
                if (s.is_empty() && s.head > 0) {
                    s = Sel::range(s.head - 1, s.head);
                }
            }
            tab.buffer.set_selections(std::move(sels), tab.buffer.primary_selection());
            tab.buffer.insert_at_selections("");
            ensure_caret_visible();
            sync_tabs_ui();
            return;
        }
        if (wch == L'\t') {
            tab.buffer.insert_at_selections(
                tab.language == "json" ? std::string(settings_.tab_width, ' ') : "\t");
            ensure_caret_visible();
            sync_tabs_ui();
            return;
        }
        if (wch < 0x20) {
            return;
        }
        if (overwrite_mode_) {
            auto sels = tab.buffer.selections();
            const std::size_t max_chars = tab.buffer.char_length();
            for (Sel& s : sels) {
                if (s.is_empty() && s.head < max_chars) {
                    const std::size_t b = utf8::char_to_byte(tab.buffer.text(), s.head);
                    if (tab.buffer.text()[b] != '\n') {
                        s = Sel::range(s.head, s.head + 1);
                    }
                }
            }
            tab.buffer.set_selections(std::move(sels), tab.buffer.primary_selection());
        }
        const std::wstring ws(1, wch);
        tab.buffer.insert_at_selections(to_utf8(ws));
        ensure_caret_visible();
        sync_tabs_ui();
    }

    void handle_keydown(WPARAM vk) {
        auto& tab = active_tab();
        if (vk == VK_INSERT) {
            overwrite_mode_ = !overwrite_mode_;
            update_status_bar();
            invalidate_canvases();
            return;
        }
        if (tab.hex_mode && tab.hex_buf.has_value()) {
            const std::uint64_t sz = tab.hex_buf->size();
            switch (vk) {
            case VK_LEFT:
                if (tab.hex_pos > 0) {
                    --tab.hex_pos;
                }
                break;
            case VK_RIGHT:
                if (tab.hex_pos + 1 < sz) {
                    ++tab.hex_pos;
                }
                break;
            case VK_UP:
                tab.hex_pos = tab.hex_pos >= kHexRowWidth ? (tab.hex_pos - kHexRowWidth) : 0;
                break;
            case VK_DOWN:
                if (tab.hex_pos + kHexRowWidth < sz) {
                    tab.hex_pos += kHexRowWidth;
                }
                break;
            case VK_DELETE:
                if (!tab.hex_buf->is_mapped() && tab.hex_buf->erase(tab.hex_pos)) {
                    tab.hex_modified = true;
                }
                break;
            default:
                return;
            }
            tab.hex_low_nibble = false;
            ensure_caret_visible();
            sync_tabs_ui();
            return;
        }

        const bool shift = (::GetKeyState(VK_SHIFT) & 0x8000) != 0;
        const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
        std::size_t new_head = sel.head;
        const std::size_t max_pos = tab.buffer.char_length();
        const std::size_t line = tab.buffer.char_to_line(sel.head);
        const std::size_t line_start = tab.buffer.line_to_char(line);
        const std::size_t col = sel.head - line_start;
        const std::size_t page = static_cast<std::size_t>(visible_line_count(active_canvas()));

        switch (vk) {
        case VK_ESCAPE:
            if (tab.buffer.selections().size() > 1) {
                tab.buffer.set_selections({sel});
                sync_tabs_ui();
            }
            return;
        case VK_LEFT:
            if (new_head > 0) {
                --new_head;
            }
            break;
        case VK_RIGHT:
            if (new_head < max_pos) {
                ++new_head;
            }
            break;
        case VK_UP:
            if (line > 0) {
                const std::size_t prev_len = utf8::char_count(tab.buffer.line_text(line - 1));
                new_head = tab.buffer.line_to_char(line - 1) + std::min(col, prev_len);
            }
            break;
        case VK_DOWN:
            if (line + 1 < tab.buffer.line_count()) {
                const std::size_t next_len = utf8::char_count(tab.buffer.line_text(line + 1));
                new_head = tab.buffer.line_to_char(line + 1) + std::min(col, next_len);
            }
            break;
        case VK_PRIOR: {
            const std::size_t target_line = line > page ? (line - page) : 0;
            const std::size_t len = utf8::char_count(tab.buffer.line_text(target_line));
            new_head = tab.buffer.line_to_char(target_line) + std::min(col, len);
            break;
        }
        case VK_NEXT: {
            const std::size_t target_line = std::min(tab.buffer.line_count() - 1, line + page);
            const std::size_t len = utf8::char_count(tab.buffer.line_text(target_line));
            new_head = tab.buffer.line_to_char(target_line) + std::min(col, len);
            break;
        }
        case VK_HOME:
            new_head = line_start;
            break;
        case VK_END:
            new_head = line_start + utf8::char_count(tab.buffer.line_text(line));
            break;
        case VK_DELETE: {
            auto sels = tab.buffer.selections();
            for (Sel& s : sels) {
                if (s.is_empty() && s.head < max_pos) {
                    s = Sel::range(s.head, s.head + 1);
                }
            }
            tab.buffer.set_selections(std::move(sels), tab.buffer.primary_selection());
            tab.buffer.insert_at_selections("");
            ensure_caret_visible();
            sync_tabs_ui();
            return;
        }
        default:
            return;
        }

        tab.buffer.set_selections(
            {shift ? Sel::range(sel.anchor, new_head) : Sel::caret(new_head)});
        ensure_caret_visible();
        caret_visible_ = true;
        update_status_bar();
        update_scrollbars();
        invalidate_canvases();
    }

    static LRESULT CALLBACK main_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        MainWindow* self = nullptr;
        if (msg == WM_NCCREATE) {
            const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lp);
            self = static_cast<MainWindow*>(cs->lpCreateParams);
            ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            self->hwnd_ = hwnd;
        } else {
            self = reinterpret_cast<MainWindow*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }

        if (self != nullptr && msg == self->find_msg_id_ && self->find_msg_id_ != 0) {
            const auto* fr = reinterpret_cast<const FINDREPLACEW*>(lp);
            if ((fr->Flags & FR_DIALOGTERM) != 0) {
                self->find_dlg_ = nullptr;
            } else if ((fr->Flags & FR_FINDNEXT) != 0) {
                self->run_find_next((fr->Flags & FR_DOWN) != 0);
            } else if ((fr->Flags & FR_REPLACE) != 0) {
                self->run_replace(false);
            } else if ((fr->Flags & FR_REPLACEALL) != 0) {
                self->run_replace(true);
            }
            return 0;
        }

        if (self != nullptr) {
            switch (msg) {
            case kMsgFifDone:
                self->handle_fif_done();
                return 0;
            case WM_COPYDATA: {
                const auto* cds = reinterpret_cast<const COPYDATASTRUCT*>(lp);
                if (cds != nullptr && cds->dwData == 0x4E454454U && cds->lpData != nullptr &&
                    cds->cbData > 0) {
                    const std::string_view payload(static_cast<const char*>(cds->lpData),
                                                   cds->cbData);
                    std::size_t pos = 0;
                    while (pos < payload.size()) {
                        const std::size_t nl = payload.find('\n', pos);
                        const std::string_view line = (nl == std::string_view::npos)
                                                          ? payload.substr(pos)
                                                          : payload.substr(pos, nl - pos);
                        if (!line.empty()) {
                            const std::filesystem::path p(line);
                            if (std::filesystem::is_directory(p)) {
                                self->workspace_root_ = p;
                                self->side_mode_ = SideMode::Workspace;
                                self->refresh_sidebar();
                                self->layout_children();
                            } else if (std::filesystem::is_regular_file(p)) {
                                self->open_file_path(p);
                            }
                        }
                        if (nl == std::string_view::npos) {
                            break;
                        }
                        pos = nl + 1;
                    }
                }
                return 1;
            }
            case WM_SIZE:
                self->layout_children();
                return 0;
            case WM_DPICHANGED: {
                self->dpi_ = HIWORD(wp);
                const auto* suggested = reinterpret_cast<const RECT*>(lp);
                self->icon_registry_.clear_cache();
                self->rebuild_fonts();
                ::SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                               suggested->right - suggested->left,
                               suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
                self->layout_children();
                self->refresh_toolbar_tooltips();
                self->invalidate_toolbar();
                self->invalidate_canvases();
                return 0;
            }
            case WM_COMMAND: {
                const WORD id = LOWORD(wp);
                const WORD code = HIWORD(wp);
                if (id == kIdSidebar) {
                    const LRESULT sel = ::SendMessageW(self->side_hwnd_, LB_GETCURSEL, 0, 0);
                    if (sel != LB_ERR) {
                        const auto idx = static_cast<std::size_t>(sel);
                        if (self->side_mode_ == SideMode::Workspace &&
                            idx < self->side_tree_rows_.size()) {
                            const auto row = self->side_tree_rows_[idx];
                            if (row.is_dir && code == LBN_SELCHANGE) {
                                if (!self->workspace_expanded_.erase(row.path)) {
                                    self->workspace_expanded_.insert(row.path);
                                }
                                self->refresh_sidebar();
                            } else if (!row.is_dir && code == LBN_DBLCLK) {
                                self->open_file_path(row.path);
                                ::SetFocus(self->active_canvas());
                            }
                        } else if (self->side_mode_ == SideMode::Functions &&
                                   code == LBN_SELCHANGE && idx < self->side_symbols_.size()) {
                            const std::size_t line = self->side_symbols_[idx].line;
                            auto& tab = self->active_tab();
                            tab.buffer.set_selections({Sel::caret(tab.buffer.line_to_char(line))});
                            tab.top_line = line > 3 ? (line - 3) : 0;
                            self->sync_tabs_ui();
                            ::SetFocus(self->active_canvas());
                        }
                    }
                    return 0;
                }
                if (id == kIdBottomList && code == LBN_DBLCLK) {
                    const LRESULT sel = ::SendMessageW(self->bottom_hwnd_, LB_GETCURSEL, 0, 0);
                    if (sel != LB_ERR && static_cast<std::size_t>(sel) < self->fif_hits_.size()) {
                        const auto& hit = self->fif_hits_[static_cast<std::size_t>(sel)];
                        self->open_file_path(hit.path);
                        auto& tab = self->active_tab();
                        const std::size_t line = hit.line > 0 ? (hit.line - 1) : 0;
                        tab.buffer.set_selections({Sel::caret(tab.buffer.line_to_char(line))});
                        tab.top_line = line > 3 ? (line - 3) : 0;
                        self->sync_tabs_ui();
                        ::SetFocus(self->active_canvas());
                    }
                    return 0;
                }
                self->handle_command(id);
                return 0;
            }
            case WM_CONTEXTMENU: {
                const HWND target = reinterpret_cast<HWND>(wp);
                POINT pt{static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))};
                if (target == self->tab_hwnd_) {
                    self->show_tab_context_menu(pt);
                    return 0;
                }
                if (target == self->canvas_left_ || target == self->canvas_right_) {
                    self->active_pane_ = (target == self->canvas_right_) ? 1 : 0;
                    self->show_editor_context_menu(pt);
                    return 0;
                }
                break;
            }
            case WM_NOTIFY: {
                const auto* nm = reinterpret_cast<const NMHDR*>(lp);
                if (nm->idFrom == kIdTabCtrl && nm->code == TCN_SELCHANGE) {
                    const int idx = TabCtrl_GetCurSel(self->tab_hwnd_);
                    if (idx >= 0 && static_cast<std::size_t>(idx) < self->tabs_.size()) {
                        if (self->split_view_ && self->active_pane_ == 1) {
                            self->right_tab_idx_ = static_cast<std::size_t>(idx);
                        } else {
                            self->active_idx_ = static_cast<std::size_t>(idx);
                        }
                        self->sync_tabs_ui();
                        ::SetFocus(self->active_canvas());
                    }
                }
                return 0;
            }
            case WM_DROPFILES: {
                auto* hdrop = reinterpret_cast<HDROP>(wp);
                const UINT count = ::DragQueryFileW(hdrop, 0xFFFFFFFFU, nullptr, 0);
                for (UINT i = 0; i < count; ++i) {
                    wchar_t path_buf[MAX_PATH]{};
                    if (::DragQueryFileW(hdrop, i, path_buf, MAX_PATH) > 0) {
                        const std::filesystem::path p(path_buf);
                        if (std::filesystem::is_directory(p)) {
                            self->workspace_root_ = p;
                            self->side_mode_ = SideMode::Workspace;
                            self->refresh_sidebar();
                            self->layout_children();
                        } else {
                            self->open_file_path(p);
                        }
                    }
                }
                ::DragFinish(hdrop);
                return 0;
            }
            case WM_TIMER:
                if (wp == kTimerCaret) {
                    self->caret_visible_ = !self->caret_visible_;
                    self->invalidate_canvases();
                } else if (wp == kTimerRecovery) {
                    self->write_periodic_recovery();
                }
                return 0;
            case WM_CLOSE:
                self->save_session_on_exit();
                ::DestroyWindow(hwnd);
                return 0;
            case WM_DESTROY:
                ::KillTimer(hwnd, kTimerCaret);
                ::KillTimer(hwnd, kTimerRecovery);
                ::PostQuitMessage(0);
                return 0;
            default:
                break;
            }
        }
        return ::DefWindowProcW(hwnd, msg, wp, lp);
    }

    static LRESULT CALLBACK toolbar_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        MainWindow* self = nullptr;
        if (msg == WM_NCCREATE) {
            const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lp);
            self = static_cast<MainWindow*>(cs->lpCreateParams);
            ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        } else {
            self = reinterpret_cast<MainWindow*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }

        if (self != nullptr) {
            switch (msg) {
            case WM_ERASEBKGND:
                return 1;
            case WM_PAINT: {
                PAINTSTRUCT ps{};
                HDC hdc = ::BeginPaint(hwnd, &ps);
                RECT rc{};
                ::GetClientRect(hwnd, &rc);
                self->paint_toolbar(hdc, rc);
                ::EndPaint(hwnd, &ps);
                return 0;
            }
            case WM_MOUSEMOVE: {
                if (!self->toolbar_tracking_mouse_) {
                    TRACKMOUSEEVENT tme{};
                    tme.cbSize = sizeof(tme);
                    tme.dwFlags = TME_LEAVE;
                    tme.hwndTrack = hwnd;
                    if (::TrackMouseEvent(&tme) != FALSE) {
                        self->toolbar_tracking_mouse_ = true;
                    }
                }
                const int x = static_cast<int>(static_cast<short>(LOWORD(lp)));
                const int y = static_cast<int>(static_cast<short>(HIWORD(lp)));
                const int hit = self->hit_test_toolbar_button(x, y);
                if (hit != self->toolbar_hover_idx_) {
                    self->toolbar_hover_idx_ = hit;
                    ::InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }
            case WM_MOUSELEAVE:
                self->toolbar_tracking_mouse_ = false;
                if (self->toolbar_hover_idx_ != -1) {
                    self->toolbar_hover_idx_ = -1;
                    ::InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            case WM_LBUTTONDOWN: {
                const int x = static_cast<int>(static_cast<short>(LOWORD(lp)));
                const int y = static_cast<int>(static_cast<short>(HIWORD(lp)));
                const int hit = self->hit_test_toolbar_button(x, y);
                if (hit >= 0) {
                    self->toolbar_press_idx_ = hit;
                    self->toolbar_hover_idx_ = hit;
                    ::SetCapture(hwnd);
                    ::InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }
            case WM_LBUTTONUP: {
                if (self->toolbar_press_idx_ >= 0) {
                    const int pressed = self->toolbar_press_idx_;
                    self->toolbar_press_idx_ = -1;
                    if (::GetCapture() == hwnd) {
                        ::ReleaseCapture();
                    }
                    const int x = static_cast<int>(static_cast<short>(LOWORD(lp)));
                    const int y = static_cast<int>(static_cast<short>(HIWORD(lp)));
                    const int hit = self->hit_test_toolbar_button(x, y);
                    self->toolbar_hover_idx_ = hit;
                    ::InvalidateRect(hwnd, nullptr, FALSE);
                    if (hit == pressed && pressed < static_cast<int>(std::size(kToolbarItems)) &&
                        !kToolbarItems[pressed].is_separator) {
                        UINT cmd = kToolbarItems[pressed].cmd;
                        if (cmd == kCmdXfJsonPretty && !self->tabs_.empty() &&
                            self->active_tab().language == "xml") {
                            cmd = kCmdXfXmlPretty;
                        }
                        self->handle_command(cmd);
                    }
                }
                return 0;
            }
            case WM_CAPTURECHANGED:
                if (self->toolbar_press_idx_ != -1) {
                    self->toolbar_press_idx_ = -1;
                    ::InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            default:
                break;
            }
        }
        return ::DefWindowProcW(hwnd, msg, wp, lp);
    }

    static LRESULT CALLBACK canvas_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        MainWindow* self = nullptr;
        if (msg == WM_NCCREATE) {
            const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lp);
            self = static_cast<MainWindow*>(cs->lpCreateParams);
            ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        } else {
            self = reinterpret_cast<MainWindow*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }

        if (self != nullptr) {
            const int pane = (hwnd == self->canvas_right_) ? 1 : 0;
            switch (msg) {
            case WM_PAINT: {
                PAINTSTRUCT ps{};
                HDC hdc = ::BeginPaint(hwnd, &ps);
                RECT rc{};
                ::GetClientRect(hwnd, &rc);
                self->paint_canvas(hwnd, hdc, rc);
                ::EndPaint(hwnd, &ps);
                return 0;
            }
            case WM_ERASEBKGND:
                return 1;
            case WM_CHAR:
                self->active_pane_ = pane;
                self->handle_char(static_cast<wchar_t>(wp));
                return 0;
            case WM_KEYDOWN:
                self->active_pane_ = pane;
                self->handle_keydown(wp);
                return 0;
            case WM_LBUTTONDOWN: {
                self->active_pane_ = pane;
                ::SetFocus(hwnd);
                auto& tab = self->active_tab();
                const int x = static_cast<int>(static_cast<short>(LOWORD(lp)));
                const int y = static_cast<int>(static_cast<short>(HIWORD(lp)));
                if (tab.hex_mode && tab.hex_buf.has_value()) {
                    const int top_pad = self->dpi_scale(4);
                    const std::uint64_t row =
                        tab.top_line +
                        static_cast<std::size_t>(std::max(0, y - top_pad) / self->line_h_);
                    const int col_chars = std::max(0, (x - self->dpi_scale(12)) / self->char_w_);
                    std::uint64_t col_byte = 0;
                    if (col_chars >= 61) {
                        tab.hex_ascii_pane = true;
                        col_byte = static_cast<std::uint64_t>(std::clamp(col_chars - 61, 0, 15));
                    } else {
                        tab.hex_ascii_pane = false;
                        int adj = std::max(0, col_chars - 10);
                        if (adj >= 25) {
                            --adj;
                        }
                        col_byte = static_cast<std::uint64_t>(std::clamp(adj / 3, 0, 15));
                    }
                    const std::uint64_t pos = row * kHexRowWidth + col_byte;
                    if (pos < tab.hex_buf->size()) {
                        tab.hex_pos = pos;
                        tab.hex_low_nibble = false;
                    }
                    self->update_status_bar();
                    self->invalidate_canvases();
                    return 0;
                }

                const int gutter_w = self->compute_gutter_width(tab);
                if (gutter_w > 0 && x < gutter_w) {
                    const int top_pad = self->dpi_scale(4);
                    const std::size_t line =
                        std::min(tab.buffer.line_count() - 1,
                                 tab.top_line + static_cast<std::size_t>(std::max(0, y - top_pad) /
                                                                         self->line_h_));
                    if (!tab.bookmarks.erase(line)) {
                        tab.bookmarks.insert(line);
                    }
                    self->invalidate_canvases();
                    return 0;
                }

                const std::size_t pos = self->hit_test_char_pos(hwnd, tab, x, y);
                const bool ctrl = (wp & MK_CONTROL) != 0;
                const bool shift = (wp & MK_SHIFT) != 0;
                if (ctrl) {
                    auto sels = tab.buffer.selections();
                    sels.push_back(Sel::caret(pos));
                    tab.buffer.set_selections(std::move(sels), sels.size() - 1);
                } else if (shift) {
                    const Sel cur = tab.buffer.selections()[tab.buffer.primary_selection()];
                    tab.buffer.set_selections({Sel::range(cur.anchor, pos)});
                } else {
                    tab.buffer.set_selections({Sel::caret(pos)});
                    self->dragging_ = true;
                    self->drag_anchor_ = pos;
                    ::SetCapture(hwnd);
                }
                self->caret_visible_ = true;
                self->sync_tabs_ui();
                return 0;
            }
            case WM_MOUSEMOVE: {
                if (self->dragging_ && !self->active_tab().hex_mode) {
                    const int x = static_cast<int>(static_cast<short>(LOWORD(lp)));
                    const int y = static_cast<int>(static_cast<short>(HIWORD(lp)));
                    auto& tab = self->active_tab();
                    const std::size_t pos = self->hit_test_char_pos(hwnd, tab, x, y);
                    tab.buffer.set_selections({Sel::range(self->drag_anchor_, pos)});
                    self->update_status_bar();
                    self->invalidate_canvases();
                }
                return 0;
            }
            case WM_LBUTTONUP: {
                if (self->dragging_) {
                    self->dragging_ = false;
                    ::ReleaseCapture();
                }
                return 0;
            }
            case WM_LBUTTONDBLCLK: {
                self->active_pane_ = pane;
                auto& tab = self->active_tab();
                if (!tab.hex_mode) {
                    const int x = static_cast<int>(static_cast<short>(LOWORD(lp)));
                    const int y = static_cast<int>(static_cast<short>(HIWORD(lp)));
                    const std::size_t pos = self->hit_test_char_pos(hwnd, tab, x, y);
                    const auto cps = utf8::decode(tab.buffer.text());
                    if (pos < cps.size()) {
                        std::size_t a = pos;
                        std::size_t b = pos;
                        const bool is_word = is_word_codepoint(cps[pos]);
                        while (a > 0 && is_word_codepoint(cps[a - 1]) == is_word) {
                            --a;
                        }
                        while (b < cps.size() && is_word_codepoint(cps[b]) == is_word) {
                            ++b;
                        }
                        tab.buffer.set_selections({Sel::range(a, b)});
                        self->update_status_bar();
                        self->invalidate_canvases();
                    }
                }
                return 0;
            }
            case WM_MOUSEWHEEL: {
                const int delta = GET_WHEEL_DELTA_WPARAM(wp);
                auto& tab = self->tabs_[self->tab_index_for_pane(pane)];
                const int step = (delta > 0) ? -3 : 3;
                const std::ptrdiff_t next = static_cast<std::ptrdiff_t>(tab.top_line) + step;
                tab.top_line = static_cast<std::size_t>(std::max<std::ptrdiff_t>(0, next));
                self->update_scrollbars_for(hwnd, tab);
                ::InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            case WM_VSCROLL: {
                auto& tab = self->tabs_[self->tab_index_for_pane(pane)];
                SCROLLINFO si{};
                si.cbSize = sizeof(si);
                si.fMask = SIF_ALL;
                ::GetScrollInfo(hwnd, SB_VERT, &si);
                int pos = si.nPos;
                switch (LOWORD(wp)) {
                case SB_LINEUP:
                    --pos;
                    break;
                case SB_LINEDOWN:
                    ++pos;
                    break;
                case SB_PAGEUP:
                    pos -= static_cast<int>(si.nPage);
                    break;
                case SB_PAGEDOWN:
                    pos += static_cast<int>(si.nPage);
                    break;
                case SB_THUMBTRACK:
                case SB_THUMBPOSITION:
                    pos = si.nTrackPos;
                    break;
                default:
                    break;
                }
                tab.top_line = static_cast<std::size_t>(std::max(0, pos));
                self->update_scrollbars_for(hwnd, tab);
                ::InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            case WM_HSCROLL: {
                auto& tab = self->tabs_[self->tab_index_for_pane(pane)];
                SCROLLINFO si{};
                si.cbSize = sizeof(si);
                si.fMask = SIF_ALL;
                ::GetScrollInfo(hwnd, SB_HORZ, &si);
                int pos = si.nPos;
                switch (LOWORD(wp)) {
                case SB_LINELEFT:
                    pos -= 4;
                    break;
                case SB_LINERIGHT:
                    pos += 4;
                    break;
                case SB_PAGELEFT:
                    pos -= static_cast<int>(si.nPage);
                    break;
                case SB_PAGERIGHT:
                    pos += static_cast<int>(si.nPage);
                    break;
                case SB_THUMBTRACK:
                case SB_THUMBPOSITION:
                    pos = si.nTrackPos;
                    break;
                default:
                    break;
                }
                tab.left_col = static_cast<std::size_t>(std::max(0, pos));
                self->update_scrollbars_for(hwnd, tab);
                ::InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            default:
                break;
            }
        }
        return ::DefWindowProcW(hwnd, msg, wp, lp);
    }

    struct FifAsyncResult {
        bool is_replace{false};
        std::vector<search::FileHit> hits{};
        search::ReplaceInFilesReport report{};
        std::string error{};
    };

    HINSTANCE hinst_{nullptr};
    HWND hwnd_{nullptr};
    HMENU menu_bar_{nullptr};
    SvgIconRegistry icon_registry_{};
    HWND toolbar_hwnd_{nullptr};
    HWND tooltip_hwnd_{nullptr};
    int toolbar_hover_idx_{-1};
    int toolbar_press_idx_{-1};
    bool toolbar_tracking_mouse_{false};
    HWND tab_hwnd_{nullptr};
    HWND status_hwnd_{nullptr};
    HWND side_hwnd_{nullptr};
    HWND bottom_hwnd_{nullptr};
    HWND canvas_left_{nullptr};
    HWND canvas_right_{nullptr};

    HFONT editor_font_{nullptr};
    HFONT editor_font_bold_{nullptr};
    HFONT cjk_font_{nullptr};
    HFONT ui_font_{nullptr};
    TEXTMETRICW tm_latin_{};
    TEXTMETRICW tm_cjk_{};
    int dpi_{96};
    int char_w_{9};
    int line_h_{24};
    bool caret_visible_{true};
    bool overwrite_mode_{false};
    bool use_regex_search_{false};
    bool dragging_{false};
    std::size_t drag_anchor_{0};

    Settings settings_{};
    std::vector<DocumentTab> tabs_{};
    std::size_t active_idx_{0};
    std::size_t right_tab_idx_{0};
    bool split_view_{false};
    int active_pane_{0};

    SideMode side_mode_{SideMode::None};
    std::filesystem::path workspace_root_{};
    std::set<std::filesystem::path> workspace_expanded_{};
    std::vector<workspace::TreeRow> side_tree_rows_{};
    std::vector<workspace::Symbol> side_symbols_{};

    bool show_bottom_panel_{false};
    std::vector<search::FileHit> fif_hits_{};
    std::vector<std::pair<std::filesystem::path, std::filesystem::path>> last_rif_backups_{};
    HANDLE fif_thread_{nullptr};
    SRWLOCK fif_lock_ = SRWLOCK_INIT;
    FifAsyncResult fif_pending_{};

    bool diff_mode_{false};
    std::map<std::size_t, workspace::DiffTag> diff_left_tags_{};
    std::map<std::size_t, workspace::DiffTag> diff_right_tags_{};
    std::vector<std::pair<std::size_t, std::size_t>> diff_hunks_{};
    std::size_t diff_hunk_cursor_{0};
    std::size_t diff_added_{0};
    std::size_t diff_deleted_{0};
    std::size_t diff_changed_{0};

    UINT find_msg_id_{0};
    HWND find_dlg_{nullptr};
    FINDREPLACEW find_fr_{};
    wchar_t find_buf_[256]{};
    wchar_t replace_buf_[256]{};

    bool spell_check_enabled_{false};
    spell::SpellChecker spell_{};
    std::string spell_ctx_word_{};
    std::size_t spell_ctx_start_{0};
    std::size_t spell_ctx_end_{0};
    std::vector<std::string> spell_ctx_suggestions_{};
};

} // namespace

int run_gui(const std::vector<std::filesystem::path>& initial_files) {
    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_TAB_CLASSES | ICC_BAR_CLASSES;
    ::InitCommonControlsEx(&icc);

    MainWindow win(::GetModuleHandleW(nullptr));
    if (!win.create(initial_files)) {
        return 1;
    }
    return win.message_loop();
}

} // namespace notedit::win32

#endif
