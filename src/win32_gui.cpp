#ifdef _WIN32

#include "notedit/win32_gui.hpp"

#include "notedit/win32_editor_view.hpp"

#include "notedit/bookmarks.hpp"
#include "notedit/buffer.hpp"
#include "notedit/file_io.hpp"
#include "notedit/fmt.hpp"
#include "notedit/hash.hpp"
#include "notedit/hex.hpp"
#include "notedit/lineops.hpp"
#include "notedit/win32_dialogs.hpp"


#include "notedit/autocomplete.hpp"
#include "notedit/version.hpp"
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
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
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
constexpr int kIdFuncFilter = 1008;
constexpr UINT_PTR kTimerCaret = 2001;
constexpr UINT_PTR kTimerRecovery = 2002;
constexpr UINT kMsgFifDone = WM_APP + 101;
constexpr UINT kMsgCheckDisk = WM_APP + 102;

enum class SideMode {
    None,
    Workspace,
    Functions,
    DocList,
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

    // ---- Notepad++-aligned frame commands (pass 1) ----
    kCmdFileReload = 5001,
    kCmdFileSaveAll,
    kCmdFileRename,
    kCmdFileCloseAll,
    kCmdFileCloseLeft,
    kCmdFileCloseRight,
    kCmdFileCloseUnchanged,
    kCmdFileRecycle,
    kCmdFilePrint,
    kCmdFileOpenCmd,
    kCmdFileRestoreClosed,
    kCmdFileOpenAllRecent,
    kCmdFileClearRecent,
    kCmdFileCopyDir,

    kCmdEditInsertDateShort = 5101,
    kCmdEditInsertDateLong,
    kCmdEditToggleReadOnly,
    kCmdEditClearReadOnlyAttr,
    kCmdEditJoinLines,
    kCmdEditBeginEndSelect,
    kCmdEditStyle1,
    kCmdEditStyle2,
    kCmdEditStyle3,
    kCmdEditStyle4,
    kCmdEditStyle5,
    kCmdEditClearStyles,
    kCmdEditOpenFileAtCaret,
    kCmdEditSearchWeb,
    kCmdEditTrimBoth,
    kCmdEditUpper,
    kCmdEditLower,
    kCmdEditProperCase,
    kCmdEditSentenceCase,
    kCmdEditInvertCase,
    kCmdEditRandomCase,
    kCmdEditBlockComment,
    kCmdEditBlockUncomment,
    kCmdEditAutoComplete,
    kCmdEditColumnEditor,
    kCmdEditColumnModeHelp,
    kCmdEditMoveLineUp,
    kCmdEditMoveLineDown,
    kCmdEditSplitLines,
    kCmdEditBlankAbove,
    kCmdEditBlankBelow,
    kCmdEditIndent,
    kCmdEditOutdent,
    kCmdEditHideLines,
    kCmdEditSortCiAsc,
    kCmdEditSortLenAsc,

    kCmdSearchFindPrev = 5201,
    kCmdSearchSelFindNext,
    kCmdSearchSelFindPrev,
    kCmdSearchIncremental,
    kCmdSearchResults,
    kCmdSearchSelectBrackets,
    kCmdSearchMark,
    kCmdSearchMarkAll,
    kCmdSearchCount,
    kCmdBookmarkPrev,
    kCmdBookmarkClear,
    kCmdBookmarkCut,
    kCmdBookmarkPasteReplace,
    kCmdBookmarkDelUnmarked,
    kCmdIncNext,
    kCmdIncPrev,
    kCmdIncCase,
    kCmdIncClose,

    kCmdViewAlwaysOnTop = 5301,
    kCmdViewFullScreen,
    kCmdViewPostIt,
    kCmdViewDocList,
    kCmdViewMoveOther,
    kCmdViewCloneOther,
    kCmdViewSyncV,
    kCmdViewSyncH,
    kCmdViewSummary,
    kCmdViewShowWs,
    kCmdViewShowEol,
    kCmdViewShowAll,
    kCmdViewShowIndent,
    kCmdViewShowWrapSym,
    kCmdViewFoldAll,
    kCmdViewUnfoldAll,
    kCmdViewFoldCurrent,
    kCmdViewUnfoldCurrent,
    kCmdViewDocMap,
    kCmdViewToolbar,
    kCmdViewToolbarLarge,

    kCmdEncAsUtf8 = 5401,
    kCmdEncAsUtf8Bom,
    kCmdEncAsUtf16Be,
    kCmdEncAsUtf16Le,
    kCmdEncAsBig5,
    kCmdEncAsGbk,
    kCmdEncAsShiftJis,
    kCmdEncAsWin1252,
    kCmdEncAnsi,

    kCmdHashMd5Gen = 5501,
    kCmdHashMd5File,
    kCmdHashMd5Copy,
    kCmdHashSha1Gen,
    kCmdHashSha1File,
    kCmdHashSha1Copy,
    kCmdHashSha256Gen,
    kCmdHashSha256File,
    kCmdHashSha256Copy,
    kCmdHashSha512Gen,
    kCmdHashSha512File,
    kCmdHashSha512Copy,

    kCmdMacroRecord = 5601,
    kCmdMacroStop,
    kCmdMacroPlay,
    kCmdMacroSave,
    kCmdMacroRunMulti,
    kCmdRunRun,
    kCmdRunBrowser,
    kCmdRunExplorer,
    kCmdWinSortName,
    kCmdWinSortPath,
    kCmdWinSortType,
    kCmdWinWindows,
    kCmdSetPrefs,
    kCmdSetShortcuts,
    kCmdThemeNppDefault,
    kCmdThemeNppDark,
    kCmdThemeGithubLight,
    kCmdThemeOneDark,
    kCmdHelpCmdLine,
    kCmdNextDoc,
    kCmdPrevDoc,
    kCmdSideOpen,
    kCmdSideReveal,
    kCmdSideCopyPath,
    kCmdSideRefresh,
    kCmdResCopy,
    kCmdResCopyAll,
    kCmdResClear,
    kCmdResOpen,

    kCmdLangBase = 6000,      // + index into highlight::languages()
    kCmdRecentBase = 6100,    // + index into settings_.recent_files
    kCmdWinDocBase = 6200,    // + tab index (window menu document list)
    kCmdMacroBase = 6500,     // + index into settings_.macros
    kCmdDynamicEnd = 6600,
    kCmdFoldLevelBase = 6600,    // + level 1..8 (摺疊層級)
    kCmdUnfoldLevelBase = 6610,  // + level 1..8 (展開層級)
    kCmdMarkClearBase = 6620,    // + style 1..5 (清除第 N 種樣式)
    kCmdMarkNextBase = 6630,     // + style 0..5 (0 = any)
    kCmdMarkPrevBase = 6640,     // + style 0..5
    kCmdThemeBase = 6650,        // + editor theme index
    kCmdEditShowHiddenLines = 6700,
    kCmdViewToggleFold,
    kCmdChevron,
    kCmdMacroToggle,  // Ctrl+Shift+R: start or stop recording (not in a menu, never greyed)
    // pass 2b-1: core text APIs
    kCmdCaseProperBlend = 6800,
    kCmdCaseSentenceBlend,
    kCmdLineSortCiDesc,
    kCmdLineSortLenDesc,
    kCmdLineSortIntAsc,
    kCmdLineSortIntDesc,
    kCmdLineSortDotAsc,
    kCmdLineSortDotDesc,
    kCmdLineSortCommaAsc,
    kCmdLineSortCommaDesc,
    kCmdLineSortRandom,
    kCmdLineRemoveConsecDup,
    kCmdCommentSet,
    kCmdCommentRemove,
    kCmdWsEolToSpace,
    kCmdWsTrimEolToSpace,
    kCmdWsLeadingSpaceToTab,
    kCmdSearchFindAllCurrent,
    kCmdSearchFindAllOpen,
    kCmdSearchReplaceInSel,
    kCmdSearchToggleExtended,
    kCmdSearchToggleDotNl,
    kCmdSearchMarkLinesOpt,
    kCmd2b1End,
    kCmdFuncSort,  // function list: 排序 toggle
};

constexpr std::size_t kMaxRecentFiles = 30;  // menu id range; the user limit is Settings::recent_files_max
constexpr std::size_t kMaxWindowMenuDocs = 300;
constexpr std::size_t kMaxMacros = 50;

/// Language-menu commands map to `highlight::languages()` indices (kCmdLangBase + i).
std::string detect_language_for(const std::filesystem::path& p, std::string_view text) {
    std::string id = highlight::detect_language(p.filename().string());
    if (id == "plain") {
        id = highlight::detect_language_from_content(text.substr(0, std::min<std::size_t>(text.size(), 512)));
    }
    return id;
}

/// "ANSI" = the system code page. It maps onto file_io's code-page codecs, so it
/// behaves (and round-trips) exactly like the matching Big5/GBK/Shift-JIS/1252 item;
/// other system code pages leave the item greyed.
std::optional<notedit::file_io::Encoding> ansi_encoding() {
    switch (::GetACP()) {
    case 950: return notedit::file_io::Encoding::Big5;
    case 936: return notedit::file_io::Encoding::Gbk;
    case 932: return notedit::file_io::Encoding::ShiftJis;
    case 1252: return notedit::file_io::Encoding::Windows1252;
    default: return std::nullopt;
    }
}

std::size_t language_command_count() {
    return std::min<std::size_t>(highlight::languages().size(), 100);
}

struct ToolbarItem {
    bool is_separator{false};
    icons::IconId icon{icons::IconId::App};
    UINT cmd{0};
    const wchar_t* tooltip{L""};
};

// Notepad++ toolbar order, then NotEdit extras.
constexpr ToolbarItem kToolbarItems[] = {
    {false, icons::IconId::FileNew, kCmdFileNew, L"新增 (Ctrl+N)"},
    {false, icons::IconId::FileOpen, kCmdFileOpen, L"開啟 (Ctrl+O)"},
    {false, icons::IconId::FileSave, kCmdFileSave, L"儲存 (Ctrl+S)"},
    {false, icons::IconId::SaveAll, kCmdFileSaveAll, L"全部儲存 (Ctrl+Shift+S)"},
    {false, icons::IconId::FileClose, kCmdFileCloseTab, L"關閉 (Ctrl+W)"},
    {false, icons::IconId::CloseAll, kCmdFileCloseAll, L"全部關閉 (Ctrl+Shift+W)"},
    {false, icons::IconId::Print, kCmdFilePrint, L"列印 (Ctrl+P)"},
    {true, icons::IconId::App, 0, L""},
    {false, icons::IconId::Cut, kCmdEditCut, L"剪下 (Ctrl+X)"},
    {false, icons::IconId::Copy, kCmdEditCopy, L"複製 (Ctrl+C)"},
    {false, icons::IconId::Paste, kCmdEditPaste, L"貼上 (Ctrl+V)"},
    {true, icons::IconId::App, 0, L""},
    {false, icons::IconId::Undo, kCmdEditUndo, L"復原 (Ctrl+Z)"},
    {false, icons::IconId::Redo, kCmdEditRedo, L"重做 (Ctrl+Y)"},
    {true, icons::IconId::App, 0, L""},
    {false, icons::IconId::Search, kCmdSearchFind, L"尋找 (Ctrl+F)"},
    {false, icons::IconId::Replace, kCmdSearchReplace, L"取代 (Ctrl+H)"},
    {true, icons::IconId::App, 0, L""},
    {false, icons::IconId::ZoomIn, kCmdViewZoomIn, L"放大 (Ctrl+滑鼠滾輪向上)"},
    {false, icons::IconId::ZoomOut, kCmdViewZoomOut, L"縮小 (Ctrl+滑鼠滾輪向下)"},
    {true, icons::IconId::App, 0, L""},
    {false, icons::IconId::SyncVertical, kCmdViewSyncV, L"同步垂直捲動"},
    {false, icons::IconId::SyncHorizontal, kCmdViewSyncH, L"同步水平捲動"},
    {true, icons::IconId::App, 0, L""},
    {false, icons::IconId::WordWrap, kCmdViewWordWrap, L"自動換行"},
    {false, icons::IconId::ShowAllChars, kCmdViewShowAll, L"顯示所有字元"},
    {false, icons::IconId::IndentGuide, kCmdViewShowIndent, L"顯示縮排參考線"},
    {true, icons::IconId::App, 0, L""},
    {false, icons::IconId::DocMap, kCmdViewDocMap, L"文件地圖"},
    {false, icons::IconId::SidebarFunctions, kCmdViewSideFunctions, L"函式清單"},
    {false, icons::IconId::SidebarWorkspace, kCmdViewSideWorkspace, L"資料夾工作區"},
    {true, icons::IconId::App, 0, L""},
    {false, icons::IconId::MacroRecord, kCmdMacroRecord, L"開始錄製 (Ctrl+Shift+R)"},
    {false, icons::IconId::MacroStop, kCmdMacroStop, L"停止錄製 (Ctrl+Shift+R)"},
    {false, icons::IconId::MacroPlay, kCmdMacroPlay, L"播放 (Ctrl+Shift+P)"},
    {false, icons::IconId::MacroRunMulti, kCmdMacroRunMulti, L"多次執行巨集..."},
    {false, icons::IconId::MacroSave, kCmdMacroSave, L"儲存目前錄製的巨集..."},
    {true, icons::IconId::App, 0, L""},
    {false, icons::IconId::FindInFiles, kCmdSearchFindInFiles, L"在檔案中尋找 (Ctrl+Shift+F)"},
    {false, icons::IconId::Bookmark, kCmdBookmarkToggle, L"切換書籤 (Ctrl+F2)"},
    {false, icons::IconId::HexMode, kCmdViewHex, L"十六進位模式 (Ctrl+Alt+H)"},
    {false, icons::IconId::SplitView, kCmdViewSplit, L"分割檢視"},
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

inline std::uintptr_t next_document_uid() noexcept {
    static std::uintptr_t counter = 0;
    return ++counter;
}

/// Char offset of every line start, cached per text version (TextBuffer's own lookups
/// rescan the UTF-8 text from the start on every call).
struct LineCharIndex {
    std::uint64_t version{~std::uint64_t{0}};
    const char* data{nullptr};
    std::size_t bytes{0};
    std::vector<std::size_t> starts{};
    std::size_t total{0};
};

struct DocumentTab {
    /// Stable identity across tab moves/sorts (the Windows dialog's row cookie).
    std::uintptr_t uid{next_document_uid()};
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
    // frame: 設為唯讀 flag and last-seen on-disk timestamp for change detection
    bool read_only{false};
    std::optional<std::filesystem::file_time_type> disk_time{};
    int untitled_no{0};
    std::shared_ptr<editor::EditorDocState> ed{std::make_shared<editor::EditorDocState>()};
    mutable LineCharIndex lci{};
    // widest line in cells (horizontal scroll range), per text version
    mutable std::size_t hmax{0};
    mutable std::uint64_t hmax_version{~std::uint64_t{0}};

    bool is_pristine_untitled() const noexcept {
        return path.empty() && !hex_mode && !buffer.is_modified() && buffer.byte_length() == 0;
    }

    bool is_dirty() const noexcept { return hex_mode ? hex_modified : buffer.is_modified(); }

    std::wstring tab_title() const {
        if (!path.empty()) {
            return path.filename().wstring();
        }
        return L"new " + std::to_wstring(std::max(1, untitled_no));  // Notepad++ naming
    }
};

bool copy_wide_to_clipboard(HWND owner, const std::wstring& text) {
    if (::OpenClipboard(owner) == FALSE) {
        return false;
    }
    ::EmptyClipboard();
    const std::size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = ::GlobalAlloc(GMEM_MOVEABLE, bytes);
    bool ok = false;
    if (mem != nullptr) {
        if (void* p = ::GlobalLock(mem); p != nullptr) {
            std::memcpy(p, text.c_str(), bytes);
            ::GlobalUnlock(mem);
            ok = ::SetClipboardData(CF_UNICODETEXT, mem) != nullptr;
        }
        if (!ok) {
            ::GlobalFree(mem);
        }
    }
    ::CloseClipboard();
    return ok;
}

/// 工具 → MD5/SHA-1/SHA-256/SHA-512 → 產生… / 從檔案產生…
/// Text mode: input box (pre-filled with the selection) -> digest, optional 逐行處理.
/// File mode: 選擇檔案… picks files and lists "digest  path" lines.
void show_hash_dialog(HWND parent, hash::Algorithm algo, const std::wstring& initial,
                      bool file_mode) {
    struct HashDlg {
        hash::Algorithm algo{};
        bool file_mode{false};
        HWND input{nullptr};
        HWND per_line{nullptr};
        HWND output{nullptr};
        bool done{false};
    };
    constexpr WORD kIdInput = 101;
    constexpr WORD kIdPerLine = 102;
    constexpr WORD kIdCopy = 103;
    constexpr WORD kIdPick = 104;
    HashDlg st;
    st.algo = algo;
    st.file_mode = file_mode;

    static const auto recompute = [](HashDlg& d) {
        const int len = ::GetWindowTextLengthW(d.input);
        std::wstring in(static_cast<std::size_t>(len) + 1, L'\0');
        ::GetWindowTextW(d.input, in.data(), len + 1);
        in.resize(static_cast<std::size_t>(len));
        std::wstring out;
        if (::SendMessageW(d.per_line, BM_GETCHECK, 0, 0) == BST_CHECKED) {
            std::size_t p = 0;
            while (p <= in.size()) {
                std::size_t nl = in.find(L"\r\n", p);
                const std::wstring line = in.substr(p, nl == std::wstring::npos ? nl : nl - p);
                if (!line.empty()) {
                    out += to_wide(hash::hex_digest(d.algo, std::string_view(to_utf8(line))));
                }
                out += L"\r\n";
                if (nl == std::wstring::npos) {
                    break;
                }
                p = nl + 2;
            }
        } else {
            out = to_wide(hash::hex_digest(d.algo, std::string_view(to_utf8(in))));
        }
        ::SetWindowTextW(d.output, out.c_str());
    };
    static const auto pick_files = [](HWND owner, HashDlg& d) {
        std::wstring buf(32768, L'\0');
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = owner;
        ofn.lpstrFilter = L"所有檔案 (*.*)\0*.*\0";
        ofn.lpstrFile = buf.data();
        ofn.nMaxFile = static_cast<DWORD>(buf.size());
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_ALLOWMULTISELECT | OFN_EXPLORER;
        if (::GetOpenFileNameW(&ofn) == FALSE) {
            return;
        }
        std::vector<std::filesystem::path> files;
        const std::wstring first(buf.c_str());
        const wchar_t* p = buf.c_str() + first.size() + 1;
        if (*p == L'\0') {
            files.emplace_back(first);
        } else {
            while (*p != L'\0') {
                const std::wstring name(p);
                files.push_back(std::filesystem::path(first) / name);
                p += name.size() + 1;
            }
        }
        std::wstring list;
        std::wstring out;
        ::SetCursor(::LoadCursorW(nullptr, IDC_WAIT));
        for (const auto& f : files) {
            list += f.wstring() + L"\r\n";
            try {
                out += to_wide(hash::hex_digest_file(d.algo, f)) + L"  " + f.filename().wstring();
            } catch (const std::exception& e) {
                out += L"(無法讀取: " + to_wide(e.what()) + L")  " + f.filename().wstring();
            }
            out += L"\r\n";
        }
        ::SetWindowTextW(d.input, list.c_str());
        ::SetWindowTextW(d.output, out.c_str());
    };

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = [](HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) -> LRESULT {
        auto* d = reinterpret_cast<HashDlg*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            d = static_cast<HashDlg*>(reinterpret_cast<const CREATESTRUCTW*>(lp)->lpCreateParams);
            ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(d));
        }
        if (d != nullptr && msg == WM_COMMAND) {
            const WORD id = LOWORD(wp);
            if (id == kIdInput && HIWORD(wp) == EN_CHANGE && !d->file_mode) {
                recompute(*d);
            } else if (id == kIdPerLine) {
                recompute(*d);
            } else if (id == kIdPick) {
                pick_files(hwnd, *d);
            } else if (id == kIdCopy) {
                const int len = ::GetWindowTextLengthW(d->output);
                std::wstring s(static_cast<std::size_t>(len) + 1, L'\0');
                ::GetWindowTextW(d->output, s.data(), len + 1);
                s.resize(static_cast<std::size_t>(len));
                while (!s.empty() && (s.back() == L'\n' || s.back() == L'\r')) {
                    s.pop_back();
                }
                copy_wide_to_clipboard(hwnd, s);
            } else if (id == IDCANCEL) {
                ::DestroyWindow(hwnd);
            }
            return 0;
        }
        if (msg == WM_CLOSE) {
            ::DestroyWindow(hwnd);
            return 0;
        }
        if (msg == WM_DESTROY && d != nullptr) {
            d->done = true;
        }
        return ::DefWindowProcW(hwnd, msg, wp, lp);
    };
    wc.hInstance = ::GetModuleHandleW(nullptr);
    wc.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"NotEditHashDlg";
    ::RegisterClassExW(&wc);

    const UINT dpi = ::GetDpiForWindow(parent);
    const auto S = [dpi](int v) { return ::MulDiv(v, static_cast<int>(dpi == 0 ? 96 : dpi), 96); };
    RECT prc{};
    ::GetWindowRect(parent, &prc);
    const int w = S(620);
    const int h = S(440);
    const int x = prc.left + (prc.right - prc.left - w) / 2;
    const int y = prc.top + (prc.bottom - prc.top - h) / 2;
    const std::wstring name = to_wide(hash::algorithm_name(algo));
    const std::wstring title = name + (file_mode ? L" - 從檔案產生" : L" - 產生");
    HWND dlg = ::CreateWindowExW(WS_EX_DLGMODALFRAME, L"NotEditHashDlg", title.c_str(),
                                 WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE, x, y, w, h,
                                 parent, nullptr, wc.hInstance, &st);
    if (dlg == nullptr) {
        return;
    }
    NONCLIENTMETRICSW ncm{};
    ncm.cbSize = sizeof(ncm);
    ::SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0, dpi);
    HFONT font = ::CreateFontIndirectW(&ncm.lfMessageFont);
    HFONT mono = ::CreateFontW(-S(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                               FIXED_PITCH | FF_MODERN, L"Consolas");
    RECT cr{};
    ::GetClientRect(dlg, &cr);
    const int m = S(12);
    const int cw = cr.right - 2 * m;
    std::vector<HWND> ctrls;
    const auto mk = [&](const wchar_t* cls, const wchar_t* text, DWORD style, DWORD ex, int cx,
                        int cy, int ww, int hh, WORD id) {
        HWND c = ::CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, cx, cy, ww, hh, dlg,
                                   reinterpret_cast<HMENU>(static_cast<UINT_PTR>(id)), wc.hInstance,
                                   nullptr);
        ::SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        ctrls.push_back(c);
        return c;
    };
    int cy = m;
    if (file_mode) {
        mk(L"BUTTON", L"選擇檔案(&F)...", WS_TABSTOP | BS_PUSHBUTTON, 0, m, cy, S(130), S(26), kIdPick);
        cy += S(34);
    }
    mk(L"STATIC", file_mode ? L"檔案：" : L"要計算的文字：", 0, 0, m, cy, cw, S(18), 0);
    cy += S(20);
    const int in_h = S(120);
    st.input = mk(L"EDIT", initial.c_str(),
                  WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN |
                      (file_mode ? ES_READONLY : 0U),
                  WS_EX_CLIENTEDGE, m, cy, cw, file_mode ? S(80) : in_h, kIdInput);
    cy += (file_mode ? S(80) : in_h) + S(6);
    st.per_line = mk(L"BUTTON", L"逐行處理(&L)", WS_TABSTOP | BS_AUTOCHECKBOX, 0, m, cy, S(200), S(22),
                     kIdPerLine);
    if (file_mode) {
        ::ShowWindow(st.per_line, SW_HIDE);
    }
    cy += S(28);
    mk(L"STATIC", L"雜湊值：", 0, 0, m, cy, cw, S(18), 0);
    cy += S(20);
    const int btn_h = S(28);
    const int out_h = cr.bottom - cy - btn_h - 2 * m;
    st.output = mk(L"EDIT", L"", WS_TABSTOP | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_READONLY,
                   WS_EX_CLIENTEDGE, m, cy, cw, out_h, 0);
    ::SendMessageW(st.output, WM_SETFONT, reinterpret_cast<WPARAM>(mono), TRUE);
    const int by = cr.bottom - m - btn_h;
    mk(L"BUTTON", L"複製(&C)", WS_TABSTOP | BS_PUSHBUTTON, 0, cr.right - m - S(190), by, S(90),
       btn_h, kIdCopy);
    mk(L"BUTTON", L"關閉", WS_TABSTOP | BS_DEFPUSHBUTTON, 0, cr.right - m - S(90), by, S(90), btn_h,
       IDCANCEL);
    if (!file_mode) {
        recompute(st);
    }
    ::EnableWindow(parent, FALSE);
    ::SetFocus(file_mode ? ctrls.front() : st.input);
    MSG msg{};
    while (!st.done && ::GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
            ::DestroyWindow(dlg);
            continue;
        }
        if (::IsDialogMessageW(dlg, &msg) == FALSE) {
            ::TranslateMessage(&msg);
            ::DispatchMessageW(&msg);
        }
    }
    ::EnableWindow(parent, TRUE);
    ::SetActiveWindow(parent);
    ::DeleteObject(font);
    ::DeleteObject(mono);
    if (msg.message == WM_QUIT) {
        ::PostQuitMessage(static_cast<int>(msg.wParam));
    }
}
/// Asks 儲存/不儲存/取消 like Notepad++. Returns IDYES, IDNO or IDCANCEL.
int ask_save_changes(HWND owner, const std::wstring& doc_name) {
    const std::wstring msg = L"儲存檔案 \"" + doc_name + L"\" ?";
    return ::MessageBoxW(owner, msg.c_str(), L"儲存", MB_YESNOCANCEL | MB_ICONQUESTION);
}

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

constexpr std::size_t kFifMaxFileBytes = 64ULL * 1024ULL * 1024ULL;

struct FifParams {
    std::string needle{};
    std::string replacement{};
    std::filesystem::path root{};
    std::string glob_filter{};
    bool use_regex{false};
    bool do_replace{false};
    bool recursive{true};
    bool include_hidden{false};
    search::SearchOptions options{};  // match case / whole word / mode from the Find dialog
};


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
        try {
            settings_ = Settings::load(settings_path());
        } catch (...) {
            settings_ = Settings{};
        }

        hwnd_ = ::CreateWindowExW(WS_EX_ACCEPTFILES, L"NotEditMainWindow", L"NotEdit C++20",
                                  WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT,
                                  CW_USEDEFAULT, 1280, 820, nullptr, build_menu(), hinst_, this);
        if (hwnd_ == nullptr) {
            return false;
        }

        dpi_ = query_window_dpi(hwnd_);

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

        tab_hwnd_ = ::CreateWindowExW(0, L"NotEditTabBar", L"",
                                      WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 0, 0, 0, hwnd_,
                                      reinterpret_cast<HMENU>(kIdTabCtrl), hinst_, this);
        init_tab_tooltip();
        status_hwnd_ = ::CreateWindowExW(0, STATUSCLASSNAMEW, L"",
                                         WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP, 0, 0, 0, 0, hwnd_,
                                         reinterpret_cast<HMENU>(kIdStatusBar), hinst_, nullptr);
        ::SetWindowLongPtrW(status_hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        status_old_proc_ = reinterpret_cast<WNDPROC>(::SetWindowLongPtrW(
            status_hwnd_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&status_subclass_proc)));
        side_hwnd_ =
            ::CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                              WS_CHILD | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 0, 0, 0, 0,
                              hwnd_, reinterpret_cast<HMENU>(kIdSidebar), hinst_, nullptr);
        func_filter_edit_ = ::CreateWindowExW(
            WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 0, 0, hwnd_,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdFuncFilter)), hinst_, nullptr);
        ::SendMessageW(func_filter_edit_, EM_SETCUEBANNER, TRUE,
                       reinterpret_cast<LPARAM>(L"搜尋函式"));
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

        create_doc_map();
        // Exact split-view scroll sync + document map viewport, driven by the editor.
        set_scroll_hook([this](HWND) {
            apply_scroll_sync();
            refresh_doc_map();
        });
        load_view_options_from_settings();
        if (settings_.find_options >= 0) {
            adopt_find_options(unpack_find_options(settings_.find_options));  // F3 before Ctrl+F
        }
        {
            // Old settings without editor_theme: derive the family from dark_mode.
            int theme = std::clamp(settings_.editor_theme, 0, editor_theme_count() - 1);
            if (editor::theme_at(theme).colors.is_dark != settings_.dark_mode) {
                theme = settings_.dark_mode ? editor::theme_at(theme).dark_variant : 0;
            }
            set_editor_theme(theme);
            settings_.editor_theme = theme;
            settings_.dark_mode = editor::theme_at(theme).colors.is_dark;
        }

        restore_session_and_recovery(initial_files);

        rebuild_fonts();
        apply_view_options();
        apply_frame_colors();

        if (tabs_.empty()) {
            add_new_tab();
        }
        if (side_mode_ != SideMode::None) {
            refresh_sidebar();
        }

        for (auto& t : tabs_) {
            if (t.path.empty() && t.untitled_no == 0) {
                t.untitled_no = ++untitled_counter_;
            }
        }
        if (settings_.always_on_top) {
            apply_always_on_top();
        }
        layout_children();
        ::ShowWindow(hwnd_, SW_SHOW);
        ::UpdateWindow(hwnd_);
        ::SetFocus(canvas_left_);
        apply_timers();
        return true;
    }

    int message_loop() {
        HACCEL accel = build_accelerators();
        MSG msg{};
        while (::GetMessageW(&msg, nullptr, 0, 0) > 0) {
            if (find_dialog_created_ && find_dialog_.pre_translate(&msg)) {
                continue;
            }
            if (ac_handle_key(msg)) {
                continue;
            }
            // Incremental search bar keys: Enter = next (Shift+Enter = previous), Esc closes.
            if (inc_edit_ != nullptr && msg.hwnd == inc_edit_ && msg.message == WM_KEYDOWN) {
                if (msg.wParam == VK_RETURN) {
                    incremental_search(::GetKeyState(VK_SHIFT) >= 0, false);
                    continue;
                }
                if (msg.wParam == VK_ESCAPE) {
                    show_incremental_bar(false);
                    continue;
                }
            }
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_F6 &&
                (::GetKeyState(VK_CONTROL) & 0x8000) == 0 && (::GetKeyState(VK_MENU) & 0x8000) == 0) {
                cycle_panel_focus((::GetKeyState(VK_SHIFT) & 0x8000) != 0);
                continue;
            }
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE &&
                (in_panel(side_hwnd_, msg.hwnd) || in_panel(bottom_hwnd_, msg.hwnd))) {
                ::SetFocus(active_canvas());  // Esc in a side or bottom panel: back to the editor
                continue;
            }
            if (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN) {
                // Accelerators honour the grey state of menu items, so refresh it first.
                refresh_menu_states(menu_bar_);
            }
            if (accel != nullptr && (inc_edit_ == nullptr || msg.hwnd != inc_edit_) &&
                ::TranslateAcceleratorW(hwnd_, accel, &msg) != 0) {
                continue;
            }
            macro_observe(msg);
            ::TranslateMessage(&msg);
            ::DispatchMessageW(&msg);
            ac_after_message(msg);
            if (msg.message == WM_KEYUP || msg.message == WM_LBUTTONUP ||
                msg.message == WM_MOUSEWHEEL) {
                refresh_frame_light();
            }
        }
        if (accel != nullptr) {
            ::DestroyAcceleratorTable(accel);
        }
        wait_fif_thread();
        return static_cast<int>(msg.wParam);
    }

    /// Cheap refresh after editor input: toolbar enable state, tab save-state marks, title.
    static bool in_panel(HWND panel, HWND h) noexcept {
        return panel != nullptr && h != nullptr && ::IsWindowVisible(panel) != FALSE &&
               (h == panel || ::IsChild(panel, h) != FALSE);
    }

    /// F6 / Shift+F6: editor -> side panel -> bottom panel (visible ones only).
    void cycle_panel_focus(bool backwards) {
        std::vector<HWND> stops{active_canvas()};
        for (HWND p : {side_hwnd_, bottom_hwnd_}) {
            if (p != nullptr && ::IsWindowVisible(p) != FALSE) {
                stops.push_back(p);
            }
        }
        const HWND focus = ::GetFocus();
        std::size_t cur = 0;
        for (std::size_t i = 1; i < stops.size(); ++i) {
            if (in_panel(stops[i], focus)) {
                cur = i;
            }
        }
        const std::size_t n = stops.size();
        const HWND target = stops[backwards ? (cur + n - 1) % n : (cur + 1) % n];
        HWND pick = target;
        if (target != active_canvas()) {
            HWND fallback = nullptr;
            for (HWND c = ::GetWindow(target, GW_CHILD); c != nullptr; c = ::GetWindow(c, GW_HWNDNEXT)) {
                if (::IsWindowVisible(c) == FALSE || ::IsWindowEnabled(c) == FALSE) {
                    continue;
                }
                if ((::GetWindowLongPtrW(c, GWL_STYLE) & WS_TABSTOP) != 0) {
                    pick = c;
                    fallback = nullptr;
                    break;
                }
                if (fallback == nullptr) {
                    fallback = c;
                }
            }
            if (fallback != nullptr && pick == target) {
                pick = fallback;
            }
        }
        ::SetFocus(pick);
    }

    void refresh_frame_light() {
        invalidate_toolbar();
        refresh_doc_map();
        if (tab_hwnd_ != nullptr) {
            ::InvalidateRect(tab_hwnd_, nullptr, FALSE);
        }
        if (!tabs_.empty()) {
            const auto& at = active_tab();
            const std::wstring title = (at.is_dirty() ? L"*" : L"") +
                                       (at.path.empty() ? at.tab_title() : at.path.wstring()) +
                                       L" - NotEdit";
            wchar_t cur[1024]{};
            ::GetWindowTextW(hwnd_, cur, 1024);
            if (title != cur) {
                ::SetWindowTextW(hwnd_, title.c_str());
            }
        }
    }

    void refresh_menu_states(HMENU m) {
        if (m == nullptr) {
            return;
        }
        const int count = ::GetMenuItemCount(m);
        for (int i = 0; i < count; ++i) {
            if (HMENU sub = ::GetSubMenu(m, i); sub != nullptr) {
                refresh_menu_states(sub);
            }
        }
        if (m != menu_bar_) {
            apply_menu_state(m);
        }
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
                        tab.language = detect_language_for(tab.path, sn.content);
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
        } else if (tabs_.empty() && settings_.remember_session) {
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
            if (!tab.path.empty() && settings_.remember_session) {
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
                                     CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, editor_face().c_str());
        editor_font_bold_ = ::CreateFontW(-scaled_px, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                          DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                          CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, editor_face().c_str());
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
        // Notepad++-like tight rows: natural font height + ~2 px, times the editor's
        // line_spacing multiplier (EditorViewOptions::line_spacing, 1.0 = natural).
        line_h_ = static_cast<int>(
            std::round(static_cast<double>(natural_h + dpi_scale(2)) *
                       std::clamp(view_opts_.line_spacing, 1.0, 3.0)));
    }

    int compute_gutter_width(const DocumentTab& tab) const noexcept {
        return margin_layout(tab).total;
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

        WNDCLASSEXW tbar{};
        tbar.cbSize = sizeof(tbar);
        tbar.style = CS_DBLCLKS;
        tbar.lpfnWndProc = &MainWindow::tab_bar_wnd_proc;
        tbar.hInstance = hinst_;
        tbar.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
        tbar.lpszClassName = L"NotEditTabBar";
        ::RegisterClassExW(&tbar);

        WNDCLASSEXW ib{};
        ib.cbSize = sizeof(ib);
        ib.lpfnWndProc = &MainWindow::inc_bar_wnd_proc;
        ib.hInstance = hinst_;
        ib.hCursor = ::LoadCursorW(nullptr, IDC_ARROW);
        ib.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        ib.lpszClassName = L"NotEditIncBar";
        ::RegisterClassExW(&ib);

        WNDCLASSEXW cv{};
        cv.cbSize = sizeof(cv);
        cv.style = CS_DBLCLKS;
        cv.lpfnWndProc = &MainWindow::canvas_wnd_proc;
        cv.hInstance = hinst_;
        cv.hCursor = ::LoadCursorW(nullptr, IDC_IBEAM);
        cv.lpszClassName = L"NotEditCanvas";
        ::RegisterClassExW(&cv);
    }

    // ---------------------------------------------------------------- menus
    static void menu_add(HMENU m, UINT id, const wchar_t* text) {
        ::AppendMenuW(m, MF_STRING, id, text);
    }
    static void menu_sep(HMENU m) { ::AppendMenuW(m, MF_SEPARATOR, 0, nullptr); }
    static HMENU menu_sub(HMENU parent, const wchar_t* text) {
        HMENU sub = ::CreatePopupMenu();
        ::AppendMenuW(parent, MF_POPUP, reinterpret_cast<UINT_PTR>(sub), text);
        return sub;
    }

    /// Notepad++ 樣式標記 / 清除樣式標記 / 跳到下一個・上一個樣式 submenus.
    static void append_style_menus(HMENU parent) {
        HMENU mark = menu_sub(parent, L"樣式標記");
        HMENU clear = menu_sub(parent, L"清除樣式標記");
        HMENU next = menu_sub(parent, L"跳到下一個樣式標記");
        HMENU prev = menu_sub(parent, L"跳到上一個樣式標記");
        for (UINT s = 1; s <= 5; ++s) {
            const std::wstring lbl = L"使用第 " + std::to_wstring(s) + L" 種樣式";
            menu_add(mark, kCmdEditStyle1 + (s - 1), lbl.c_str());
            const std::wstring cl = L"清除第 " + std::to_wstring(s) + L" 種樣式";
            menu_add(clear, kCmdMarkClearBase + s, cl.c_str());
            const std::wstring nl = L"第 " + std::to_wstring(s) + L" 種樣式";
            menu_add(next, kCmdMarkNextBase + s, nl.c_str());
            menu_add(prev, kCmdMarkPrevBase + s, nl.c_str());
        }
        menu_sep(clear);
        menu_add(clear, kCmdEditClearStyles, L"清除所有樣式");
        menu_sep(next);
        menu_add(next, kCmdMarkNextBase, L"任何樣式");
        menu_sep(prev);
        menu_add(prev, kCmdMarkPrevBase, L"任何樣式");
    }

    HMENU build_menu() {
        HMENU bar = ::CreateMenu();

        // 檔案(F)
        HMENU f = menu_sub(bar, L"檔案(&F)");
        menu_add(f, kCmdFileNew, L"新增(&N)\tCtrl+N");
        menu_add(f, kCmdFileOpen, L"開啟舊檔(&O)...\tCtrl+O");
        HMENU f_folder = menu_sub(f, L"開啟檔案所在資料夾");
        menu_add(f_folder, kCmdFileOpenFolder, L"檔案總管");
        menu_add(f_folder, kCmdFileOpenCmd, L"命令提示字元");
        menu_add(f, kCmdFileOpenWorkspace, L"開啟資料夾作為工作區...");
        menu_add(f, kCmdFileReload, L"重新載入(&R)");
        menu_add(f, kCmdFileSave, L"儲存(&S)\tCtrl+S");
        menu_add(f, kCmdFileSaveAs, L"另存新檔(&A)...\tCtrl+Alt+S");
        menu_add(f, kCmdFileSaveAll, L"全部儲存(&V)\tCtrl+Shift+S");
        menu_add(f, kCmdFileRename, L"重新命名(&M)...");
        menu_add(f, kCmdFileCloseTab, L"關閉(&C)\tCtrl+W");
        menu_add(f, kCmdFileCloseAll, L"全部關閉(&L)\tCtrl+Shift+W");
        HMENU f_more = menu_sub(f, L"更多關閉方式");
        menu_add(f_more, kCmdFileCloseOthers, L"關閉其他檔案");
        menu_add(f_more, kCmdFileCloseLeft, L"關閉左側全部檔案");
        menu_add(f_more, kCmdFileCloseRight, L"關閉右側全部檔案");
        menu_add(f_more, kCmdFileCloseUnchanged, L"關閉所有未變更的檔案");
        menu_add(f, kCmdFileRecycle, L"移至資源回收筒");
        menu_sep(f);
        menu_add(f, kCmdFileExportHtml, L"匯出 Markdown 為 HTML...");
        menu_add(f, kCmdFilePrint, L"列印(&P)...\tCtrl+P");
        menu_sep(f);
        recent_menu_ = menu_sub(f, L"最近開啟的檔案");
        rebuild_recent_menu();
        menu_sep(f);
        menu_add(f, kCmdFileExit, L"結束(&X)\tAlt+F4");

        // 編輯(E)
        HMENU e = menu_sub(bar, L"編輯(&E)");
        menu_add(e, kCmdEditUndo, L"復原(&U)\tCtrl+Z");
        menu_add(e, kCmdEditRedo, L"重做(&R)\tCtrl+Y");
        menu_sep(e);
        menu_add(e, kCmdEditCut, L"剪下(&T)\tCtrl+X");
        menu_add(e, kCmdEditCopy, L"複製(&C)\tCtrl+C");
        menu_add(e, kCmdEditPaste, L"貼上(&P)\tCtrl+V");
        menu_add(e, kCmdEditDelete, L"刪除(&D)\tDel");
        menu_add(e, kCmdEditSelectAll, L"全選(&S)\tCtrl+A");
        menu_add(e, kCmdEditBeginEndSelect, L"開始/結束選取");
        menu_sep(e);
        HMENU e_clip = menu_sub(e, L"複製到剪貼簿");
        menu_add(e_clip, kCmdFileCopyPath, L"複製完整檔案路徑");
        menu_add(e_clip, kCmdFileCopyName, L"複製檔案名稱");
        menu_add(e_clip, kCmdFileCopyDir, L"複製目前目錄路徑");
        HMENU e_indent = menu_sub(e, L"縮排");
        menu_add(e_indent, kCmdEditIndent, L"增加縮排\tTab");
        menu_add(e_indent, kCmdEditOutdent, L"減少縮排\tShift+Tab");
        HMENU e_case = menu_sub(e, L"轉換大小寫");
        menu_add(e_case, kCmdEditUpper, L"轉為大寫(&U)\tCtrl+Shift+U");
        menu_add(e_case, kCmdEditLower, L"轉為小寫(&L)\tCtrl+U");
        menu_add(e_case, kCmdEditProperCase, L"每字首字大寫 (Proper Case)");
        menu_add(e_case, kCmdCaseProperBlend, L"每字首字大寫 (保留其他大寫)");
        menu_add(e_case, kCmdEditSentenceCase, L"句首大寫 (Sentence case)");
        menu_add(e_case, kCmdCaseSentenceBlend, L"句首大寫 (保留其他大寫)");
        menu_add(e_case, kCmdEditInvertCase, L"大小寫反轉");
        menu_add(e_case, kCmdEditRandomCase, L"隨機大小寫");
        HMENU e_line = menu_sub(e, L"行操作");
        menu_add(e_line, kCmdEditDupLine, L"複製目前行\tCtrl+D");
        menu_add(e_line, kCmdEditDelLine, L"刪除目前行\tCtrl+Shift+L");
        menu_add(e_line, kCmdXfUnique, L"移除重複行");
        menu_add(e_line, kCmdLineRemoveConsecDup, L"移除連續重複行");
        menu_add(e_line, kCmdEditSplitLines, L"分割行\tCtrl+I");
        menu_add(e_line, kCmdEditJoinLines, L"合併行\tCtrl+J");
        menu_add(e_line, kCmdEditMoveLineUp, L"上移目前行\tCtrl+Shift+Up");
        menu_add(e_line, kCmdEditMoveLineDown, L"下移目前行\tCtrl+Shift+Down");
        menu_add(e_line, kCmdXfDelEmpty, L"移除空行 (包含空白字元)");
        menu_add(e_line, kCmdEditBlankAbove, L"在上方插入空白行\tCtrl+Alt+Enter");
        menu_add(e_line, kCmdEditBlankBelow, L"在下方插入空白行\tCtrl+Alt+Shift+Enter");
        menu_sep(e_line);
        menu_add(e_line, kCmdXfReverse, L"反轉行順序");
        menu_add(e_line, kCmdXfSortAsc, L"依字典順序遞增排序行");
        menu_add(e_line, kCmdXfSortDesc, L"依字典順序遞減排序行");
        menu_add(e_line, kCmdXfSortNatural, L"依自然順序排序行");
        menu_add(e_line, kCmdEditSortCiAsc, L"依字典順序遞增排序行 (忽略大小寫)");
        menu_add(e_line, kCmdLineSortCiDesc, L"依字典順序遞減排序行 (忽略大小寫)");
        menu_add(e_line, kCmdEditSortLenAsc, L"依長度遞增排序行");
        menu_add(e_line, kCmdLineSortLenDesc, L"依長度遞減排序行");
        menu_add(e_line, kCmdLineSortIntAsc, L"依整數遞增排序行");
        menu_add(e_line, kCmdLineSortIntDesc, L"依整數遞減排序行");
        menu_add(e_line, kCmdLineSortDotAsc, L"依小數 (句點) 遞增排序行");
        menu_add(e_line, kCmdLineSortDotDesc, L"依小數 (句點) 遞減排序行");
        menu_add(e_line, kCmdLineSortCommaAsc, L"依小數 (逗號) 遞增排序行");
        menu_add(e_line, kCmdLineSortCommaDesc, L"依小數 (逗號) 遞減排序行");
        menu_add(e_line, kCmdLineSortRandom, L"隨機排序行");
        HMENU e_comment = menu_sub(e, L"註解/取消註解");
        menu_add(e_comment, kCmdEditToggleComment, L"切換單行註解\tCtrl+Q");
        menu_add(e_comment, kCmdCommentSet, L"設定單行註解\tCtrl+K");
        menu_add(e_comment, kCmdCommentRemove, L"取消單行註解\tCtrl+Shift+K");
        menu_add(e_comment, kCmdEditBlockComment, L"區塊註解\tCtrl+Shift+Q");
        menu_add(e_comment, kCmdEditBlockUncomment, L"取消區塊註解");
        HMENU e_auto = menu_sub(e, L"自動完成");
        menu_add(e_auto, kCmdEditAutoComplete, L"單字自動完成\tCtrl+Enter");
        HMENU e_eol = menu_sub(e, L"換行格式轉換");
        menu_add(e_eol, kCmdEolCrlf, L"轉換為 Windows 格式 (CR LF)");
        menu_add(e_eol, kCmdEolLf, L"轉換為 Unix 格式 (LF)");
        menu_add(e_eol, kCmdEolCr, L"轉換為 Macintosh 格式 (CR)");
        HMENU e_blank = menu_sub(e, L"空白字元操作");
        menu_add(e_blank, kCmdXfTrimTrail, L"移除行尾空白");
        menu_add(e_blank, kCmdXfTrimLead, L"移除行首空白");
        menu_add(e_blank, kCmdEditTrimBoth, L"移除行首與行尾空白");
        menu_add(e_blank, kCmdWsEolToSpace, L"EOL 轉為空白");
        menu_add(e_blank, kCmdWsTrimEolToSpace, L"移除首尾空白並將 EOL 轉為空白");
        menu_sep(e_blank);
        menu_add(e_blank, kCmdXfTabToSpace, L"TAB 轉為空白");
        menu_add(e_blank, kCmdXfSpaceToTab, L"空白轉為 TAB (全部)");
        menu_add(e_blank, kCmdWsLeadingSpaceToTab, L"空白轉為 TAB (僅行首)");
        HMENU e_conv = menu_sub(e, L"文字轉換");
        menu_add(e_conv, kCmdXfFullwidth, L"半形轉全形");
        menu_add(e_conv, kCmdXfHalfwidth, L"全形轉半形");
        menu_sep(e_conv);
        menu_add(e_conv, kCmdXfS2T, L"簡體 → 繁體 (台灣詞彙)");
        menu_add(e_conv, kCmdXfT2S, L"繁體 → 簡體 (詞彙轉換)");
        HMENU e_date = menu_sub(e, L"插入");
        menu_add(e_date, kCmdEditInsertDateShort, L"日期時間 (短格式)");
        menu_add(e_date, kCmdEditInsertDateLong, L"日期時間 (長格式)");
        menu_sep(e);
        menu_add(e, kCmdEditColumnModeHelp, L"直行模式說明...");
        menu_add(e, kCmdEditColumnEditor, L"直行編輯器...\tAlt+C");
        menu_sep(e);
        menu_add(e, kCmdEditToggleReadOnly, L"設為唯讀");
        menu_add(e, kCmdEditClearReadOnlyAttr, L"清除檔案的唯讀屬性");

        // 搜尋(S)
        HMENU s = menu_sub(bar, L"搜尋(&S)");
        menu_add(s, kCmdSearchFind, L"尋找(&F)...\tCtrl+F");
        menu_add(s, kCmdSearchFindInFiles, L"在檔案中尋找...\tCtrl+Shift+F");
        menu_add(s, kCmdSearchFindNext, L"尋找下一個(&N)\tF3");
        menu_add(s, kCmdSearchFindPrev, L"尋找上一個(&P)\tShift+F3");
        menu_add(s, kCmdSearchSelFindNext, L"選取並尋找下一個\tCtrl+F3");
        menu_add(s, kCmdSearchSelFindPrev, L"選取並尋找上一個\tCtrl+Shift+F3");
        menu_add(s, kCmdSearchReplace, L"取代(&R)...\tCtrl+H");
        menu_add(s, kCmdSearchIncremental, L"漸進式搜尋(&I)\tCtrl+Alt+I");
        menu_add(s, kCmdSearchResults, L"搜尋結果視窗\tF7");
        menu_add(s, kCmdSearchUndoRif, L"復原檔案取代 (.bak)");
        menu_add(s, kCmdSearchToggleRegex, L"使用規則運算式搜尋 (Regex)");
        menu_add(s, kCmdSearchToggleExtended, L"延伸模式 (\\n \\r \\t \\0 \\x...)");
        menu_add(s, kCmdSearchToggleDotNl, L". 可比對換行字元");
        menu_add(s, kCmdSearchReplaceInSel, L"在選取範圍中全部取代");
        menu_add(s, kCmdSearchFindAllCurrent, L"在目前文件中全部尋找");
        menu_add(s, kCmdSearchFindAllOpen, L"在所有開啟的文件中全部尋找");
        menu_sep(s);
        menu_add(s, kCmdSearchGotoLine, L"到(&G)...\tCtrl+G");
        menu_add(s, kCmdSearchGotoBracket, L"到對應括號(&M)\tCtrl+B");
        menu_add(s, kCmdSearchSelectBrackets, L"選取括號間所有文字\tCtrl+Alt+B");
        menu_add(s, kCmdSearchMark, L"標記(&K)...");
        menu_add(s, kCmdSearchMarkAll, L"全部標記");
        menu_add(s, kCmdSearchCount, L"計數");
        menu_add(s, kCmdSearchMarkLinesOpt, L"全部標記時一併加上書籤");
        append_style_menus(s);
        menu_sep(s);
        HMENU s_bm = menu_sub(s, L"書籤");
        menu_add(s_bm, kCmdBookmarkToggle, L"切換書籤\tCtrl+F2");
        menu_add(s_bm, kCmdBookmarkNext, L"下一個書籤\tF2");
        menu_add(s_bm, kCmdBookmarkPrev, L"上一個書籤\tShift+F2");
        menu_add(s_bm, kCmdBookmarkClear, L"清除所有書籤");
        menu_add(s_bm, kCmdBookmarkCut, L"剪下書籤行");
        menu_add(s_bm, kCmdBookmarkCopy, L"複製書籤行");
        menu_add(s_bm, kCmdBookmarkPasteReplace, L"貼上以取代書籤行");
        menu_add(s_bm, kCmdBookmarkDelete, L"刪除書籤行");
        menu_add(s_bm, kCmdBookmarkDelUnmarked, L"刪除未標記的行");
        menu_add(s_bm, kCmdBookmarkInvert, L"反向書籤");

        // 檢視(V)
        HMENU v = menu_sub(bar, L"檢視(&V)");
        menu_add(v, kCmdViewAlwaysOnTop, L"永遠在最上層");
        menu_add(v, kCmdViewFullScreen, L"切換全螢幕模式\tF11");
        menu_add(v, kCmdViewPostIt, L"便利貼模式\tF12");
        menu_sep(v);
        HMENU v_sym = menu_sub(v, L"顯示符號");
        menu_add(v_sym, kCmdViewShowWs, L"顯示空白與 TAB");
        menu_add(v_sym, kCmdViewShowEol, L"顯示行尾符號");
        menu_add(v_sym, kCmdViewShowAll, L"顯示所有字元");
        menu_sep(v_sym);
        menu_add(v_sym, kCmdViewShowIndent, L"顯示縮排參考線");
        menu_add(v_sym, kCmdViewShowWrapSym, L"顯示換行符號");
        HMENU v_zoom = menu_sub(v, L"縮放");
        menu_add(v_zoom, kCmdViewZoomIn, L"放大\tCtrl+滑鼠滾輪向上 / Ctrl++");
        menu_add(v_zoom, kCmdViewZoomOut, L"縮小\tCtrl+滑鼠滾輪向下 / Ctrl+-");
        menu_add(v_zoom, kCmdViewZoomReset, L"恢復預設縮放\tCtrl+0");
        menu_sep(v);
        menu_add(v, kCmdViewLineNumbers, L"顯示行號");
        menu_add(v, kCmdViewWordWrap, L"自動換行(&W)");
        menu_add(v, kCmdViewTypewriter, L"打字機模式 (游標置中)");
        menu_add(v, kCmdViewSpellCheck, L"拼字檢查 (英文)");
        menu_add(v, kCmdViewHex, L"十六進位模式\tCtrl+Alt+H");
        menu_add(v, kCmdViewToolbar, L"顯示工具列");
        menu_sep(v);
        menu_add(v, kCmdViewFoldAll, L"摺疊全部\tAlt+0");
        menu_add(v, kCmdViewUnfoldAll, L"展開全部\tAlt+Shift+0");
        menu_add(v, kCmdViewFoldCurrent, L"摺疊目前層級\tCtrl+Alt+F");
        menu_add(v, kCmdViewUnfoldCurrent, L"展開目前層級\tCtrl+Alt+Shift+F");
        menu_add(v, kCmdViewToggleFold, L"切換目前摺疊");
        HMENU v_fold = menu_sub(v, L"摺疊層級");
        HMENU v_unfold = menu_sub(v, L"展開層級");
        for (UINT lvl = 1; lvl <= 8; ++lvl) {
            const std::wstring lbl = std::to_wstring(lvl) + L"\tAlt+" + std::to_wstring(lvl);
            menu_add(v_fold, kCmdFoldLevelBase + lvl, lbl.c_str());
            const std::wstring ulbl =
                std::to_wstring(lvl) + L"\tAlt+Shift+" + std::to_wstring(lvl);
            menu_add(v_unfold, kCmdUnfoldLevelBase + lvl, ulbl.c_str());
        }
        menu_add(v, kCmdEditHideLines, L"隱藏行\tAlt+H");
        menu_add(v, kCmdEditShowHiddenLines, L"顯示所有隱藏行");
        menu_sep(v);
        menu_add(v, kCmdViewSummary, L"摘要...");
        menu_sep(v);
        menu_add(v, kCmdViewDocMap, L"文件地圖");
        menu_add(v, kCmdViewDocList, L"文件清單");
        menu_add(v, kCmdViewSideFunctions, L"函式清單");
        menu_add(v, kCmdViewSideWorkspace, L"資料夾工作區");
        menu_add(v, kCmdViewBottomPanel, L"搜尋結果面板");
        menu_sep(v);
        menu_add(v, kCmdViewSplit, L"分割檢視 (雙檢視)");
        menu_add(v, kCmdViewSwitchPane, L"聚焦於另一個檢視\tF8");
        menu_add(v, kCmdViewMoveOther, L"移到另一個檢視");
        menu_add(v, kCmdViewCloneOther, L"複製到另一個檢視");
        menu_add(v, kCmdViewSyncV, L"同步垂直捲動");
        menu_add(v, kCmdViewSyncH, L"同步水平捲動");

        // 編碼(N)
        HMENU n = menu_sub(bar, L"編碼(&N)");
        menu_add(n, kCmdEncAnsi, L"ANSI");
        menu_add(n, kCmdEncAsUtf8, L"UTF-8");
        menu_add(n, kCmdEncAsUtf8Bom, L"UTF-8-BOM");
        menu_add(n, kCmdEncAsUtf16Be, L"UTF-16 BE BOM");
        menu_add(n, kCmdEncAsUtf16Le, L"UTF-16 LE BOM");
        HMENU n_cs = menu_sub(n, L"字元集");
        HMENU n_zh = menu_sub(n_cs, L"中文");
        menu_add(n_zh, kCmdEncAsBig5, L"Big5 (繁體)");
        menu_add(n_zh, kCmdEncAsGbk, L"GB2312 / GBK (簡體)");
        HMENU n_ja = menu_sub(n_cs, L"日文");
        menu_add(n_ja, kCmdEncAsShiftJis, L"Shift-JIS");
        HMENU n_we = menu_sub(n_cs, L"西歐語系");
        menu_add(n_we, kCmdEncAsWin1252, L"Windows-1252");
        menu_sep(n);
        menu_add(n, kCmdEncUtf8, L"轉換為 UTF-8");
        menu_add(n, kCmdEncUtf8Bom, L"轉換為 UTF-8-BOM");
        menu_add(n, kCmdEncUtf16Be, L"轉換為 UTF-16 BE BOM");
        menu_add(n, kCmdEncUtf16Le, L"轉換為 UTF-16 LE BOM");
        HMENU n_conv = menu_sub(n, L"轉換為其他字元集");
        menu_add(n_conv, kCmdEncBig5, L"Big5 (繁體中文)");
        menu_add(n_conv, kCmdEncGbk, L"GBK (簡體中文)");
        menu_add(n_conv, kCmdEncShiftJis, L"Shift-JIS (日文)");
        menu_add(n_conv, kCmdEncWin1252, L"Windows-1252");

        // 語言(L)
        lang_menu_ = menu_sub(bar, L"語言(&L)");
        fill_language_menu(lang_menu_);

        // 設定(T)
        HMENU t = menu_sub(bar, L"設定(&T)");
        menu_add(t, kCmdSetPrefs, L"偏好設定(&P)...");
        HMENU t_theme = menu_sub(t, L"佈景主題");
        for (int i = 0; i < editor_theme_count(); ++i) {
            menu_add(t_theme, kCmdThemeBase + static_cast<UINT>(i), editor_theme_name(i));
        }
        menu_add(t, kCmdViewDark, L"深色模式");
        menu_add(t, kCmdSetShortcuts, L"快捷鍵對應表(&S)...");
        menu_sep(t);
        menu_add(t, kCmdToolsInstallShell, L"安裝檔案總管右鍵選單");
        menu_add(t, kCmdToolsUninstallShell, L"移除檔案總管右鍵選單");

        // 工具(O)
        HMENU o = menu_sub(bar, L"工具(&O)");
        const struct {
            const wchar_t* label;
            UINT gen;
        } hashes[] = {{L"MD5", kCmdHashMd5Gen},
                      {L"SHA-1", kCmdHashSha1Gen},
                      {L"SHA-256", kCmdHashSha256Gen},
                      {L"SHA-512", kCmdHashSha512Gen}};
        for (const auto& h : hashes) {
            HMENU hm = menu_sub(o, h.label);
            menu_add(hm, h.gen, L"產生...");
            menu_add(hm, h.gen + 1, L"從檔案產生...");
            menu_add(hm, h.gen + 2, L"將選取文字的雜湊值複製到剪貼簿");
        }
        menu_sep(o);
        menu_add(o, kCmdToolsCompare, L"比較兩個檔案 (並排 Diff)");
        menu_add(o, kCmdToolsDiffNext, L"下一個差異\tAlt+F7");
        menu_add(o, kCmdToolsDiffPrev, L"上一個差異\tAlt+Shift+F7");
        menu_sep(o);
        menu_add(o, kCmdToolsAiAssistant, L"AI 文件助手 (OpenRouter)...\tCtrl+Shift+A");
        menu_add(o, kCmdXfJsonPretty, L"JSON 格式化");
        menu_add(o, kCmdXfJsonMinify, L"JSON 壓縮");
        menu_add(o, kCmdXfXmlPretty, L"XML 格式化");
        menu_add(o, kCmdToolsWordCount, L"字數統計 (中日韓)");
        menu_add(o, kCmdToolsSymbols, L"函式清單彈窗");

        // 巨集(M)
        macro_menu_ = menu_sub(bar, L"巨集(&M)");
        rebuild_macro_menu();

        // 執行(R)
        HMENU r = menu_sub(bar, L"執行(&R)");
        menu_add(r, kCmdRunRun, L"執行(&R)...\tF5");
        menu_sep(r);
        menu_add(r, kCmdRunBrowser, L"在預設瀏覽器開啟");
        menu_add(r, kCmdRunExplorer, L"在檔案總管開啟所在資料夾");

        // 視窗(W)
        window_menu_ = menu_sub(bar, L"視窗(&W)");
        rebuild_window_menu();

        // ？
        HMENU q = menu_sub(bar, L"？");
        menu_add(q, kCmdHelpCmdLine, L"命令列參數...");
        menu_sep(q);
        menu_add(q, kCmdHelpAbout, L"關於 NotEdit...\tF1");

        menu_bar_ = bar;
        return bar;
    }

    static void clear_menu(HMENU m) {
        while (::GetMenuItemCount(m) > 0) {
            ::DeleteMenu(m, 0, MF_BYPOSITION);
        }
    }

    void rebuild_recent_menu() {
        if (recent_menu_ == nullptr) {
            return;
        }
        clear_menu(recent_menu_);
        menu_add(recent_menu_, kCmdFileRestoreClosed, L"還原最近關閉的檔案\tCtrl+Shift+T");
        menu_add(recent_menu_, kCmdFileOpenAllRecent, L"開啟所有最近的檔案");
        menu_add(recent_menu_, kCmdFileClearRecent, L"清除清單");
        if (!settings_.recent_files.empty()) {
            menu_sep(recent_menu_);
        }
        for (std::size_t i = 0; i < settings_.recent_files.size() && i < recent_limit(); ++i) {
            std::wstring label = L"&" + std::to_wstring((i + 1) % 10) + L": " +
                                 to_wide(settings_.recent_files[i]);
            menu_add(recent_menu_, kCmdRecentBase + static_cast<UINT>(i), label.c_str());
        }
    }

    void rebuild_macro_menu() {
        if (macro_menu_ == nullptr) {
            return;
        }
        clear_menu(macro_menu_);
        menu_add(macro_menu_, kCmdMacroRecord, L"開始錄製\tCtrl+Shift+R");
        menu_add(macro_menu_, kCmdMacroStop, L"停止錄製\tCtrl+Shift+R");
        menu_add(macro_menu_, kCmdMacroPlay, L"播放\tCtrl+Shift+P");
        menu_add(macro_menu_, kCmdMacroSave, L"儲存目前錄製的巨集...");
        menu_add(macro_menu_, kCmdMacroRunMulti, L"多次執行巨集...");
        if (!settings_.macros.empty()) {
            menu_sep(macro_menu_);
        }
        for (std::size_t i = 0; i < settings_.macros.size() && i < kMaxMacros; ++i) {
            const std::string& entry = settings_.macros[i];
            const std::wstring name = to_wide(entry.substr(0, entry.find('\t')));
            menu_add(macro_menu_, kCmdMacroBase + static_cast<UINT>(i), name.c_str());
        }
    }

    void rebuild_window_menu() {
        if (window_menu_ == nullptr) {
            return;
        }
        clear_menu(window_menu_);
        HMENU sort = menu_sub(window_menu_, L"排序");
        menu_add(sort, kCmdWinSortName, L"依名稱遞增");
        menu_add(sort, kCmdWinSortPath, L"依路徑遞增");
        menu_add(sort, kCmdWinSortType, L"依類型遞增");
        menu_add(window_menu_, kCmdWinWindows, L"視窗(&W)...");
        if (!tabs_.empty()) {
            menu_sep(window_menu_);
        }
        for (std::size_t i = 0; i < tabs_.size() && i < kMaxWindowMenuDocs; ++i) {
            std::wstring label = (i < 9 ? (L"&" + std::to_wstring(i + 1) + L": ") : L"   ") +
                                 (tabs_[i].path.empty() ? tabs_[i].tab_title()
                                                        : tabs_[i].path.wstring());
            menu_add(window_menu_, kCmdWinDocBase + static_cast<UINT>(i), label.c_str());
        }
    }



    /// Central enable logic shared by menus, context menus and the toolbar.
    bool is_cmd_enabled(UINT id) const {
        if (tabs_.empty()) {
            return true;
        }
        const DocumentTab& tab = tabs_[tab_index_for_pane(active_pane_)];
        const bool text = !tab.hex_mode;
        const bool editable = text && !tab.read_only;
        const bool has_path = !tab.path.empty();
        const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
        const bool has_sel = !sel.is_empty();
        const std::size_t idx = tab_index_for_pane(active_pane_);
        {
            const auto cs = lineops::comment_style_for(tab.language);
            switch (id) {
            case kCmdEditUpper:
            case kCmdEditLower:
            case kCmdEditProperCase:
            case kCmdCaseProperBlend:
            case kCmdEditSentenceCase:
            case kCmdCaseSentenceBlend:
            case kCmdEditInvertCase:
            case kCmdEditRandomCase:
            case kCmdSearchReplaceInSel:
                return editable && has_sel;
            case kCmdEncAnsi:
                return text && ansi_encoding().has_value();
            case kCmdEditToggleComment:
            case kCmdCommentSet:
            case kCmdCommentRemove:
                return editable && !cs.empty();
            case kCmdEditBlockComment:
            case kCmdEditBlockUncomment:
                return editable && cs.has_block();
            case kCmdSearchFindAllCurrent:
            case kCmdSearchFindAllOpen:
            case kCmdSearchCount:
            case kCmdSearchMarkAll:
                return text && find_buf_[0] != L'\0';
            default:
                if (id >= kCmdCaseProperBlend && id < kCmd2b1End &&
                    id != kCmdSearchToggleExtended && id != kCmdSearchToggleDotNl &&
                    id != kCmdSearchMarkLinesOpt) {
                    return editable;
                }
                break;
            }
        }
        switch (id) {
        case kCmdEditUndo:
            return tab.hex_mode ? (tab.hex_buf.has_value() && tab.hex_buf->can_undo())
                                : (!tab.read_only && tab.buffer.can_undo());
        case kCmdEditRedo:
            return tab.hex_mode ? (tab.hex_buf.has_value() && tab.hex_buf->can_redo())
                                : (!tab.read_only && tab.buffer.can_redo());
        case kCmdEditCut:
        case kCmdEditDelete:
            return editable && has_sel;
        case kCmdEditCopy:
            return text && has_sel;
        case kCmdEditPaste:
            return editable && ::IsClipboardFormatAvailable(CF_UNICODETEXT) != 0;
        case kCmdFileSave:
            return tab.is_dirty() || !has_path;
        case kCmdFileSaveAll:
            return std::any_of(tabs_.begin(), tabs_.end(),
                               [](const DocumentTab& t) { return t.is_dirty(); });
        case kCmdFileReload:
        case kCmdFileRename:
        case kCmdFileRecycle:
        case kCmdFileOpenFolder:
        case kCmdFileOpenCmd:
        case kCmdFileCopyPath:
        case kCmdFileCopyName:
        case kCmdFileCopyDir:
        case kCmdRunBrowser:
        case kCmdRunExplorer:
            return has_path;
        case kCmdEditClearReadOnlyAttr: {
            if (!has_path) {
                return false;
            }
            const DWORD attrs = ::GetFileAttributesW(tab.path.c_str());
            return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_READONLY) != 0;
        }
        case kCmdFileCloseOthers:
            return tabs_.size() > 1;
        case kCmdFileCloseLeft:
            return idx > 0;
        case kCmdFileCloseRight:
            return idx + 1 < tabs_.size();
        case kCmdFileRestoreClosed:
            return !closed_paths_.empty();
        case kCmdFileOpenAllRecent:
        case kCmdFileClearRecent:
            return !settings_.recent_files.empty();
        case kCmdViewSwitchPane:
        case kCmdViewSyncV:
        case kCmdViewSyncH:
            return split_view_;
        case kCmdViewMoveOther:
        case kCmdViewCloneOther:
            return true;
        case kCmdToolsDiffNext:
        case kCmdToolsDiffPrev:
            return diff_mode_;
        case kCmdSearchUndoRif:
            return !last_rif_backups_.empty();
        case kCmdMacroRecord:
            return !macro_recording_;
        case kCmdMacroStop:
            return macro_recording_;
        case kCmdMacroPlay:
        case kCmdMacroSave:
        case kCmdMacroRunMulti:
            return !macro_recording_ && !macro_current_.empty();
        case kCmdEditDupLine:
        case kCmdEditDelLine:
        case kCmdEditJoinLines:
        case kCmdEditToggleComment:
        case kCmdEditInsertDateShort:
        case kCmdEditInsertDateLong:
        case kCmdEditTrimBoth:
        case kCmdBookmarkCut:
        case kCmdBookmarkPasteReplace:
        case kCmdBookmarkDelete:
        case kCmdBookmarkDelUnmarked:
        case kCmdXfSortNatural:
        case kCmdXfSortAsc:
        case kCmdXfSortDesc:
        case kCmdXfReverse:
        case kCmdXfUnique:
        case kCmdXfDelEmpty:
        case kCmdXfTrimLead:
        case kCmdXfTrimTrail:
        case kCmdXfFullwidth:
        case kCmdXfHalfwidth:
        case kCmdXfTabToSpace:
        case kCmdXfSpaceToTab:
        case kCmdXfJsonPretty:
        case kCmdXfJsonMinify:
        case kCmdXfXmlPretty:
        case kCmdXfS2T:
        case kCmdXfT2S:
        case kCmdToolsAiAssistant:
            return editable;
        case kCmdEditSelectAll:
        case kCmdEditBeginEndSelect:
        case kCmdSearchGotoLine:
        case kCmdSearchGotoBracket:
        case kCmdSearchSelectBrackets:
        case kCmdEditOpenFileAtCaret:
        case kCmdEditSearchWeb:
        case kCmdSearchSelFindNext:
        case kCmdSearchSelFindPrev:
            return text;
        case kCmdEncAsUtf8:
        case kCmdEncAsUtf8Bom:
        case kCmdEncAsUtf16Be:
        case kCmdEncAsUtf16Le:
        case kCmdEncAsBig5:
        case kCmdEncAsGbk:
        case kCmdEncAsShiftJis:
        case kCmdEncAsWin1252:
            return text && has_path;
        default:
            return true;
        }
    }

    /// 0 = unchecked, 1 = check mark, 2 = radio bullet.
    int cmd_check_state(UINT id) const {
        if (tabs_.empty()) {
            return 0;
        }
        const DocumentTab& tab = tabs_[tab_index_for_pane(active_pane_)];
        const auto radio = [](bool on) { return on ? 2 : 0; };
        const auto check = [](bool on) { return on ? 1 : 0; };
        if (id >= kCmdLangBase && id < kCmdLangBase + language_command_count()) {
            return radio(tab.language == highlight::languages()[id - kCmdLangBase].id);
        }
        if (id >= kCmdWinDocBase && id < kCmdWinDocBase + kMaxWindowMenuDocs) {
            return radio(id - kCmdWinDocBase == tab_index_for_pane(active_pane_));
        }
        if (id >= kCmdThemeBase && id < kCmdThemeBase + 16U) {
            return radio(static_cast<int>(id - kCmdThemeBase) == editor_theme_);
        }
        const auto& vo = view_opts_;
        using file_io::Encoding;
        switch (id) {
        case kCmdViewShowWs:
            return check(vo.show_whitespace);
        case kCmdViewShowEol:
            return check(vo.show_eol);
        case kCmdViewShowAll:
            return check(vo.show_whitespace && vo.show_eol);
        case kCmdViewShowIndent:
            return check(vo.show_indent_guides);
        case kCmdViewShowWrapSym:
            return check(vo.show_wrap_symbol);
        case kCmdViewDocMap:
            return check(settings_.show_doc_map);
        case kCmdSearchToggleExtended:
            return check(search_extended_);
        case kCmdSearchToggleDotNl:
            return check(search_dot_nl_);
        case kCmdSearchMarkLinesOpt:
            return check(mark_bookmarks_lines_);
        case kCmdFuncSort:
            return check(func_sorted_);
        case kCmdEncAsUtf8:
            return radio(tab.encoding == Encoding::Utf8);
        case kCmdEncAsUtf8Bom:
            return radio(tab.encoding == Encoding::Utf8Bom);
        case kCmdEncAsUtf16Be:
            return radio(tab.encoding == Encoding::Utf16Be);
        case kCmdEncAsUtf16Le:
            return radio(tab.encoding == Encoding::Utf16Le);
        case kCmdEncAsBig5:
            return radio(tab.encoding == Encoding::Big5);
        case kCmdEncAsGbk:
            return radio(tab.encoding == Encoding::Gbk);
        case kCmdEncAsShiftJis:
            return radio(tab.encoding == Encoding::ShiftJis);
        case kCmdEncAsWin1252:
            return radio(tab.encoding == Encoding::Windows1252);
        case kCmdEncAnsi:
            return radio(ansi_encoding().has_value() && tab.encoding == *ansi_encoding());
        case kCmdEolCrlf:
            return radio(tab.eol == file_io::Eol::Crlf);
        case kCmdEolLf:
            return radio(tab.eol == file_io::Eol::Lf);
        case kCmdEolCr:
            return radio(tab.eol == file_io::Eol::Cr);
        case kCmdViewHex:
            return check(tab.hex_mode);
        case kCmdViewDark:
            return check(settings_.dark_mode);
        case kCmdViewLineNumbers:
            return check(settings_.show_line_numbers);
        case kCmdViewWordWrap:
            return check(settings_.word_wrap);
        case kCmdViewTypewriter:
            return check(settings_.typewriter_mode);
        case kCmdViewSpellCheck:
            return check(spell_check_enabled_);
        case kCmdViewSideWorkspace:
            return check(side_mode_ == SideMode::Workspace);
        case kCmdViewSideFunctions:
            return check(side_mode_ == SideMode::Functions);
        case kCmdViewDocList:
            return check(side_mode_ == SideMode::DocList);
        case kCmdViewBottomPanel:
        case kCmdSearchResults:
            return check(show_bottom_panel_);
        case kCmdViewSplit:
            return check(split_view_);
        case kCmdToolsCompare:
            return check(diff_mode_);
        case kCmdSearchToggleRegex:
            return check(use_regex_search_);
        case kCmdSearchIncremental:
            return check(inc_bar_ != nullptr && ::IsWindowVisible(inc_bar_) != 0);
        case kCmdEditToggleReadOnly:
            return check(tab.read_only);
        case kCmdEditBeginEndSelect:
            return check(begin_select_anchor_.has_value());
        case kCmdViewAlwaysOnTop:
            return check(settings_.always_on_top);
        case kCmdViewFullScreen:
            return check(full_screen_);
        case kCmdViewPostIt:
            return check(post_it_);
        case kCmdViewSyncV:
            return check(sync_v_);
        case kCmdViewSyncH:
            return check(sync_h_);
        case kCmdViewToolbar:
            return check(settings_.toolbar_visible);
        case kCmdViewToolbarLarge:
            return check(settings_.toolbar_large);
        default:
            return 0;
        }
    }

    /// Applies enable/check/radio state to every command item of a popup (WM_INITMENUPOPUP).
    void apply_menu_state(HMENU m) const {
        const int count = ::GetMenuItemCount(m);
        for (int i = 0; i < count; ++i) {
            MENUITEMINFOW mii{};
            mii.cbSize = sizeof(mii);
            mii.fMask = MIIM_ID | MIIM_FTYPE | MIIM_SUBMENU | MIIM_STATE;
            if (::GetMenuItemInfoW(m, static_cast<UINT>(i), TRUE, &mii) == 0) {
                continue;
            }
            if (mii.hSubMenu != nullptr || (mii.fType & MFT_SEPARATOR) != 0 || mii.wID == 0) {
                continue;
            }
            const UINT id = mii.wID;
            const int chk = cmd_check_state(id);
            MENUITEMINFOW upd{};
            upd.cbSize = sizeof(upd);
            upd.fMask = MIIM_STATE | MIIM_FTYPE;
            upd.fType = (mii.fType & ~static_cast<UINT>(MFT_RADIOCHECK)) |
                        (chk == 2 ? static_cast<UINT>(MFT_RADIOCHECK) : 0U);
            upd.fState = (is_cmd_enabled(id) ? MFS_ENABLED : MFS_GRAYED) |
                         (chk != 0 ? MFS_CHECKED : MFS_UNCHECKED) |
                         (mii.fState & MFS_DEFAULT);
            ::SetMenuItemInfoW(m, static_cast<UINT>(i), TRUE, &upd);
        }
    }

    void sync_menu_checks() {
        // Menu state is applied lazily in WM_INITMENUPOPUP; nothing to push eagerly.
    }

    HACCEL build_accelerators() {
        ACCEL acc[] = {
            // 檔案
            {FCONTROL | FVIRTKEY, 'N', kCmdFileNew},
            {FCONTROL | FVIRTKEY, 'O', kCmdFileOpen},
            {FCONTROL | FVIRTKEY, 'S', kCmdFileSave},
            {FCONTROL | FALT | FVIRTKEY, 'S', kCmdFileSaveAs},
            {FCONTROL | FSHIFT | FVIRTKEY, 'S', kCmdFileSaveAll},
            {FCONTROL | FVIRTKEY, 'W', kCmdFileCloseTab},
            {FCONTROL | FVIRTKEY, VK_F4, kCmdFileCloseTab},
            {FCONTROL | FSHIFT | FVIRTKEY, 'W', kCmdFileCloseAll},
            {FCONTROL | FVIRTKEY, 'P', kCmdFilePrint},
            {FCONTROL | FSHIFT | FVIRTKEY, 'T', kCmdFileRestoreClosed},
            // 編輯
            {FCONTROL | FVIRTKEY, 'Z', kCmdEditUndo},
            {FCONTROL | FVIRTKEY, 'Y', kCmdEditRedo},
            {FCONTROL | FVIRTKEY, 'X', kCmdEditCut},
            {FCONTROL | FVIRTKEY, 'C', kCmdEditCopy},
            {FCONTROL | FVIRTKEY, 'V', kCmdEditPaste},
            {FCONTROL | FVIRTKEY, 'A', kCmdEditSelectAll},
            {FCONTROL | FVIRTKEY, 'D', kCmdEditDupLine},
            {FCONTROL | FSHIFT | FVIRTKEY, 'L', kCmdEditDelLine},
            {FCONTROL | FVIRTKEY, 'J', kCmdEditJoinLines},
            {FCONTROL | FVIRTKEY, 'Q', kCmdEditToggleComment},
            {FCONTROL | FSHIFT | FVIRTKEY, 'Q', kCmdEditBlockComment},
            {FCONTROL | FSHIFT | FVIRTKEY, 'U', kCmdEditUpper},
            {FCONTROL | FVIRTKEY, 'U', kCmdEditLower},
            {FCONTROL | FVIRTKEY, 'I', kCmdEditSplitLines},
        {FCONTROL | FVIRTKEY, VK_RETURN, kCmdEditAutoComplete},
        {FCONTROL | FVIRTKEY, 'K', kCmdCommentSet},
        {FCONTROL | FSHIFT | FVIRTKEY, 'K', kCmdCommentRemove},
        {FCONTROL | FALT | FVIRTKEY, VK_RETURN, kCmdEditBlankAbove},
        {FCONTROL | FALT | FSHIFT | FVIRTKEY, VK_RETURN, kCmdEditBlankBelow},
            {FALT | FVIRTKEY, 'C', kCmdEditColumnEditor},
            // 搜尋
            {FCONTROL | FVIRTKEY, 'F', kCmdSearchFind},
            {FCONTROL | FSHIFT | FVIRTKEY, 'F', kCmdSearchFindInFiles},
            {FCONTROL | FVIRTKEY, 'H', kCmdSearchReplace},
            {FVIRTKEY, VK_F3, kCmdSearchFindNext},
            {FSHIFT | FVIRTKEY, VK_F3, kCmdSearchFindPrev},
            {FCONTROL | FVIRTKEY, VK_F3, kCmdSearchSelFindNext},
            {FCONTROL | FSHIFT | FVIRTKEY, VK_F3, kCmdSearchSelFindPrev},
            {FCONTROL | FALT | FVIRTKEY, 'I', kCmdSearchIncremental},
            {FVIRTKEY, VK_F7, kCmdSearchResults},
            {FCONTROL | FVIRTKEY, 'G', kCmdSearchGotoLine},
            {FCONTROL | FVIRTKEY, 'B', kCmdSearchGotoBracket},
            {FCONTROL | FALT | FVIRTKEY, 'B', kCmdSearchSelectBrackets},
            {FCONTROL | FVIRTKEY, VK_F2, kCmdBookmarkToggle},
            {FVIRTKEY, VK_F2, kCmdBookmarkNext},
            {FSHIFT | FVIRTKEY, VK_F2, kCmdBookmarkPrev},
            // 檢視
            {FVIRTKEY, VK_F11, kCmdViewFullScreen},
            {FVIRTKEY, VK_F12, kCmdViewPostIt},
            {FVIRTKEY, VK_F8, kCmdViewSwitchPane},
            {FALT | FVIRTKEY, '0', kCmdViewFoldAll},
            {FALT | FSHIFT | FVIRTKEY, '0', kCmdViewUnfoldAll},
            {FCONTROL | FALT | FVIRTKEY, 'F', kCmdViewFoldCurrent},
            {FCONTROL | FALT | FSHIFT | FVIRTKEY, 'F', kCmdViewUnfoldCurrent},
            {FALT | FVIRTKEY, 'H', kCmdEditHideLines},
            {FCONTROL | FALT | FVIRTKEY, 'H', kCmdViewHex},
            {FCONTROL | FVIRTKEY, VK_OEM_PLUS, kCmdViewZoomIn},
            {FCONTROL | FVIRTKEY, VK_ADD, kCmdViewZoomIn},
            {FCONTROL | FVIRTKEY, VK_OEM_MINUS, kCmdViewZoomOut},
            {FCONTROL | FVIRTKEY, VK_SUBTRACT, kCmdViewZoomOut},
            {FCONTROL | FVIRTKEY, '0', kCmdViewZoomReset},
            {FCONTROL | FVIRTKEY, VK_DIVIDE, kCmdViewZoomReset},
            // 工具 / 巨集 / 執行 / 視窗 / ？
            {FALT | FVIRTKEY, VK_F7, kCmdToolsDiffNext},
            {FALT | FSHIFT | FVIRTKEY, VK_F7, kCmdToolsDiffPrev},
            {FCONTROL | FSHIFT | FVIRTKEY, 'A', kCmdToolsAiAssistant},
            {FCONTROL | FSHIFT | FVIRTKEY, 'R', kCmdMacroToggle},
            {FCONTROL | FSHIFT | FVIRTKEY, 'P', kCmdMacroPlay},
            {FVIRTKEY, VK_F5, kCmdRunRun},
            {FCONTROL | FVIRTKEY, VK_TAB, kCmdNextDoc},
            {FCONTROL | FSHIFT | FVIRTKEY, VK_TAB, kCmdPrevDoc},
            {FCONTROL | FVIRTKEY, VK_NEXT, kCmdNextDoc},
            {FCONTROL | FVIRTKEY, VK_PRIOR, kCmdPrevDoc},
            {FVIRTKEY, VK_F1, kCmdHelpAbout},
        };
        return ::CreateAcceleratorTableW(acc, static_cast<int>(std::size(acc)));
    }

    void apply_dark_titlebar() {
        const BOOL dark = settings_.dark_mode ? TRUE : FALSE;
        constexpr DWORD kDwmwaUseImmersiveDarkMode = 20;
        ::DwmSetWindowAttribute(hwnd_, kDwmwaUseImmersiveDarkMode, &dark, sizeof(dark));
        // The caption keeps its old colours until the non-client area is redrawn (visible
        // when the theme changes while a modal dialog is active).
        ::SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0,
                       SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        ::RedrawWindow(hwnd_, nullptr, nullptr, RDW_FRAME | RDW_INVALIDATE);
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

    // ---------------------------------------------------------------- function list
    /// Rows of the function list: a tree (classes, then indented members) or, with 排序,
    /// a flat alphabetical list; the filter box keeps rows whose name contains its text.
    void fill_function_list() {
        ::SendMessageW(side_hwnd_, LB_RESETCONTENT, 0, 0);
        func_rows_.clear();
        wchar_t fbuf[256]{};
        if (func_filter_edit_ != nullptr) {
            ::GetWindowTextW(func_filter_edit_, fbuf, 256);
        }
        std::wstring filter = fbuf;
        std::transform(filter.begin(), filter.end(), filter.begin(),
                       [](wchar_t c) { return static_cast<wchar_t>(::towlower(c)); });
        std::vector<std::size_t> order(side_symbols_.size());
        for (std::size_t i = 0; i < order.size(); ++i) {
            order[i] = i;
        }
        if (func_sorted_) {
            std::stable_sort(order.begin(), order.end(), [this](std::size_t a, std::size_t b) {
                return side_symbols_[a].name < side_symbols_[b].name;
            });
        }
        for (const std::size_t i : order) {
            const auto& sym = side_symbols_[i];
            std::wstring name = to_wide(sym.name);
            if (!filter.empty()) {
                std::wstring low = name;
                std::transform(low.begin(), low.end(), low.begin(),
                               [](wchar_t c) { return static_cast<wchar_t>(::towlower(c)); });
                if (low.find(filter) == std::wstring::npos) {
                    continue;
                }
            }
            const bool parent = !func_sorted_ && i + 1 < side_symbols_.size() &&
                                side_symbols_[i + 1].depth > sym.depth;
            std::wstring label(func_sorted_ ? 0 : sym.depth * 4, L' ');
            label += parent ? L"▾ " : L"  ";
            label += name;
            ::SendMessageW(side_hwnd_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
            func_rows_.push_back(i);
        }
        if (func_rows_.empty()) {
            ::SendMessageW(side_hwnd_, LB_ADDSTRING, 0,
                           reinterpret_cast<LPARAM>(side_symbols_.empty()
                                                        ? L"（目前文件無偵測到的函式）"
                                                        : L"（沒有符合的函式）"));
        }
        func_caret_row_ = -2;
        highlight_function_at_caret();
    }

    /// Cheap change signature of the active document (length, lines, content hash).
    std::size_t func_signature() {
        if (tabs_.empty()) {
            return 0;
        }
        const auto& b = active_tab().buffer;
        const std::string& s = b.text();
        const std::size_t h = s.size() <= (4U << 20) ? std::hash<std::string>{}(s) : s.size();
        return h ^ (b.line_count() * 0x9E3779B97F4A7C15ULL);
    }

    /// Debounced refresh (called from the caret timer): rebuild once the text has stayed
    /// unchanged for one tick; also keeps the symbol containing the caret selected.
    void tick_function_list() {
        if (side_mode_ != SideMode::Functions || tabs_.empty() || active_tab().hex_mode) {
            return;
        }
        const std::size_t sig = func_signature();
        if (sig != func_sig_seen_) {
            func_sig_seen_ = sig;
        } else if (sig != func_sig_built_) {
            refresh_sidebar();
            return;
        }
        highlight_function_at_caret();
    }

    void highlight_function_at_caret() {
        if (tabs_.empty() || func_rows_.empty()) {
            return;
        }
        const auto& tab = active_tab();
        const std::size_t line =
            t_char_to_line(tab, tab.buffer.selections()[tab.buffer.primary_selection()].head);
        int best = -1;
        std::size_t best_line = 0;
        for (std::size_t r = 0; r < func_rows_.size(); ++r) {
            const std::size_t l = side_symbols_[func_rows_[r]].line;
            if (l <= line && (best < 0 || l >= best_line)) {
                best = static_cast<int>(r);
                best_line = l;
            }
        }
        if (best != func_caret_row_) {
            func_caret_row_ = best;
            ::SendMessageW(side_hwnd_, LB_SETCURSEL, static_cast<WPARAM>(best), 0);
        }
    }

    void jump_to_function_row(std::size_t row) {
        if (row >= func_rows_.size() || tabs_.empty()) {
            return;
        }
        const std::size_t line = side_symbols_[func_rows_[row]].line;
        auto& tab = active_tab();
        tab.buffer.set_selections({Sel::caret(t_line_to_char(tab, line))});
        ensure_line_visible(tab, line);
        ensure_caret_visible();
        sync_tabs_ui();
        ::SetFocus(active_canvas());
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
            func_sig_built_ = func_signature();
            func_sig_seen_ = func_sig_built_;
            fill_function_list();
            return;
        } else if (side_mode_ == SideMode::DocList) {
            for (const auto& t : tabs_) {
                const std::wstring label = (t.is_dirty() ? L"* " : L"   ") + t.tab_title();
                ::SendMessageW(side_hwnd_, LB_ADDSTRING, 0,
                               reinterpret_cast<LPARAM>(label.c_str()));
            }
            if (!tabs_.empty()) {
                ::SendMessageW(side_hwnd_, LB_SETCURSEL, active_index(), 0);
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
        // Notepad++ layout: type | length/lines | Ln/Col/Pos | EOL | encoding | INS.
        // Fixed fields fit their longest realistic text in the status-bar font.
        HDC dc = ::GetDC(status_hwnd_);
        auto font = reinterpret_cast<HFONT>(::SendMessageW(status_hwnd_, WM_GETFONT, 0, 0));
        HGDIOBJ old_font =
            ::SelectObject(dc, font != nullptr ? font : ::GetStockObject(DEFAULT_GUI_FONT));
        const int pad = dpi_scale(10);
        auto fit = [&](std::initializer_list<const wchar_t*> samples) {
            int best = 0;
            for (const wchar_t* s : samples) {
                SIZE sz{};
                ::GetTextExtentPoint32W(dc, s, static_cast<int>(std::wcslen(s)), &sz);
                best = std::max(best, static_cast<int>(sz.cx));
            }
            return best + pad;
        };
        const int p5 = fit({L"OVR", L"INS"}) + ::GetSystemMetrics(SM_CXVSCROLL);  // + size grip
        const int p4 = fit({L"Windows-1252", L"UTF-8-BOM", L"UTF-16 LE"});
        const int p3 = fit({L"Windows (CR LF)", L"Macintosh (CR)"});
        const int p2 = fit({L"Ln : 99,999    Col : 999    Pos : 9,999,999"});
        const int p1 = fit({L"length : 9,999,999    lines : 99,999"});
        ::SelectObject(dc, old_font);
        ::ReleaseDC(status_hwnd_, dc);
        // Fixed-width fields are anchored to the right; the type field takes what is left.
        int parts[6]{};
        parts[5] = -1;
        parts[4] = w - p5;
        parts[3] = parts[4] - p4;
        parts[2] = parts[3] - p3;
        parts[1] = parts[2] - p2;
        parts[0] = parts[1] - p1;
        // Narrow windows: the type field shrinks first (down to nothing).
        parts[0] = std::max(parts[0], 0);

        ::SendMessageW(status_hwnd_, SB_SETPARTS, 6, reinterpret_cast<LPARAM>(parts));
        status_texts_.fill(std::wstring{});  // parts may have been created or reset: resend
    }

    static std::wstring document_type_description(std::string_view lang) {
        if (lang == "plain") {
            return L"一般文字檔";
        }
        if (const auto* info = highlight::find_language(lang);
            info != nullptr && !info->description.empty()) {
            return to_wide(std::string(info->description));
        }
        if (lang == "markdown") {
            return L"Markdown 檔案";
        }
        if (lang == "json") {
            return L"JSON 檔案";
        }
        if (lang == "xml") {
            return L"XML / HTML 檔案";
        }
        if (lang == "yaml" || lang == "toml") {
            return language_display_name(lang) + L" 設定檔";
        }
        return language_display_name(lang) + L" 原始碼檔案";
    }

    static std::wstring with_thousands(std::size_t n) {
        std::wstring s = std::to_wstring(n);
        for (int i = static_cast<int>(s.size()) - 3; i > 0; i -= 3) {
            s.insert(static_cast<std::size_t>(i), 1, L',');
        }
        return s;
    }

    static std::wstring eol_status_label(file_io::Eol eol) {
        switch (eol) {
        case file_io::Eol::Crlf:
            return L"Windows (CR LF)";
        case file_io::Eol::Lf:
            return L"Unix (LF)";
        case file_io::Eol::Cr:
            return L"Macintosh (CR)";
        }
        return L"";
    }

    void update_status_bar() {
        if (tabs_.empty() || status_hwnd_ == nullptr) {
            return;
        }
        const auto& tab = active_tab();
        std::wstring s0 = document_type_description(tab.language);
        if (diff_mode_) {
            s0 += L" | Diff: +" + std::to_wstring(diff_added_) + L" -" +
                  std::to_wstring(diff_deleted_) + L" ~" + std::to_wstring(diff_changed_);
        }
        if (macro_recording_) {
            s0 += L" | ● 錄製巨集中";
        }
        std::wstring s1;
        std::wstring s2;
        if (tab.hex_mode && tab.hex_buf.has_value()) {
            s1 = L"length : " + with_thousands(static_cast<std::size_t>(tab.hex_buf->size()));
            std::ostringstream oss;
            oss << "Offset : 0x" << std::uppercase << std::hex << tab.hex_pos
                << (tab.hex_ascii_pane ? "    [ASCII]" : "    [HEX]");
            s2 = to_wide(oss.str());
        } else {
            const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
            const std::size_t line = t_char_to_line(tab, sel.head);
            const std::size_t col = sel.head - t_line_to_char(tab, line);
            s1 = L"length : " + with_thousands(t_char_length(tab)) + L"    lines : " +
                 with_thousands(tab.buffer.line_count());
            s2 = L"Ln : " + with_thousands(line + 1) + L"    Col : " + std::to_wstring(col + 1) +
                 L"    Pos : " + with_thousands(sel.head + 1);
            if (!sel.is_empty()) {
                const std::size_t l0 = t_char_to_line(tab, sel.start());
                const std::size_t l1 = t_char_to_line(tab, sel.end());
                s2 += L"    Sel : " + with_thousands(sel.end() - sel.start()) + L" | " +
                      with_thousands(l1 - l0 + 1);
            }
            if (split_view_) {
                s2 += (active_pane_ == 0 ? L"  [左]" : L"  [右]");
            }
        }
        const std::wstring s3 = eol_status_label(tab.eol);
        std::wstring s4 = to_wide(file_io::encoding_label(tab.encoding));
        if (tab.read_only) {
            s4 += L" [唯讀]";
        }
        const std::wstring s5 = overwrite_mode_ ? L"OVR" : L"INS";

        const std::array<const std::wstring*, 6> parts{&s0, &s1, &s2, &s3, &s4, &s5};
        for (std::size_t i = 0; i < parts.size(); ++i) {
            if (status_texts_[i] != *parts[i]) {  // unchanged parts skip the repaint
                status_texts_[i] = *parts[i];
                ::SendMessageW(status_hwnd_, SB_SETTEXTW, static_cast<WPARAM>(i),
                               reinterpret_cast<LPARAM>(parts[i]->c_str()));
            }
        }
    }
    std::array<std::wstring, 6> status_texts_{};

    int visible_line_count(HWND canvas) const noexcept {
        RECT rc{};
        ::GetClientRect(canvas, &rc);
        return std::max(1, static_cast<int>((rc.bottom - rc.top) / line_h_));
    }

    std::size_t line_cells(std::string_view lt) const {
        return char_index_to_cell_col(lt, utf8::char_count(lt));
    }

    /// Widest line of the document in cells. On big documents an edit only widens the
    /// cached value by the caret line; the exact rescan runs when typing pauses.
    std::size_t doc_max_cols(const DocumentTab& tab, bool exact) const {
        const std::uint64_t ver = sync_line_state(tab).text_version;
        if (tab.hmax_version == ver && !exact) {
            return tab.hmax;
        }
        const std::size_t n = tab.buffer.line_count();
        if (!exact && n >= kFoldDeferLines && tab.hmax_version != ~std::uint64_t{0}) {
            const Sel& s = tab.buffer.selections()[tab.buffer.primary_selection()];
            tab.hmax = std::max(tab.hmax,
                                line_cells(tab.buffer.line_text(t_char_to_line(tab, s.head))));
            ::SetTimer(hwnd_, kTimerFoldDefer, 300, nullptr);
        } else {
            std::size_t m = 0;
            for (std::size_t l = 0; l < n; ++l) {
                m = std::max(m, line_cells(tab.buffer.line_text(l)));
            }
            tab.hmax = m;
        }
        tab.hmax_version = ver;
        return tab.hmax;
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
        } else {
            total_rows = total_view_rows(view_rows(canvas, tab), tab);
        }

        std::size_t max_top = total_rows > static_cast<std::size_t>(page_lines)
                                  ? (total_rows - static_cast<std::size_t>(page_lines) + 1)
                                  : 0;
        if (view_opts_.scroll_beyond_last_line && !tab.hex_mode && total_rows > 0) {
            max_top = total_rows - 1;
        }
        tab.top_line = std::min(tab.top_line, max_top);

        SCROLLINFO siv{};
        siv.cbSize = sizeof(siv);
        siv.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
        siv.nMin = 0;
        siv.nMax = static_cast<int>(std::max<std::size_t>(
            1, view_opts_.scroll_beyond_last_line && !tab.hex_mode
                   ? total_rows + static_cast<std::size_t>(page_lines) - 1
                   : total_rows));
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
        // Real content width (hidden when nothing overflows or word wrap is on): the
        // cached document maximum plus the rows on screen.
        std::size_t content_cols = 0;
        if (!settings_.word_wrap && !tab.hex_mode) {
            content_cols = doc_max_cols(tab, false);
            const std::size_t first = tab.top_line;
            const std::size_t last =
                std::min(tab.buffer.line_count(), first + static_cast<std::size_t>(page_lines) + 1);
            for (std::size_t l = first; l < last; ++l) {
                content_cols = std::max(content_cols, line_cells(tab.buffer.line_text(l)));
            }
            content_cols += 2;  // room for the caret after the last character
        }
        sih.nMax = settings_.word_wrap || tab.hex_mode
                       ? 0
                       : std::max(static_cast<int>(content_cols),
                                  static_cast<int>(tab.left_col) + (tab.left_col > 0 ? page_cols : 0)) -
                             1;
        sih.nPage = static_cast<UINT>(page_cols);
        sih.nPos = static_cast<int>(tab.left_col);
        ::SetScrollInfo(canvas, SB_HORZ, &sih, TRUE);

        const std::size_t pane = (canvas == canvas_right_) ? 1 : 0;
        if (tab.top_line != last_notified_top_[pane] || tab.left_col != last_notified_left_[pane]) {
            last_notified_top_[pane] = tab.top_line;
            last_notified_left_[pane] = tab.left_col;
            on_canvas_scrolled(canvas);
        }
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
        ensure_line_visible(tab, t_char_to_line(tab, sel.head));
        const HWND canvas = active_canvas();
        const auto* rows = view_rows(canvas, tab);
        const std::size_t line = view_row_of_pos(rows, tab, sel.head);
        if (settings_.typewriter_mode) {
            tab.top_line = line > page / 2 ? (line - page / 2) : 0;
        } else if (line < tab.top_line) {
            tab.top_line = line;
        } else if (line >= tab.top_line + page) {
            tab.top_line = line - page + 1;
        }
        if (!settings_.word_wrap && canvas != nullptr) {
            RECT rc{};
            ::GetClientRect(canvas, &rc);
            const std::size_t page_cols = static_cast<std::size_t>(
                std::max(4, (static_cast<int>(rc.right) - text_origin_x(tab)) / char_w_));
            const std::size_t ln = t_char_to_line(tab, sel.head);
            const std::size_t cell = char_index_to_cell_col(
                tab.buffer.line_text(ln), sel.head - t_line_to_char(tab, ln));
            if (cell < tab.left_col) {
                tab.left_col = cell > 8 ? cell - 8 : 0;
            } else if (cell + 2 > tab.left_col + page_cols) {
                tab.left_col = cell + 10 - page_cols;
            }
        }
    }

    void invalidate_toolbar() noexcept {
        if (toolbar_hwnd_ != nullptr) {
            ::InvalidateRect(toolbar_hwnd_, nullptr, FALSE);
        }
    }

    bool toolbar_shown() const noexcept {
        return toolbar_hwnd_ != nullptr && settings_.toolbar_visible && !post_it_ && !full_screen_;
    }

    int toolbar_height() const noexcept {
        return toolbar_shown() ? dpi_scale(settings_.toolbar_large ? 46 : 38) : 0;
    }

    static constexpr int kToolbarChevron = 1000;

    int toolbar_chevron_w() const noexcept { return dpi_scale(settings_.toolbar_large ? 22 : 16); }

    /// Index of the first toolbar item that does not fit (the chevron shows it and the rest);
    /// -1 when every item fits.
    int toolbar_first_hidden() const noexcept {
        if (toolbar_hwnd_ == nullptr) {
            return -1;
        }
        RECT rc{};
        ::GetClientRect(toolbar_hwnd_, &rc);
        const int count = static_cast<int>(std::size(kToolbarItems));
        if (count == 0 || toolbar_item_rect(count - 1).right <= rc.right) {
            return -1;
        }
        const int limit = rc.right - toolbar_chevron_w() - dpi_scale(4);
        for (int i = 0; i < count; ++i) {
            if (toolbar_item_rect(i).right > limit) {
                return i;
            }
        }
        return -1;
    }

    /// » chevron: pops the hidden toolbar buttons up as a menu.
    void show_toolbar_overflow_menu() {
        const int first = toolbar_first_hidden();
        if (first < 0) {
            return;
        }
        HMENU m = ::CreatePopupMenu();
        bool last_sep = true;
        const int count = static_cast<int>(std::size(kToolbarItems));
        for (int i = first; i < count; ++i) {
            const auto& item = kToolbarItems[i];
            if (item.is_separator) {
                if (!last_sep) {
                    ::AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
                    last_sep = true;
                }
                continue;
            }
            const wchar_t* text = item.cmd == kCmdViewDark ? theme_tooltip_text() : item.tooltip;
            UINT flags = MF_STRING;
            if (!tabs_.empty() && !is_cmd_enabled(item.cmd)) {
                flags |= MF_GRAYED;
            }
            if (is_toolbar_item_active(item)) {
                flags |= MF_CHECKED;
            }
            ::AppendMenuW(m, flags, item.cmd, text);
            last_sep = false;
        }
        const RECT cr = toolbar_item_rect(kToolbarChevron);
        POINT pt{cr.right, cr.bottom};
        ::ClientToScreen(toolbar_hwnd_, &pt);
        const UINT id = static_cast<UINT>(::TrackPopupMenu(
            m, TPM_RIGHTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, hwnd_,
            nullptr));
        ::DestroyMenu(m);
        if (id != 0) {
            handle_command(id);
        }
    }

    RECT toolbar_item_rect(int target_idx) const noexcept {
        const bool large = settings_.toolbar_large;
        if (target_idx == kToolbarChevron) {
            RECT rc{};
            ::GetClientRect(toolbar_hwnd_, &rc);
            const int bh = dpi_scale(large ? 36 : 28);
            const int by = (dpi_scale(large ? 46 : 38) - bh) / 2;
            return RECT{rc.right - toolbar_chevron_w() - dpi_scale(2), by, rc.right - dpi_scale(2),
                        by + bh};
        }
        const int bar_h = dpi_scale(large ? 46 : 38);
        const int btn_w = dpi_scale(large ? 34 : 24);
        const int btn_h = dpi_scale(large ? 36 : 28);
        const int btn_y = (bar_h - btn_h) / 2;
        const int gap = dpi_scale(1);
        const int sep_w = dpi_scale(7);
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
        const int first_hidden = toolbar_first_hidden();
        const int count =
            first_hidden >= 0 ? first_hidden : static_cast<int>(std::size(kToolbarItems));
        const POINT pt{x, y};
        if (first_hidden >= 0) {
            const RECT cr = toolbar_item_rect(kToolbarChevron);
            if (::PtInRect(&cr, pt) != 0) {
                return kToolbarChevron;
            }
        }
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
        return settings_.dark_mode ? L"切換淺色主題" : L"切換深色主題";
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
        case kCmdMacroRecord:
            return macro_recording_;
        case kCmdViewSyncV:
            return sync_v_;
        case kCmdViewSyncH:
            return sync_h_;
        case kCmdViewShowAll:
        case kCmdViewShowIndent:
        case kCmdViewDocMap:
            return cmd_check_state(item.cmd) != 0;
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

        const int icon_sz = dpi_scale(settings_.toolbar_large ? 24 : 16);
        const std::optional<COLORREF> disabled_tint =
            dark ? RGB(0x5C, 0x63, 0x70) : RGB(0xB4, 0xBA, 0xC2);
        const int corner = std::max(4, dpi_scale(6));
        const int count = static_cast<int>(std::size(kToolbarItems));
        const int first_hidden = toolbar_first_hidden();
        if (first_hidden >= 0) {
            const RECT cr = toolbar_item_rect(kToolbarChevron);
            if (toolbar_hover_idx_ == kToolbarChevron) {
                GdiObjectGuard fill_brush(::CreateSolidBrush(hover_col));
                GdiObjectGuard edge_pen(::CreatePen(PS_SOLID, 1, hairline_col));
                HGDIOBJ old_b = ::SelectObject(mem_dc, fill_brush.get());
                HGDIOBJ old_p = ::SelectObject(mem_dc, edge_pen.get());
                ::RoundRect(mem_dc, cr.left, cr.top, cr.right, cr.bottom, corner, corner);
                ::SelectObject(mem_dc, old_p);
                ::SelectObject(mem_dc, old_b);
            }
            HGDIOBJ old_f = ::SelectObject(mem_dc, ui_font_ != nullptr
                                                       ? static_cast<HGDIOBJ>(ui_font_)
                                                       : ::GetStockObject(DEFAULT_GUI_FONT));
            ::SetBkMode(mem_dc, TRANSPARENT);
            ::SetTextColor(mem_dc, dark ? RGB(0xE6, 0xED, 0xF3) : RGB(0x30, 0x30, 0x30));
            RECT tr = cr;
            ::DrawTextW(mem_dc, L"»", 1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            ::SelectObject(mem_dc, old_f);
        }
        for (int i = 0; i < count; ++i) {
            const auto& item = kToolbarItems[i];
            const RECT item_rc = toolbar_item_rect(i);
            if (first_hidden >= 0 && i >= first_hidden) {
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

            const bool enabled = tabs_.empty() || is_cmd_enabled(item.cmd);
            const bool hovered = enabled && (toolbar_hover_idx_ == i);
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
            icon_registry_.draw(mem_dc, toolbar_icon_for_item(item), icon_rc,
                                enabled ? icon_tint : disabled_tint);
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
        if (tabs_.empty()) {
            return;
        }
        if (tab_hwnd_ != nullptr) {
            ::InvalidateRect(tab_hwnd_, nullptr, FALSE);
        }
        const auto& at = active_tab();
        const std::wstring win_title = (at.is_dirty() ? L"*" : L"") +
                                       (at.path.empty() ? at.tab_title() : at.path.wstring()) +
                                       L" - NotEdit";
        ::SetWindowTextW(hwnd_, win_title.c_str());
        if (diff_mode_) {
            recompute_diff();
        }
        if (side_mode_ == SideMode::Functions || side_mode_ == SideMode::DocList) {
            refresh_sidebar();
        }
        sync_menu_checks();
        update_status_bar();
        update_scrollbars();
        invalidate_toolbar();
        invalidate_canvases();
        ensure_active_tab_visible();
        refresh_doc_map();
    }

    void layout_children() {
        RECT rc{};
        ::GetClientRect(hwnd_, &rc);
        ::SendMessageW(status_hwnd_, WM_SIZE, 0, 0);
        update_status_bar_parts();
        update_status_bar();

        RECT sb_rc{};
        ::GetWindowRect(status_hwnd_, &sb_rc);
        const bool sb_on = !post_it_ && settings_.show_statusbar;
        ::ShowWindow(status_hwnd_, sb_on ? SW_SHOW : SW_HIDE);
        const int sb_h = sb_on ? (sb_rc.bottom - sb_rc.top) : 0;
        const int toolbar_h = toolbar_height();
        const int tab_h = post_it_ ? 0 : dpi_scale(30);
        const int inc_h = inc_bar_height();
        const int content_top = toolbar_h + tab_h;
        const int side_w = (side_mode_ != SideMode::None) ? dpi_scale(240) : 0;
        const int bot_h = show_bottom_panel_ ? dpi_scale(170) : 0;
        const int total_h = std::max(0, static_cast<int>(rc.bottom) - content_top - sb_h - inc_h);
        const int editor_h = std::max(0, total_h - bot_h);
        const int map_w = (settings_.show_doc_map && doc_map_.hwnd() != nullptr && !post_it_)
                              ? dpi_scale(110)
                              : 0;
        const int editor_w = std::max(0, static_cast<int>(rc.right) - side_w - map_w);
        if (doc_map_.hwnd() != nullptr) {
            ::ShowWindow(doc_map_.hwnd(), map_w > 0 ? SW_SHOW : SW_HIDE);
            if (map_w > 0) {
                ::MoveWindow(doc_map_.hwnd(), side_w + editor_w, content_top, map_w, editor_h,
                             TRUE);
            }
        }

        if (toolbar_hwnd_ != nullptr) {
            ::ShowWindow(toolbar_hwnd_, toolbar_h > 0 ? SW_SHOW : SW_HIDE);
            ::MoveWindow(toolbar_hwnd_, 0, 0, rc.right, toolbar_h, TRUE);
        }
        ::ShowWindow(tab_hwnd_, tab_h > 0 ? SW_SHOW : SW_HIDE);
        ::MoveWindow(tab_hwnd_, 0, toolbar_h, rc.right, tab_h, TRUE);
        ensure_active_tab_visible();
        if (inc_h > 0) {
            layout_incremental_bar(0, content_top + total_h, rc.right);
        }

        const int filter_h = (side_w > 0 && side_mode_ == SideMode::Functions) ? dpi_scale(26) : 0;
        if (func_filter_edit_ != nullptr) {
            ::ShowWindow(func_filter_edit_, filter_h > 0 ? SW_SHOW : SW_HIDE);
            if (filter_h > 0) {
                ::MoveWindow(func_filter_edit_, 0, content_top, side_w, filter_h, TRUE);
            }
        }
        if (side_w > 0) {
            ::ShowWindow(side_hwnd_, SW_SHOW);
            ::MoveWindow(side_hwnd_, 0, content_top + filter_h, side_w, total_h - filter_h, TRUE);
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

    /// 新文件預設 (Preferences): EOL, encoding and language of every new untitled document.
    void apply_new_document_defaults(DocumentTab& t) const {
        t.eol = settings_.new_doc_eol == 1   ? file_io::Eol::Lf
                : settings_.new_doc_eol == 2 ? file_io::Eol::Cr
                                             : file_io::Eol::Crlf;
        switch (settings_.new_doc_encoding) {
        case 1: t.encoding = file_io::Encoding::Utf8Bom; break;
        case 2: t.encoding = file_io::Encoding::Utf16Le; break;
        case 3: t.encoding = file_io::Encoding::Utf16Be; break;
        case 4: t.encoding = ansi_encoding().value_or(file_io::Encoding::Utf8); break;
        default: t.encoding = file_io::Encoding::Utf8; break;
        }
        if (!settings_.new_doc_language.empty() &&
            highlight::find_language(settings_.new_doc_language) != nullptr) {
            t.language = settings_.new_doc_language;
        }
    }

    /// Editor font face from Preferences; Consolas when the face is not installed.
    std::wstring editor_face() const {
        const std::wstring want = to_wide(settings_.font_name);
        if (want.empty()) {
            return L"Consolas";
        }
        LOGFONTW lf{};
        lf.lfCharSet = DEFAULT_CHARSET;
        std::wcsncpy(lf.lfFaceName, want.c_str(), LF_FACESIZE - 1);
        bool found = false;
        HDC dc = ::GetDC(nullptr);
        ::EnumFontFamiliesExW(
            dc, &lf,
            [](const LOGFONTW*, const TEXTMETRICW*, DWORD, LPARAM p) -> int {
                *reinterpret_cast<bool*>(p) = true;
                return 0;
            },
            reinterpret_cast<LPARAM>(&found), 0);
        ::ReleaseDC(nullptr, dc);
        return found ? want : std::wstring(L"Consolas");
    }

    /// Caret blink (0 = steady) and crash-recovery period (0 = off) from Preferences.
    void apply_timers() {
        if (settings_.caret_blink_ms > 0) {
            ::SetTimer(hwnd_, kTimerCaret, static_cast<UINT>(settings_.caret_blink_ms), nullptr);
        } else {
            // Keep the timer for the doc-map/function-list housekeeping but stop blinking.
            ::SetTimer(hwnd_, kTimerCaret, 500, nullptr);
        }
        if (settings_.backup_interval_seconds > 0) {
            ::SetTimer(hwnd_, kTimerRecovery,
                       static_cast<UINT>(settings_.backup_interval_seconds) * 1000U, nullptr);
        } else {
            ::KillTimer(hwnd_, kTimerRecovery);
        }
    }

    /// 最近開啟的檔案歷程 limit (Preferences), capped by the menu's command range.
    std::size_t recent_limit() const noexcept {
        return std::min<std::size_t>(static_cast<std::size_t>(std::max(0, settings_.recent_files_max)),
                                     kMaxRecentFiles);
    }

    void add_new_tab() {
        tabs_.emplace_back();
        tabs_.back().untitled_no = ++untitled_counter_;
        apply_new_document_defaults(tabs_.back());
        activate_tab(tabs_.size() - 1);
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
            tab.disk_time = query_disk_time(path);
            if (const DWORD attrs = ::GetFileAttributesW(path.c_str());
                attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_READONLY) != 0) {
                tab.read_only = true;
            }
            add_recent(path);
            tab.encoding = loaded.encoding;
            tab.eol = loaded.eol;
            tab.language = detect_language_for(path, loaded.text);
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

    /// "所有類型 (*.*)" then one entry per registry language with extensions.
    static std::wstring language_file_filter() {
        std::wstring f = L"所有類型 (*.*)";
        f.push_back(L'\0');
        f += L"*.*";
        f.push_back(L'\0');
        for (const auto& li : highlight::languages()) {
            if (li.extensions.empty() && li.file_names.empty()) {
                continue;
            }
            std::wstring pats;
            for (const auto e : li.extensions) {
                pats += (pats.empty() ? L"*." : L";*.") + to_wide(std::string(e));
            }
            for (const auto n : li.file_names) {
                pats += (pats.empty() ? L"" : L";") + to_wide(std::string(n));
            }
            const std::wstring name = li.id == "plain"
                                          ? std::wstring(L"純文字 (Normal text)")
                                          : to_wide(std::string(li.display_name));
            f += name + L" (" + pats + L")";
            f.push_back(L'\0');
            f += pats;
            f.push_back(L'\0');
        }
        f.push_back(L'\0');
        return f;
    }

    void cmd_file_open() {
        wchar_t file_buf[4096]{};
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = hwnd_;
        const std::wstring filter = language_file_filter();
        ofn.lpstrFilter = filter.c_str();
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
            tab.language = detect_language_for(target, tab.buffer.text());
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
        res.needle = arg->params.needle;
        try {
            const auto q = search::compile(arg->params.needle, arg->params.options);  // on-disk text: CRLF kept
            if (arg->params.do_replace) {
                res.is_replace = true;
                res.report = search::replace_in_files(
                    arg->params.root, q, arg->params.replacement, arg->params.use_regex,
                    arg->params.glob_filter, arg->params.recursive, kFifMaxFileBytes,
                    arg->params.include_hidden);
            } else {
                res.hits = search::find_in_files(arg->params.root, q, arg->params.glob_filter,
                                                 arg->params.recursive, kFifMaxFileBytes,
                                                 arg->params.include_hidden);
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
            report_find(to_wide("錯誤：" + res.error), dialogs::StatusKind::NotFound);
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
            report_find(L"在檔案中取代：已在 " + std::to_wstring(res.report.files_modified) +
                            L" 個檔案中取代 " + std::to_wstring(res.report.total_replacements) +
                            L" 個",
                        res.report.total_replacements > 0 ? dialogs::StatusKind::Success
                                                          : dialogs::StatusKind::NotFound);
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
            report_find(L"在檔案中尋找：找不到 \"" + to_wide(res.needle) + L"\"",
                        dialogs::StatusKind::NotFound);
            return;
        }
        fif_hit_tab_.assign(fif_hits_.size(), -1);
        fif_hit_len_.assign(fif_hits_.size(), 0);
        // Notepad++ layout: header, one row per file, indented `行 n: text` rows per hit.
        const auto add_row = [this](const std::wstring& row, LPARAM data) {
            const LRESULT at =
                ::SendMessageW(bottom_hwnd_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(row.c_str()));
            ::SendMessageW(bottom_hwnd_, LB_SETITEMDATA, static_cast<WPARAM>(at), data);
        };
        std::size_t files = 0;
        for (std::size_t i = 0; i < fif_hits_.size(); ++i) {
            if (i == 0 || fif_hits_[i].path != fif_hits_[i - 1].path) {
                ++files;
            }
        }
        add_row(L"搜尋 \"" + to_wide(res.needle) + L"\" (在 " + std::to_wstring(files) +
                    L" 個檔案中找到 " + std::to_wstring(fif_hits_.size()) + L" 個結果)",
                0);
        report_find(L"在檔案中尋找：在 " + std::to_wstring(files) + L" 個檔案中找到 " +
                        std::to_wstring(fif_hits_.size()) + L" 個結果",
                    dialogs::StatusKind::Success);
        for (std::size_t i = 0; i < fif_hits_.size(); ++i) {
            const auto& h = fif_hits_[i];
            if (i == 0 || h.path != fif_hits_[i - 1].path) {
                std::size_t n = 0;
                for (std::size_t j = i; j < fif_hits_.size() && fif_hits_[j].path == h.path; ++j) {
                    ++n;
                }
                add_row(L"  " + h.path.wstring() + L" (" + std::to_wstring(n) + L" 個結果)", 0);
            }
            add_row(L"    行 " + std::to_wstring(h.line) + L": " + to_wide(h.preview),
                    static_cast<LPARAM>(i + 1));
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

    /// Notepad++: a right-click outside the selection (or with none) moves the caret there.
    void move_caret_for_context_menu(HWND canvas, POINT screen_pt) {
        if (tabs_.empty()) {
            return;
        }
        auto& tab = active_tab();
        if (tab.hex_mode) {
            return;
        }
        POINT cp = screen_pt;
        ::ScreenToClient(canvas, &cp);
        RECT rc{};
        ::GetClientRect(canvas, &rc);
        if (::PtInRect(&rc, cp) == 0 || cp.x < text_origin_x(tab)) {
            return;  // margins keep their own behaviour
        }
        const std::size_t pos = hit_test_char_pos(canvas, tab, cp.x, cp.y);
        for (const Sel& s : tab.buffer.selections()) {
            if (!s.is_empty() && pos >= s.start() && pos <= s.end()) {
                return;
            }
        }
        tab.buffer.set_selections({Sel::caret(pos)});
        invalidate_canvases();
        update_status_bar();
    }

    void show_editor_context_menu(POINT screen_pt) {
        const auto& tab = active_tab();
        const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];

        HMENU m = ::CreatePopupMenu();
        spell_ctx_word_.clear();
        spell_ctx_suggestions_.clear();
        if (spell_check_enabled_ && !tab.hex_mode &&
            (tab.language == "plain" || tab.language == "markdown")) {
            const std::size_t line_idx = t_char_to_line(tab, sel.head);
            const std::size_t line_c0 = t_line_to_char(tab, line_idx);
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
                    menu_sep(m);
                    break;
                }
            }
        }
        // Notepad++ editor context menu
        menu_add(m, kCmdEditCut, L"剪下");
        menu_add(m, kCmdEditCopy, L"複製");
        menu_add(m, kCmdEditPaste, L"貼上");
        menu_add(m, kCmdEditDelete, L"刪除");
        menu_add(m, kCmdEditSelectAll, L"全選");
        menu_add(m, kCmdEditBeginEndSelect, L"開始/結束選取");
        menu_sep(m);
        append_style_menus(m);
        menu_sep(m);
        menu_add(m, kCmdEditUpper, L"轉為大寫");
        menu_add(m, kCmdEditLower, L"轉為小寫");
        menu_sep(m);
        menu_add(m, kCmdEditOpenFileAtCaret, L"開啟檔案");
        menu_add(m, kCmdEditSearchWeb, L"在網路上搜尋");
        menu_sep(m);
        menu_add(m, kCmdEditToggleComment, L"切換單行註解");
        menu_add(m, kCmdEditBlockComment, L"區塊註解");
        menu_add(m, kCmdEditBlockUncomment, L"取消區塊註解");
        menu_sep(m);
        menu_add(m, kCmdEditHideLines, L"隱藏行");
        menu_add(m, kCmdBookmarkToggle, L"切換書籤");
        menu_add(m, kCmdToolsWordCount, L"字數統計");
        track_popup(m, screen_pt);
    }

    void show_tab_context_menu(POINT screen_pt) {
        HMENU m = ::CreatePopupMenu();
        menu_add(m, kCmdFileCloseTab, L"關閉");
        menu_add(m, kCmdFileCloseOthers, L"關閉其他檔案");
        menu_add(m, kCmdFileCloseLeft, L"關閉左側全部檔案");
        menu_add(m, kCmdFileCloseRight, L"關閉右側全部檔案");
        menu_add(m, kCmdFileCloseUnchanged, L"關閉所有未變更的檔案");
        menu_add(m, kCmdFileSave, L"儲存");
        menu_add(m, kCmdFileSaveAs, L"另存新檔...");
        menu_add(m, kCmdFileRename, L"重新命名...");
        menu_add(m, kCmdFileRecycle, L"移至資源回收筒");
        menu_add(m, kCmdFileReload, L"重新載入");
        menu_add(m, kCmdFilePrint, L"列印...");
        menu_sep(m);
        menu_add(m, kCmdFileOpenFolder, L"在檔案總管中開啟所在資料夾");
        menu_add(m, kCmdFileOpenCmd, L"在命令提示字元開啟");
        menu_sep(m);
        menu_add(m, kCmdFileCopyPath, L"複製完整檔案路徑");
        menu_add(m, kCmdFileCopyName, L"複製檔案名稱");
        menu_add(m, kCmdFileCopyDir, L"複製目前目錄路徑");
        menu_sep(m);
        menu_add(m, kCmdEditToggleReadOnly, L"設為唯讀");
        menu_add(m, kCmdEditClearReadOnlyAttr, L"清除檔案的唯讀屬性");
        menu_sep(m);
        menu_add(m, kCmdViewMoveOther, L"移到另一個檢視");
        menu_add(m, kCmdViewCloneOther, L"複製到另一個檢視");
        track_popup(m, screen_pt);
    }

    // ================================================================ Find/Replace dialog host
    static std::vector<std::wstring> to_wide_list(const std::vector<std::string>& v) {
        std::vector<std::wstring> out;
        for (const auto& s : v) {
            out.push_back(to_wide(s));
        }
        return out;
    }
    static std::vector<std::string> to_utf8_list(const std::vector<std::wstring>& v) {
        std::vector<std::string> out;
        for (const auto& s : v) {
            out.push_back(to_utf8(s));
        }
        return out;
    }

    // Settings::find_options bit layout (-1 = defaults).
    static int pack_find_options(const dialogs::FindOptions& o) {
        int b = 0;
        b |= o.whole_word ? 1 : 0;
        b |= o.match_case ? 2 : 0;
        b |= o.wrap ? 4 : 0;
        b |= static_cast<int>(o.mode) << 3;  // bits 3-4
        b |= o.dot_matches_newline ? 32 : 0;
        b |= o.in_selection ? 64 : 0;
        b |= o.bookmark_line ? 128 : 0;
        b |= o.purge_first ? 256 : 0;
        b |= o.follow_current_doc ? 512 : 0;
        b |= o.recursive ? 1024 : 0;
        b |= o.include_hidden ? 2048 : 0;
        b |= o.backward ? 4096 : 0;
        return b;
    }
    static dialogs::FindOptions unpack_find_options(int b) {
        dialogs::FindOptions o;
        if (b < 0) {
            return o;
        }
        o.whole_word = (b & 1) != 0;
        o.match_case = (b & 2) != 0;
        o.wrap = (b & 4) != 0;
        o.mode = static_cast<dialogs::SearchMode>(std::clamp((b >> 3) & 3, 0, 2));
        o.dot_matches_newline = (b & 32) != 0;
        o.in_selection = (b & 64) != 0;
        o.bookmark_line = (b & 128) != 0;
        o.purge_first = (b & 256) != 0;
        o.follow_current_doc = (b & 512) != 0;
        o.recursive = (b & 1024) != 0;
        o.include_hidden = (b & 2048) != 0;
        o.backward = (b & 4096) != 0;
        return o;
    }

    /// Frame search state from dialog options (also used when the dialog is closed).
    void adopt_find_options(const dialogs::FindOptions& o) {
        find_match_case_ = o.match_case;
        find_whole_word_ = o.whole_word;
        find_wrap_ = o.wrap;
        use_regex_search_ = o.mode == dialogs::SearchMode::Regex;
        search_extended_ = o.mode == dialogs::SearchMode::Extended;
        search_dot_nl_ = o.dot_matches_newline;
    }

    void ensure_find_dialog() {
        if (find_dialog_created_) {
            return;
        }
        find_dialog_created_ = find_dialog_.create(hwnd_);
        find_dialog_.set_callback([this](const dialogs::FindRequest& r) { on_find_request(r); });
        find_dialog_.set_find_history(to_wide_list(settings_.find_history));
        find_dialog_.set_replace_history(to_wide_list(settings_.replace_history));
        find_dialog_.set_filter_history(to_wide_list(settings_.filter_history));
        find_dialog_.set_directory_history(to_wide_list(settings_.directory_history));
        find_dialog_.set_options(unpack_find_options(settings_.find_options));
        if (!settings_.filter_history.empty()) {
            find_dialog_.set_filters(to_wide(settings_.filter_history.front()));
        }
        find_dialog_.set_dark(chrome().is_dark);
    }

    /// Ctrl+F / Ctrl+H / Ctrl+Shift+F / 標記…: opens the tab pre-filled with the
    /// selection (single line) or the word under the caret.
    void open_find_dialog(dialogs::FindTab tab) {
        ensure_find_dialog();
        std::wstring initial;
        if (!tabs_.empty() && !active_tab().hex_mode) {
            const std::string s = selected_text_or_word(active_tab());
            if (!s.empty() && s.find('\n') == std::string::npos && s.size() < 1024) {
                initial = to_wide(s);
            }
        }
        if (find_dialog_.options().follow_current_doc || find_dialog_.directory().empty()) {
            std::filesystem::path dir = workspace_root_;
            if (!tabs_.empty() && !active_tab().path.empty()) {
                dir = active_tab().path.parent_path();
            }
            if (dir.empty()) {
                dir = std::filesystem::current_path();
            }
            find_dialog_.set_directory(dir.wstring());
        }
        find_dialog_.show(tab, initial);
    }

    /// Reports a search outcome: in the dialog while it is open, else in the status bar.
    void report_find(const std::wstring& text, dialogs::StatusKind kind) {
        if (find_dialog_created_ && find_dialog_.is_visible()) {
            find_dialog_.set_status(text, kind);
        } else if (!text.empty()) {
            status_message(text);
        }
        if (kind == dialogs::StatusKind::NotFound) {
            ::MessageBeep(MB_ICONWARNING);
        }
    }

    void persist_find_dialog_state() {
        if (!find_dialog_created_) {
            return;
        }
        settings_.find_history = to_utf8_list(find_dialog_.find_history());
        settings_.replace_history = to_utf8_list(find_dialog_.replace_history());
        settings_.filter_history = to_utf8_list(find_dialog_.filter_history());
        settings_.directory_history = to_utf8_list(find_dialog_.directory_history());
        settings_.find_options = pack_find_options(find_dialog_.options());
    }

    /// Copies the text of every mark (style 1, the one 標記全部 uses) to the clipboard.
    std::size_t copy_marked_text() {
        if (tabs_.empty()) {
            return 0;
        }
        const auto& tab = active_tab();
        auto& st = refresh_fold_cache(tab);
        const std::string& text = tab.buffer.text();
        std::string out;
        std::size_t n = 0;
        for (const auto& [a, b] : st.mark_ranges[0]) {
            const std::size_t b0 = utf8::char_to_byte(text, a);
            const std::size_t b1 = utf8::char_to_byte(text, b);
            out += text.substr(b0, b1 - b0);
            out += "\r\n";
            ++n;
        }
        if (n > 0) {
            set_clipboard_utf8(out);
        }
        return n;
    }

    std::size_t replace_all_open_documents(const std::string& needle, const std::string& rep,
                                           const search::SearchOptions& opts) {
        const auto q = compile_buffer_query(needle, opts);
        const std::string rep_x = effective_replacement(rep, opts);
        std::size_t total = 0;
        for (auto& t : tabs_) {
            if (t.hex_mode || t.read_only) {
                continue;
            }
            const auto res = search::replace_all_counted(q, t.buffer.text(), rep_x, opts.use_regex);
            if (res.replacements > 0) {
                replace_whole_text(t, res.text);
                total += res.replacements;
            }
        }
        sync_tabs_ui();
        return total;
    }

    void on_find_request(const dialogs::FindRequest& r) {
        using dialogs::FindAction;
        using dialogs::StatusKind;
        find_dialog_used_ = true;
        const std::wstring fw = r.find_what.substr(0, std::size(find_buf_) - 1);
        std::wcsncpy(find_buf_, fw.c_str(), std::size(find_buf_) - 1);
        find_buf_[fw.size()] = L'\0';
        const std::wstring rw = r.replace_with.substr(0, std::size(replace_buf_) - 1);
        std::wcsncpy(replace_buf_, rw.c_str(), std::size(replace_buf_) - 1);
        replace_buf_[rw.size()] = L'\0';
        dialogs::FindOptions o = find_dialog_.options();
        o.match_case = r.match_case;
        o.whole_word = r.whole_word;
        o.wrap = r.wrap;
        o.mode = r.mode;
        o.dot_matches_newline = r.dot_matches_newline;
        adopt_find_options(o);
        persist_find_dialog_state();

        const std::string needle = to_utf8(r.find_what);
        const std::wstring quoted = L"\"" + r.find_what + L"\"";
        if (needle.empty() && r.action != FindAction::ClearMarks &&
            r.action != FindAction::CopyMarked) {
            report_find(L"請輸入要尋找的文字", StatusKind::Info);
            return;
        }
        if (tabs_.empty()) {
            return;
        }
        const auto opts = current_search_options();
        try {
            switch (r.action) {
            case FindAction::FindNext:
                run_find_next(!r.backward);
                return;
            case FindAction::Count: {
                std::size_t n = 0;
                auto& tab = active_tab();
                const Sel s = tab.buffer.selections()[tab.buffer.primary_selection()];
                if (r.in_selection && !s.is_empty() && !tab.hex_mode) {
                    const auto q = compile_buffer_query(needle, opts);
                    const std::string& text = tab.buffer.text();
                    n = search::count_matches_in_range(q, text, utf8::char_to_byte(text, s.start()),
                                                       utf8::char_to_byte(text, s.end()));
                } else {
                    n = count_in_document(needle, opts);
                }
                report_find(L"計數：" + std::to_wstring(n) + L" 個相符",
                            n > 0 ? StatusKind::Success : StatusKind::NotFound);
                return;
            }
            case FindAction::FindAllCurrent:
            case FindAction::FindAllOpenDocs: {
                const std::size_t n = find_all_in_documents(
                    needle, opts, r.action == FindAction::FindAllOpenDocs);
                report_find(n > 0 ? L"全部尋找：找到 " + std::to_wstring(n) + L" 個相符"
                                  : L"全部尋找：找不到 " + quoted,
                            n > 0 ? StatusKind::Success : StatusKind::NotFound);
                return;
            }
            case FindAction::Replace:
                run_replace(false);
                return;
            case FindAction::ReplaceAll: {
                if (active_tab().read_only) {
                    report_find(L"全部取代：文件為唯讀", StatusKind::NotFound);
                    return;
                }
                std::size_t n = 0;
                if (r.in_selection) {
                    n = replace_in_selection(needle, to_utf8(r.replace_with), opts);
                } else {
                    auto& tab = active_tab();
                    const auto q = compile_buffer_query(needle, opts);
                    const auto res = search::replace_all_counted(
                        q, tab.buffer.text(), effective_replacement(to_utf8(r.replace_with), opts),
                        opts.use_regex);
                    n = res.replacements;
                    if (n > 0) {
                        replace_whole_text(tab, res.text);
                        sync_tabs_ui();
                    }
                }
                report_find(L"全部取代：已取代 " + std::to_wstring(n) + L" 個",
                            n > 0 ? StatusKind::Success : StatusKind::NotFound);
                return;
            }
            case FindAction::ReplaceAllOpenDocs: {
                const std::size_t n =
                    replace_all_open_documents(needle, to_utf8(r.replace_with), opts);
                report_find(L"在所有開啟的文件中全部取代：已取代 " + std::to_wstring(n) + L" 個",
                            n > 0 ? StatusKind::Success : StatusKind::NotFound);
                return;
            }
            case FindAction::FindInFiles:
            case FindAction::ReplaceInFiles: {
                const bool replace = r.action == FindAction::ReplaceInFiles;
                const std::filesystem::path root(r.directory);
                std::error_code ec;
                if (r.directory.empty() || !std::filesystem::is_directory(root, ec)) {
                    report_find(L"在檔案中尋找：資料夾不存在", StatusKind::NotFound);
                    return;
                }
                if (replace) {
                    const std::wstring q2 = L"確定要在「" + r.directory + L"」的所有檔案中取代 " +
                                            quoted + L" 嗎？\n（會為修改的檔案建立 .bak 備份）";
                    if (::MessageBoxW(find_dialog_.hwnd(), q2.c_str(), L"在檔案中取代",
                                      MB_ICONQUESTION | MB_OKCANCEL) != IDOK) {
                        return;
                    }
                }
                FifParams p;
                p.needle = needle;
                p.replacement = effective_replacement(to_utf8(r.replace_with), opts, false);
                p.root = root;
                p.glob_filter = to_utf8(r.filters);
                p.use_regex = opts.use_regex;
                p.do_replace = replace;
                p.recursive = r.recursive;
                p.include_hidden = r.include_hidden;
                p.options = opts;
                start_fif_async(p);
                report_find(replace ? L"在檔案中取代：執行中…" : L"在檔案中尋找：搜尋中…",
                            StatusKind::Info);
                return;
            }
            case FindAction::MarkAll: {
                if (r.purge_first) {
                    clear_marks(1);
                }
                const std::size_t n = mark_all_matches(needle, opts, r.bookmark_line);
                report_find(n > 0 ? L"標記：已標記 " + std::to_wstring(n) + L" 個相符"
                                  : L"標記：找不到 " + quoted,
                            n > 0 ? StatusKind::Success : StatusKind::NotFound);
                return;
            }
            case FindAction::ClearMarks:
                clear_marks(1);
                report_find(L"已清除全部標記", StatusKind::Info);
                return;
            case FindAction::CopyMarked: {
                const std::size_t n = copy_marked_text();
                report_find(n > 0 ? L"已複製 " + std::to_wstring(n) + L" 個標記的文字"
                                  : L"沒有標記的文字",
                            n > 0 ? StatusKind::Success : StatusKind::NotFound);
                return;
            }
            }
        } catch (const std::exception& e) {
            report_find(L"規則運算式錯誤：" + to_wide(e.what()), StatusKind::NotFound);
        }
    }

    // ================================================================ frame (pass 1)

    std::filesystem::path settings_path() const {
        return recovery::default_config_dir() / "settings.json";
    }

    void save_settings_now() noexcept {
        persist_find_dialog_state();
        try {
            store_view_options_to_settings();
            std::error_code ec;
            std::filesystem::create_directories(recovery::default_config_dir(), ec);
            settings_.save(settings_path());
        } catch (...) {
        }
    }

    static std::string path_utf8(const std::filesystem::path& p) { return to_utf8(p.wstring()); }

    static std::optional<std::filesystem::file_time_type>
    query_disk_time(const std::filesystem::path& p) {
        std::error_code ec;
        const auto t = std::filesystem::last_write_time(p, ec);
        if (ec) {
            return std::nullopt;
        }
        return t;
    }

    std::size_t active_index() const noexcept { return tab_index_for_pane(active_pane_); }

    void activate_tab(std::size_t i) {
        if (i >= tabs_.size()) {
            return;
        }
        if (split_view_ && active_pane_ == 1) {
            right_tab_idx_ = i;
        } else {
            active_idx_ = i;
        }
    }

    void add_recent(const std::filesystem::path& p) {
        if (p.empty()) {
            return;
        }
        const std::string s = path_utf8(p);
        auto& rf = settings_.recent_files;
        rf.erase(std::remove(rf.begin(), rf.end(), s), rf.end());
        rf.insert(rf.begin(), s);
        if (rf.size() > recent_limit()) {
            rf.resize(recent_limit());
        }
        rebuild_recent_menu();
    }

    void fix_indices_after_erase(std::size_t erased) {
        auto fix = [&](std::size_t& idx) {
            if (idx > erased) {
                --idx;
            }
            if (idx >= tabs_.size()) {
                idx = tabs_.empty() ? 0 : tabs_.size() - 1;
            }
        };
        fix(active_idx_);
        fix(right_tab_idx_);
        if (tabs_.size() < 2) {
            diff_mode_ = false;
        }
    }

    /// Saves tab `i` (Save As when requested or untitled). Returns false on cancel/failure.
    bool save_tab_at(std::size_t i, bool save_as) {
        if (i >= tabs_.size()) {
            return false;
        }
        auto& tab = tabs_[i];
        std::filesystem::path target = tab.path;
        if (save_as || target.empty()) {
            wchar_t file_buf[4096]{};
            const std::wstring init = target.empty() ? tab.tab_title() : target.wstring();
            std::wcsncpy(file_buf, init.c_str(), std::size(file_buf) - 1);
            OPENFILENAMEW ofn{};
            ofn.lStructSize = sizeof(ofn);
            ofn.hwndOwner = hwnd_;
            ofn.lpstrFilter = L"所有檔案 (*.*)\0*.*\0文字檔 (*.txt)\0*.txt\0";
            ofn.lpstrFile = file_buf;
            ofn.nMaxFile = static_cast<DWORD>(std::size(file_buf));
            ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
            if (::GetSaveFileNameW(&ofn) == 0) {
                return false;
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
            const bool renamed = tab.path != target;
            tab.path = target;
            if (renamed) {
                tab.language = detect_language_for(target, tab.buffer.text());
            }
            tab.disk_time = query_disk_time(target);
            add_recent(target);
            sync_tabs_ui();
            return true;
        } catch (const std::exception& e) {
            ::MessageBoxW(hwnd_, to_wide(e.what()).c_str(), L"儲存失敗", MB_ICONERROR | MB_OK);
            return false;
        }
    }

    /// Closes tab `i`, asking 儲存/不儲存/取消 when it is modified. False when cancelled.
    bool close_tab_at(std::size_t i, bool prompt) {
        if (i >= tabs_.size()) {
            return false;
        }
        if (prompt && tabs_[i].is_dirty()) {
            activate_tab(i);
            sync_tabs_ui();
            const int r = ask_save_changes(
                hwnd_, tabs_[i].path.empty() ? tabs_[i].tab_title() : tabs_[i].path.wstring());
            if (r == IDCANCEL) {
                return false;
            }
            if (r == IDYES && !save_tab_at(i, false)) {
                return false;
            }
        }
        if (!tabs_[i].path.empty()) {
            closed_paths_.push_back(tabs_[i].path);
            add_recent(tabs_[i].path);
        }
        if (tabs_.size() == 1) {
            tabs_[0] = DocumentTab{};
            tabs_[0].untitled_no = ++untitled_counter_;
            apply_new_document_defaults(tabs_[0]);
            active_idx_ = 0;
            right_tab_idx_ = 0;
            diff_mode_ = false;
        } else {
            tabs_.erase(tabs_.begin() + static_cast<std::ptrdiff_t>(i));
            fix_indices_after_erase(i);
        }
        return true;
    }

    /// Closes every tab whose index satisfies `pred` (highest index first).
    template <typename Pred> bool close_tabs_where(Pred pred) {
        for (std::size_t k = tabs_.size(); k-- > 0;) {
            if (k < tabs_.size() && pred(k)) {
                if (!close_tab_at(k, true)) {
                    sync_tabs_ui();
                    return false;
                }
            }
        }
        sync_tabs_ui();
        return true;
    }

    bool close_others_than(std::size_t keep) {
        // Close right side first so `keep` index stays valid, then left side.
        for (std::size_t k = tabs_.size(); k-- > keep + 1;) {
            if (!close_tab_at(k, true)) {
                sync_tabs_ui();
                return false;
            }
        }
        for (std::size_t k = keep; k-- > 0;) {
            if (!close_tab_at(k, true)) {
                sync_tabs_ui();
                return false;
            }
        }
        activate_tab(0);
        sync_tabs_ui();
        return true;
    }

    /// Asks for each modified document before exit. False when the user cancels.
    bool confirm_close_all_dirty() {
        for (std::size_t i = 0; i < tabs_.size(); ++i) {
            if (!tabs_[i].is_dirty()) {
                continue;
            }
            activate_tab(i);
            sync_tabs_ui();
            const int r = ask_save_changes(
                hwnd_, tabs_[i].path.empty() ? tabs_[i].tab_title() : tabs_[i].path.wstring());
            if (r == IDCANCEL) {
                return false;
            }
            if (r == IDYES && !save_tab_at(i, false)) {
                return false;
            }
        }
        return true;
    }

    void reload_tab(std::size_t i, bool ask) {
        if (i >= tabs_.size() || tabs_[i].path.empty()) {
            return;
        }
        auto& tab = tabs_[i];
        if (ask && tab.is_dirty()) {
            const std::wstring msg =
                L"確定要重新載入 \"" + tab.path.wstring() + L"\" 並放棄所做的變更嗎？";
            if (::MessageBoxW(hwnd_, msg.c_str(), L"重新載入", MB_YESNO | MB_ICONQUESTION) !=
                IDYES) {
                return;
            }
        }
        try {
            const auto loaded = file_io::load_document(tab.path);
            const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
            tab.encoding = loaded.encoding;
            tab.eol = loaded.eol;
            if (loaded.is_binary) {
                tab.hex_mode = true;
                tab.hex_buf = HexBuf::map_file(tab.path);
                tab.hex_modified = false;
            } else {
                tab.hex_mode = false;
                tab.hex_buf.reset();
                tab.buffer = TextBuffer(loaded.text);
                tab.buffer.mark_saved();
                tab.buffer.set_selections(
                    {Sel::caret(std::min(sel.head, t_char_length(tab)))});
                tab.top_line = std::min(tab.top_line, tab.buffer.line_count() - 1);
            }
            tab.disk_time = query_disk_time(tab.path);
            sync_tabs_ui();
        } catch (const std::exception& e) {
            ::MessageBoxW(hwnd_, to_wide(e.what()).c_str(), L"重新載入失敗",
                          MB_ICONERROR | MB_OK);
        }
    }

    /// Notepad++-style detection of files changed or deleted by other programs.
    void check_disk_changes() {
        if (checking_disk_) {
            return;
        }
        checking_disk_ = true;
        for (std::size_t i = 0; i < tabs_.size(); ++i) {
            auto& tab = tabs_[i];
            if (tab.path.empty() || !tab.disk_time.has_value()) {
                continue;
            }
            std::error_code ec;
            if (!std::filesystem::exists(tab.path, ec)) {
                activate_tab(i);
                sync_tabs_ui();
                const std::wstring msg = L"檔案 \"" + tab.path.wstring() +
                                         L"\" 已不存在。\n是否要將此檔案保留在編輯器中？";
                const int r = ::MessageBoxW(hwnd_, msg.c_str(), L"保留不存在的檔案",
                                            MB_YESNO | MB_ICONWARNING);
                if (r == IDYES) {
                    tabs_[i].disk_time.reset();
                } else {
                    close_tab_at(i, false);
                    sync_tabs_ui();
                    --i;
                }
                continue;
            }
            const auto now = query_disk_time(tab.path);
            if (now.has_value() && *now != *tab.disk_time) {
                activate_tab(i);
                sync_tabs_ui();
                std::wstring msg = L"\"" + tab.path.wstring() + L"\"\n\n此檔案已被其他程式修改。\n是否要重新載入？";
                if (tab.is_dirty()) {
                    msg += L"\n(重新載入將放棄目前未儲存的變更)";
                }
                const int r =
                    ::MessageBoxW(hwnd_, msg.c_str(), L"重新載入", MB_YESNO | MB_ICONQUESTION);
                if (r == IDYES) {
                    reload_tab(i, false);
                } else {
                    tabs_[i].disk_time = now;
                }
            }
        }
        checking_disk_ = false;
    }

    void cmd_rename() {
        auto& tab = active_tab();
        if (tab.path.empty()) {
            save_tab_at(active_index(), true);
            return;
        }
        wchar_t file_buf[4096]{};
        std::wcsncpy(file_buf, tab.path.wstring().c_str(), std::size(file_buf) - 1);
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = hwnd_;
        ofn.lpstrTitle = L"重新命名";
        ofn.lpstrFilter = L"所有檔案 (*.*)\0*.*\0";
        ofn.lpstrFile = file_buf;
        ofn.nMaxFile = static_cast<DWORD>(std::size(file_buf));
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
        if (::GetSaveFileNameW(&ofn) == 0) {
            return;
        }
        const std::filesystem::path target(file_buf);
        if (target == tab.path) {
            return;
        }
        if (::MoveFileExW(tab.path.c_str(), target.c_str(), MOVEFILE_COPY_ALLOWED) == 0) {
            ::MessageBoxW(hwnd_, L"無法重新命名檔案。", L"重新命名", MB_ICONERROR | MB_OK);
            return;
        }
        tab.path = target;
        tab.language = detect_language_for(target, tab.buffer.text());
        tab.disk_time = query_disk_time(target);
        add_recent(target);
        sync_tabs_ui();
    }

    void cmd_recycle() {
        const std::size_t i = active_index();
        const auto path = tabs_[i].path;
        if (path.empty()) {
            return;
        }
        const std::wstring q = L"確定要將 \"" + path.wstring() + L"\" 移至資源回收筒嗎？";
        if (::MessageBoxW(hwnd_, q.c_str(), L"移至資源回收筒", MB_YESNO | MB_ICONQUESTION) !=
            IDYES) {
            return;
        }
        std::wstring from = path.wstring();
        from.push_back(L'\0'); // double-null terminated
        SHFILEOPSTRUCTW op{};
        op.hwnd = hwnd_;
        op.wFunc = FO_DELETE;
        op.pFrom = from.c_str();
        op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT;
        if (::SHFileOperationW(&op) != 0 || op.fAnyOperationsAborted != FALSE) {
            ::MessageBoxW(hwnd_, L"無法移至資源回收筒。", L"移至資源回收筒",
                          MB_ICONERROR | MB_OK);
            return;
        }
        close_tab_at(i, false);
        sync_tabs_ui();
    }

    void open_in_explorer(const std::filesystem::path& p) {
        if (p.empty()) {
            return;
        }
        const std::wstring arg = L"/select,\"" + p.wstring() + L"\"";
        ::ShellExecuteW(hwnd_, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOWNORMAL);
    }

    void open_cmd_at(const std::filesystem::path& p) {
        if (p.empty()) {
            return;
        }
        const std::wstring dir = p.parent_path().wstring();
        ::ShellExecuteW(hwnd_, L"open", L"cmd.exe", nullptr, dir.c_str(), SW_SHOWNORMAL);
    }

    void print_active_tab() {
        const auto& tab = active_tab();
        if (tab.hex_mode) {
            ::MessageBoxW(hwnd_, L"十六進位模式不支援列印，請先切回文字模式。", L"列印",
                          MB_ICONINFORMATION | MB_OK);
            return;
        }
        PRINTDLGW pd{};
        pd.lStructSize = sizeof(pd);
        pd.hwndOwner = hwnd_;
        pd.Flags = PD_RETURNDC | PD_NOSELECTION | PD_NOPAGENUMS | PD_USEDEVMODECOPIESANDCOLLATE;
        if (::PrintDlgW(&pd) == 0 || pd.hDC == nullptr) {
            return;
        }
        HDC dc = pd.hDC;
        const int dpi_x = ::GetDeviceCaps(dc, LOGPIXELSX);
        const int dpi_y = ::GetDeviceCaps(dc, LOGPIXELSY);
        const int page_w = ::GetDeviceCaps(dc, HORZRES);
        const int page_h = ::GetDeviceCaps(dc, VERTRES);
        const int margin_x = dpi_x / 2;
        const int margin_y = dpi_y / 2;
        HFONT font = ::CreateFontW(-::MulDiv(10, dpi_y, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE,
                                   FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                   DEFAULT_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
        HGDIOBJ old_font = ::SelectObject(dc, font);
        TEXTMETRICW tm{};
        ::GetTextMetricsW(dc, &tm);
        const int lh = static_cast<int>(tm.tmHeight + tm.tmExternalLeading);
        const int usable_w = std::max(lh, page_w - 2 * margin_x);
        const int footer_y = page_h - margin_y + lh / 2;
        const int bottom = page_h - margin_y - lh;

        const std::wstring title = tab.path.empty() ? tab.tab_title() : tab.path.wstring();
        DOCINFOW di{};
        di.cbSize = sizeof(di);
        di.lpszDocName = title.c_str();
        if (::StartDocW(dc, &di) > 0) {
            int page = 1;
            int y = margin_y;
            ::StartPage(dc);
            auto footer = [&]() {
                const std::wstring f = title + L"    第 " + std::to_wstring(page) + L" 頁";
                ::TextOutW(dc, margin_x, footer_y, f.c_str(), static_cast<int>(f.size()));
            };
            const std::size_t tab_w = std::max<std::size_t>(1, settings_.tab_width);
            for (std::size_t ln = 0; ln < tab.buffer.line_count(); ++ln) {
                std::wstring raw = to_wide(tab.buffer.line_text(ln));
                std::wstring line;
                for (const wchar_t ch : raw) {
                    if (ch == L'\t') {
                        line.append(tab_w - (line.size() % tab_w), L' ');
                    } else if (ch != L'\r' && ch != L'\n') {
                        line.push_back(ch);
                    }
                }
                std::size_t off = 0;
                do {
                    if (y > bottom) {
                        footer();
                        ::EndPage(dc);
                        ++page;
                        ::StartPage(dc);
                        ::SelectObject(dc, font);
                        y = margin_y;
                    }
                    int fit = 0;
                    SIZE sz{};
                    const int remain = static_cast<int>(line.size() - off);
                    if (remain > 0) {
                        ::GetTextExtentExPointW(dc, line.c_str() + off, remain, usable_w, &fit,
                                                nullptr, &sz);
                        fit = std::clamp(fit, 1, remain);
                        ::TextOutW(dc, margin_x, y, line.c_str() + off, fit);
                    }
                    off += static_cast<std::size_t>(std::max(fit, 0));
                    y += lh;
                } while (off < line.size());
            }
            footer();
            ::EndPage(dc);
            ::EndDoc(dc);
        }
        ::SelectObject(dc, old_font);
        ::DeleteObject(font);
        ::DeleteDC(dc);
        if (pd.hDevMode != nullptr) {
            ::GlobalFree(pd.hDevMode);
        }
        if (pd.hDevNames != nullptr) {
            ::GlobalFree(pd.hDevNames);
        }
    }

    void reinterpret_encoding(file_io::Encoding enc) {
        auto& tab = active_tab();
        if (tab.path.empty() || tab.hex_mode) {
            return;
        }
        if (tab.is_dirty()) {
            if (::MessageBoxW(hwnd_, L"以其他編碼重新解讀會放棄未儲存的變更，是否繼續？",
                              L"編碼", MB_YESNO | MB_ICONQUESTION) != IDYES) {
                return;
            }
        }
        try {
            std::ifstream ifs(tab.path, std::ios::binary);
            const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(ifs)),
                                                  std::istreambuf_iterator<char>());
            const std::string decoded = file_io::decode_bytes(bytes, enc);
            tab.eol = file_io::detect_eol(decoded);
            tab.buffer = TextBuffer(file_io::convert_eol(decoded, file_io::Eol::Lf));
            tab.buffer.mark_saved();
            tab.encoding = enc;
            tab.top_line = 0;
            sync_tabs_ui();
        } catch (const std::exception& e) {
            ::MessageBoxW(hwnd_, to_wide(e.what()).c_str(), L"編碼", MB_ICONERROR | MB_OK);
        }
    }

    /// mode 0 name, 1 path, 2 type (extension), 3 size; `ascending` false reverses.
    void sort_tabs(int mode, bool ascending = true) {
        if (tabs_.size() < 2) {
            return;
        }
        std::vector<std::size_t> order(tabs_.size());
        for (std::size_t i = 0; i < order.size(); ++i) {
            order[i] = i;
        }
        auto key = [&](std::size_t i) -> std::wstring {
            const auto& t = tabs_[i];
            if (mode == 0) {
                return t.tab_title();
            }
            if (mode == 1) {
                return t.path.empty() ? t.tab_title() : t.path.wstring();
            }
            if (mode == 3) {
                wchar_t buf[32]{};
                ::swprintf(buf, 32, L"%020llu",
                           static_cast<unsigned long long>(t.buffer.text().size()));
                return buf;
            }
            return t.path.extension().wstring() + L"\x01" + t.tab_title();
        };
        std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
            const int c = ::lstrcmpiW(key(a).c_str(), key(b).c_str());
            return ascending ? c < 0 : c > 0;
        });
        std::vector<DocumentTab> sorted;
        sorted.reserve(tabs_.size());
        std::vector<std::size_t> new_pos(tabs_.size());
        for (std::size_t k = 0; k < order.size(); ++k) {
            new_pos[order[k]] = k;
            sorted.push_back(std::move(tabs_[order[k]]));
        }
        tabs_ = std::move(sorted);
        active_idx_ = new_pos[active_idx_];
        right_tab_idx_ = new_pos[std::min(right_tab_idx_, new_pos.size() - 1)];
        sync_tabs_ui();
    }

    void move_tab(std::size_t from, std::size_t to) {
        if (from == to || from >= tabs_.size() || to >= tabs_.size()) {
            return;
        }
        DocumentTab t = std::move(tabs_[from]);
        tabs_.erase(tabs_.begin() + static_cast<std::ptrdiff_t>(from));
        tabs_.insert(tabs_.begin() + static_cast<std::ptrdiff_t>(to), std::move(t));
        auto remap = [&](std::size_t& idx) {
            if (idx == from) {
                idx = to;
            } else if (from < to && idx > from && idx <= to) {
                --idx;
            } else if (from > to && idx >= to && idx < from) {
                ++idx;
            }
        };
        remap(active_idx_);
        remap(right_tab_idx_);
        sync_tabs_ui();
    }

    void toggle_full_screen() {
        if (post_it_) {
            toggle_post_it();
        }
        if (!full_screen_) {
            saved_placement_.length = sizeof(saved_placement_);
            ::GetWindowPlacement(hwnd_, &saved_placement_);
            saved_style_ = ::GetWindowLongPtrW(hwnd_, GWL_STYLE);
            MONITORINFO mi{};
            mi.cbSize = sizeof(mi);
            ::GetMonitorInfoW(::MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi);
            full_screen_ = true;
            ::SetMenu(hwnd_, nullptr);
            ::SetWindowLongPtrW(hwnd_, GWL_STYLE, saved_style_ & ~static_cast<LONG_PTR>(WS_OVERLAPPEDWINDOW));
            ::SetWindowPos(hwnd_, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
                           mi.rcMonitor.right - mi.rcMonitor.left,
                           mi.rcMonitor.bottom - mi.rcMonitor.top,
                           SWP_FRAMECHANGED | SWP_NOOWNERZORDER);
        } else {
            full_screen_ = false;
            ::SetWindowLongPtrW(hwnd_, GWL_STYLE, saved_style_);
            ::SetMenu(hwnd_, menu_bar_);
            ::SetWindowPlacement(hwnd_, &saved_placement_);
            ::SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0,
                           SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
        }
        layout_children();
    }

    void toggle_post_it() {
        if (full_screen_) {
            toggle_full_screen();
        }
        if (!post_it_) {
            saved_style_ = ::GetWindowLongPtrW(hwnd_, GWL_STYLE);
            post_it_ = true;
            ::SetMenu(hwnd_, nullptr);
            ::SetWindowLongPtrW(hwnd_, GWL_STYLE, saved_style_ & ~static_cast<LONG_PTR>(WS_CAPTION));
        } else {
            post_it_ = false;
            ::SetWindowLongPtrW(hwnd_, GWL_STYLE, saved_style_);
            ::SetMenu(hwnd_, menu_bar_);
        }
        ::SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0,
                       SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
        layout_children();
    }

    void apply_always_on_top() {
        ::SetWindowPos(hwnd_, settings_.always_on_top ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                       SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }

    /// Keeps both panes scrolled together when 同步垂直/水平捲動 is on.
    void apply_scroll_sync() {
        if (!split_view_ || (!sync_v_ && !sync_h_) || tabs_.empty()) {
            return;
        }
        const std::size_t ia = tab_index_for_pane(0);
        const std::size_t ib = tab_index_for_pane(1);
        if (ia == ib) {
            return;
        }
        auto& a = tabs_[ia];
        auto& b = tabs_[ib];
        bool changed = false;
        auto sync_axis = [&](std::size_t& va, std::size_t& vb, std::size_t* last, std::size_t max_b,
                             std::size_t max_a) {
            const bool a_moved = va != last[0];
            const bool b_moved = vb != last[1];
            if (a_moved && !b_moved) {
                const long long d = static_cast<long long>(va) - static_cast<long long>(last[0]);
                vb = static_cast<std::size_t>(
                    std::clamp(static_cast<long long>(vb) + d, 0LL, static_cast<long long>(max_b)));
                changed = true;
            } else if (b_moved && !a_moved) {
                const long long d = static_cast<long long>(vb) - static_cast<long long>(last[1]);
                va = static_cast<std::size_t>(
                    std::clamp(static_cast<long long>(va) + d, 0LL, static_cast<long long>(max_a)));
                changed = true;
            }
            last[0] = va;
            last[1] = vb;
        };
        if (sync_v_) {
            sync_axis(a.top_line, b.top_line, sync_last_top_, b.buffer.line_count() - 1,
                      a.buffer.line_count() - 1);
        }
        if (sync_h_) {
            sync_axis(a.left_col, b.left_col, sync_last_left_, 100000, 100000);
        }
        if (changed) {
            update_scrollbars();
            ::InvalidateRect(canvas_left_, nullptr, FALSE);
            ::InvalidateRect(canvas_right_, nullptr, FALSE);
        }
    }

    void reset_scroll_sync_baseline() {
        if (tabs_.empty()) {
            return;
        }
        for (int p = 0; p < 2; ++p) {
            const auto& t = tabs_[tab_index_for_pane(p)];
            sync_last_top_[p] = t.top_line;
            sync_last_left_[p] = t.left_col;
        }
    }

    std::string selected_text_utf8() {
        auto& tab = active_tab();
        const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
        if (sel.is_empty() || tab.hex_mode) {
            return {};
        }
        const std::size_t b0 = utf8::char_to_byte(tab.buffer.text(), sel.start());
        const std::size_t b1 = utf8::char_to_byte(tab.buffer.text(), sel.end());
        return std::string(std::string_view{tab.buffer.text()}.substr(b0, b1 - b0));
    }

    /// Word (or, with `path_chars`, path-like token) around the caret.
    std::string token_at_caret(bool path_chars) {
        auto& tab = active_tab();
        if (tab.hex_mode) {
            return {};
        }
        const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
        const std::size_t line = t_char_to_line(tab, sel.head);
        const std::string_view lt = tab.buffer.line_text(line);
        const std::size_t col_b = utf8::char_to_byte(lt, sel.head - t_line_to_char(tab, line));
        auto is_tok = [&](unsigned char c) {
            if (c >= 0x80U || std::isalnum(c) != 0 || c == '_') {
                return true;
            }
            return path_chars && std::strchr(":\\/.-~$%+@#=", static_cast<int>(c)) != nullptr;
        };
        std::size_t b = std::min(col_b, lt.size());
        std::size_t e = b;
        while (b > 0 && is_tok(static_cast<unsigned char>(lt[b - 1]))) {
            --b;
        }
        while (e < lt.size() && is_tok(static_cast<unsigned char>(lt[e]))) {
            ++e;
        }
        return std::string(lt.substr(b, e - b));
    }

    void insert_text_at_caret(const std::string& utf8_text) {
        auto& tab = active_tab();
        if (tab.hex_mode || tab.read_only) {
            return;
        }
        tab.buffer.insert_at_selections(utf8_text);
        ensure_caret_visible();
        sync_tabs_ui();
    }

    void insert_date_time(bool long_fmt) {
        SYSTEMTIME st{};
        ::GetLocalTime(&st);
        wchar_t date[128]{};
        wchar_t time[64]{};
        ::GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, long_fmt ? DATE_LONGDATE : DATE_SHORTDATE, &st,
                          nullptr, date, 128, nullptr);
        ::GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, long_fmt ? 0 : TIME_NOSECONDS, &st, nullptr,
                          time, 64);
        insert_text_at_caret(to_utf8(std::wstring(time) + L" " + date));
    }

    void select_between_brackets() {
        auto& tab = active_tab();
        if (tab.hex_mode) {
            return;
        }
        const std::string& text = tab.buffer.text();
        const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
        std::size_t b = utf8::char_to_byte(text, sel.start());
        int depth[3] = {0, 0, 0};
        while (b > 0) {
            --b;
            const char c = text[b];
            const char* closers = ")]}";
            const char* openers = "([{";
            for (int k = 0; k < 3; ++k) {
                if (c == closers[k]) {
                    ++depth[k];
                } else if (c == openers[k]) {
                    if (depth[k] > 0) {
                        --depth[k];
                    } else {
                        const std::size_t open_c = utf8::byte_to_char(text, b);
                        const auto m = tab.buffer.find_matching_bracket(open_c);
                        if (m.has_value() && *m >= sel.end()) {
                            tab.buffer.set_selections({Sel::range(open_c + 1, *m)});
                            ensure_caret_visible();
                            sync_tabs_ui();
                            return;
                        }
                    }
                }
            }
        }
    }

    void find_selected(bool forward) {
        std::string word = selected_text_utf8();
        if (word.empty()) {
            word = token_at_caret(false);
        }
        if (word.empty() || word.find('\n') != std::string::npos) {
            return;
        }
        const std::wstring w = to_wide(word);
        std::wcsncpy(find_buf_, w.c_str(), std::size(find_buf_) - 1);
        find_match_case_ = true;
        find_whole_word_ = false;
        const bool regex = use_regex_search_;
        use_regex_search_ = false;
        run_find_next(forward);
        use_regex_search_ = regex;
    }

    void bookmark_prev() {
        auto& tab = active_tab();
        if (tab.bookmarks.empty()) {
            return;
        }
        const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
        const std::size_t cur = t_char_to_line(tab, sel.head);
        auto it = tab.bookmarks.lower_bound(cur);
        const std::size_t line = (it == tab.bookmarks.begin()) ? *tab.bookmarks.rbegin() : *(--it);
        tab.buffer.set_selections({Sel::caret(t_line_to_char(tab, line))});
        ensure_line_visible(tab, line);
        ensure_caret_visible();
        sync_tabs_ui();
    }

    void bookmark_paste_replace() {
        auto& tab = active_tab();
        if (tab.bookmarks.empty() || tab.hex_mode) {
            return;
        }
        std::string clip = get_clipboard_utf8();
        if (clip.empty()) {
            return;
        }
        if (clip.back() != '\n') {
            clip.push_back('\n');
        }
        const std::size_t first = *tab.bookmarks.begin();
        tab.buffer.apply_edits(bookmarks::deletions(tab.buffer, tab.bookmarks));
        tab.bookmarks.clear();
        const std::size_t line = std::min(first, tab.buffer.line_count() - 1);
        const std::size_t pos = (first >= tab.buffer.line_count()) ? t_char_length(tab)
                                                                    : t_line_to_char(tab, line);
        tab.buffer.apply_edits({TextEdit{pos, pos, clip}});
        sync_tabs_ui();
    }

    void move_to_other_view(bool clone) {
        const std::size_t cur = active_index();
        if (!split_view_) {
            split_view_ = true;
            active_pane_ = 0;
        }
        const int other = 1 - active_pane_;
        if (other == 1) {
            right_tab_idx_ = cur;
            if (!clone && tabs_.size() > 1) {
                active_idx_ = (cur + 1) % tabs_.size();
            }
        } else {
            active_idx_ = cur;
            if (!clone && tabs_.size() > 1) {
                right_tab_idx_ = (cur + 1) % tabs_.size();
            }
        }
        active_pane_ = other;
        layout_children();
        ::SetFocus(active_canvas());
        sync_tabs_ui();
    }

    // ---------------------------------------------------------------- run / macros
    void cmd_run() {
        const std::wstring init =
            last_run_cmd_.empty() && !settings_.run_history.empty()
                ? to_wide(settings_.run_history.front())
                : last_run_cmd_;
        std::wstring command = init;
        std::vector<std::wstring> whist = to_wide_list(settings_.run_history);
        if (!dialogs::show_run_dialog(hwnd_, command, whist, chrome().is_dark) || command.empty()) {
            return;
        }
        settings_.run_history = to_utf8_list(whist);
        if (settings_.run_history.size() > 20) {
            settings_.run_history.resize(20);
        }
        last_run_cmd_ = command;
        const auto& at = active_tab();
        dialogs::RunVariables vars;
        vars.full_current_path = at.path.wstring();
        vars.current_word = to_wide(token_at_caret(false));
        {
            const std::size_t head = at.buffer.selections()[at.buffer.primary_selection()].head;
            const std::size_t line = at.buffer.char_to_line(head);
            vars.current_line = line + 1;
            vars.current_column = head - at.buffer.line_to_char(line) + 1;
        }
        {
            wchar_t exe[MAX_PATH]{};
            ::GetModuleFileNameW(nullptr, exe, MAX_PATH);
            vars.notedit_directory = std::filesystem::path(exe).parent_path().wstring();
        }
        std::wstring expanded = dialogs::expand_run_variables(command, vars);
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};
        std::vector<wchar_t> buf(expanded.begin(), expanded.end());
        buf.push_back(L'\0');
        if (::CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si,
                             &pi) != 0) {
            ::CloseHandle(pi.hThread);
            ::CloseHandle(pi.hProcess);
            return;
        }
        const auto r = reinterpret_cast<INT_PTR>(
            ::ShellExecuteW(hwnd_, L"open", expanded.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
        if (r <= 32) {
            ::MessageBoxW(hwnd_, (L"無法執行：\n" + expanded).c_str(), L"執行",
                          MB_ICONERROR | MB_OK);
        }
    }

    static bool is_macro_recordable(UINT id) noexcept {
        return (id >= kCmdEditUndo && id < kCmdSearchFind) ||
               (id > kCmdFoldLevelBase && id < kCmdThemeBase) ||  // fold levels, marks
               id == kCmdEditShowHiddenLines || id == kCmdViewToggleFold ||
               id == kCmdViewFoldAll || id == kCmdViewUnfoldAll || id == kCmdViewFoldCurrent ||
               id == kCmdViewUnfoldCurrent || id == kCmdEditHideLines ||
               id == kCmdEditMoveLineUp || id == kCmdEditMoveLineDown ||
               (id >= kCmdCaseProperBlend && id < kCmd2b1End && id != kCmdSearchToggleExtended &&
                id != kCmdSearchToggleDotNl && id != kCmdSearchMarkLinesOpt) ||
               (id >= kCmdXfSortNatural && id < kCmdViewHex) ||
               id == kCmdSearchFindNext || id == kCmdSearchFindPrev ||
               id == kCmdSearchSelFindNext || id == kCmdSearchSelFindPrev ||
               id == kCmdSearchGotoBracket || id == kCmdSearchSelectBrackets ||
               (id >= kCmdBookmarkToggle && id <= kCmdBookmarkDelete) ||
               (id >= kCmdBookmarkPrev && id <= kCmdBookmarkDelUnmarked) ||
               (id >= kCmdEditInsertDateShort && id <= kCmdEditSortLenAsc &&
                id != kCmdEditToggleReadOnly && id != kCmdEditClearReadOnlyAttr &&
                id != kCmdEditOpenFileAtCaret && id != kCmdEditSearchWeb);
    }

    static bool is_macro_key(WPARAM vk) noexcept {
        switch (vk) {
        case VK_LEFT:
        case VK_RIGHT:
        case VK_UP:
        case VK_DOWN:
        case VK_HOME:
        case VK_END:
        case VK_PRIOR:
        case VK_NEXT:
        case VK_BACK:
        case VK_DELETE:
        case VK_RETURN:
        case VK_TAB:
        case VK_INSERT:
            return true;
        default:
            return false;
        }
    }

    /// Records typed characters and navigation keys sent to the editor canvases.
    void macro_observe(const MSG& msg) {
        if (!macro_recording_ || macro_playing_ ||
            (msg.hwnd != canvas_left_ && msg.hwnd != canvas_right_)) {
            return;
        }
        if (msg.message == WM_CHAR) {
            macro_current_.push_back("T" + std::to_string(static_cast<unsigned>(msg.wParam)));
        } else if (msg.message == WM_KEYDOWN && is_macro_key(msg.wParam)) {
            int mods = 0;
            mods |= (::GetKeyState(VK_SHIFT) < 0) ? 1 : 0;
            mods |= (::GetKeyState(VK_CONTROL) < 0) ? 2 : 0;
            macro_current_.push_back("K" + std::to_string(static_cast<unsigned>(msg.wParam)) +
                                     "," + std::to_string(mods));
        }
    }

    void play_macro(const std::vector<std::string>& steps) {
        if (steps.empty() || macro_playing_) {
            return;
        }
        macro_playing_ = true;
        for (const auto& st : steps) {
            if (st.size() < 2) {
                continue;
            }
            const HWND canvas = active_canvas();
            try {
                if (st[0] == 'C') {
                    handle_command(static_cast<UINT>(std::stoul(st.substr(1))));
                } else if (st[0] == 'T') {
                    ::SendMessageW(canvas, WM_CHAR, static_cast<WPARAM>(std::stoul(st.substr(1))), 0);
                } else if (st[0] == 'K') {
                    const std::size_t comma = st.find(',');
                    const auto vk = static_cast<WPARAM>(std::stoul(st.substr(1, comma - 1)));
                    const int mods = comma == std::string::npos ? 0 : std::stoi(st.substr(comma + 1));
                    BYTE saved[256]{};
                    ::GetKeyboardState(saved);
                    BYTE state[256]{};
                    std::memcpy(state, saved, sizeof(state));
                    state[VK_SHIFT] = static_cast<BYTE>((mods & 1) != 0 ? 0x80 : 0);
                    state[VK_CONTROL] = static_cast<BYTE>((mods & 2) != 0 ? 0x80 : 0);
                    ::SetKeyboardState(state);
                    ::SendMessageW(canvas, WM_KEYDOWN, vk, 0);
                    ::SetKeyboardState(saved);
                }
            } catch (...) {
            }
        }
        macro_playing_ = false;
        sync_tabs_ui();
    }

    static std::vector<std::string> split_macro(std::string_view data) {
        std::vector<std::string> out;
        std::size_t pos = 0;
        while (pos < data.size()) {
            const std::size_t semi = data.find(';', pos);
            const std::size_t end = semi == std::string_view::npos ? data.size() : semi;
            if (end > pos) {
                out.emplace_back(data.substr(pos, end - pos));
            }
            pos = end + 1;
        }
        return out;
    }

    void save_current_macro() {
        if (macro_current_.empty()) {
            return;
        }
        const auto name = ask_text(L"儲存巨集", L"巨集名稱：",
                                   L"巨集 " + std::to_wstring(settings_.macros.size() + 1));
        if (!name.has_value() || name->empty()) {
            return;
        }
        std::string data;
        for (const auto& s : macro_current_) {
            data += s;
            data.push_back(';');
        }
        std::string n = to_utf8(*name);
        std::replace(n.begin(), n.end(), '\t', ' ');
        settings_.macros.push_back(n + "\t" + data);
        if (settings_.macros.size() > kMaxMacros) {
            settings_.macros.erase(settings_.macros.begin());
        }
        rebuild_macro_menu();
        save_settings_now();
    }

    // ================================================================ dialog hosts (2b-2b)
    /// 摘要 rows (Notepad++ Summary: path, times, characters, words, lines, length, selection).
    std::vector<std::pair<std::wstring, std::wstring>> summary_rows() {
        std::vector<std::pair<std::wstring, std::wstring>> rows;
        if (tabs_.empty()) {
            return rows;
        }
        const auto& tab = active_tab();
        rows.emplace_back(L"完整路徑", tab.path.empty() ? tab.tab_title() : tab.path.wstring());
        if (!tab.path.empty()) {
            WIN32_FILE_ATTRIBUTE_DATA fad{};
            if (::GetFileAttributesExW(tab.path.c_str(), GetFileExInfoStandard, &fad) != 0) {
                const auto fmt = [](const FILETIME& ft) {
                    FILETIME lt{};
                    SYSTEMTIME st{};
                    ::FileTimeToLocalFileTime(&ft, &lt);
                    ::FileTimeToSystemTime(&lt, &st);
                    wchar_t b[64]{};
                    ::swprintf(b, 64, L"%04u/%02u/%02u %02u:%02u:%02u", st.wYear, st.wMonth,
                               st.wDay, st.wHour, st.wMinute, st.wSecond);
                    return std::wstring(b);
                };
                rows.emplace_back(L"建立時間", fmt(fad.ftCreationTime));
                rows.emplace_back(L"修改時間", fmt(fad.ftLastWriteTime));
            }
        }
        if (tab.hex_mode) {
            return rows;
        }
        const std::string& text = tab.buffer.text();
        std::size_t chars = 0;
        std::size_t non_ws = 0;
        std::size_t words = 0;
        bool in_word = false;
        for (const char32_t cp : utf8::decode(text)) {
            ++chars;
            const bool ws = cp == U' ' || cp == U'\t' || cp == U'\n' || cp == U'\r' ||
                            cp == 0x3000;
            if (!ws) {
                ++non_ws;
            }
            const bool w = is_word_codepoint(cp);
            if (w && !in_word) {
                ++words;
            }
            in_word = w;
        }
        rows.emplace_back(L"字元數 (不含空白)", with_thousands(non_ws));
        rows.emplace_back(L"字元數 (含空白)", with_thousands(chars));
        rows.emplace_back(L"字數", with_thousands(words));
        rows.emplace_back(L"行數", with_thousands(tab.buffer.line_count()));
        rows.emplace_back(L"文件長度",
                          with_thousands(text.size() + (tab.eol == file_io::Eol::Crlf
                                                            ? tab.buffer.line_count() - 1
                                                            : 0)) +
                              L" 位元組");
        std::size_t sel_chars = 0;
        std::size_t sel_bytes = 0;
        for (const Sel& s : tab.buffer.selections()) {
            sel_chars += s.end() - s.start();
            sel_bytes += utf8::char_to_byte(text, s.end()) - utf8::char_to_byte(text, s.start());
        }
        rows.emplace_back(L"選取", with_thousands(sel_chars) + L" 個字元 (" +
                                      with_thousands(sel_bytes) + L" 位元組)");
        return rows;
    }

    void show_summary_dialog() {
        const auto rows = summary_rows();
        std::vector<dialogs::SummaryRow> out;
        for (const auto& [k, v] : rows) {
            out.push_back(dialogs::SummaryRow{k, v});
        }
        dialogs::show_summary(hwnd_, out, chrome().is_dark);
    }

    /// Display column (CJK = 2 cells, tabs to tab stops) of character `pos`.
    std::size_t display_column_at(const DocumentTab& tab, std::size_t pos) const {
        const std::size_t line = t_char_to_line(tab, pos);
        const std::string_view lt = tab.buffer.line_text(line);
        const std::size_t n = pos - t_line_to_char(tab, line);
        std::size_t col = 0;
        std::size_t k = 0;
        const std::size_t tw = std::max<std::size_t>(1, settings_.tab_width);
        for (const char32_t cp : utf8::decode(lt)) {
            if (k++ >= n) {
                break;
            }
            col = cp == U'\t' ? (col / tw + 1) * tw : col + (utf8::is_cjk(cp) ? 2U : 1U);
        }
        return col;
    }

    void show_goto_dialog() {
        auto& tab = active_tab();
        const Sel s = tab.buffer.selections()[tab.buffer.primary_selection()];
        dialogs::GoToRequest req;
        // Offsets are positions in the saved file, as in Notepad++: UTF-8 bytes with the
        // document's EOL width (the in-memory text is LF-only).
        const std::size_t extra = tab.eol == file_io::Eol::Crlf ? 1 : 0;
        const std::string& text = tab.buffer.text();
        req.current_line = t_char_to_line(tab, s.head) + 1;
        req.current_offset =
            utf8::char_to_byte(text, s.head) + (req.current_line - 1) * extra;
        req.max_line = tab.buffer.line_count();
        req.max_offset = text.size() + (req.max_line - 1) * extra;
        const auto r = dialogs::show_goto(hwnd_, req, chrome().is_dark);
        if (!r.has_value()) {
            return;
        }
        std::size_t pos = 0;
        if (r->mode == dialogs::GoToMode::Line) {
            const std::size_t line = static_cast<std::size_t>(
                std::clamp<std::uint64_t>(r->value, 1, tab.buffer.line_count()) - 1);
            pos = t_line_to_char(tab, line);
        } else {
            const std::string& text = tab.buffer.text();
            const std::size_t extra = tab.eol == file_io::Eol::Crlf ? 1 : 0;
            const std::uint64_t want = r->value;
            // Last line whose file offset is <= want (line starts grow monotonically).
            std::size_t lo = 0;
            std::size_t hi = tab.buffer.line_count() - 1;
            const auto line_file_start = [&](std::size_t l) {
                return static_cast<std::uint64_t>(
                    utf8::char_to_byte(text, t_line_to_char(tab, l)) + l * extra);
            };
            while (lo < hi) {
                const std::size_t mid = lo + (hi - lo + 1) / 2;
                if (line_file_start(mid) <= want) {
                    lo = mid;
                } else {
                    hi = mid - 1;
                }
            }
            const std::size_t lb = utf8::char_to_byte(text, t_line_to_char(tab, lo));
            const std::size_t line_len = tab.buffer.line_text(lo).size();
            const std::size_t in_line = static_cast<std::size_t>(
                std::min<std::uint64_t>(want - line_file_start(lo), line_len));
            pos = utf8::byte_to_char(text, lb + in_line);
        }
        tab.buffer.set_selections({Sel::caret(pos)});
        ensure_line_visible(tab, t_char_to_line(tab, pos));
        ensure_caret_visible();
        sync_tabs_ui();
    }

    void show_about_dialog() {
        dialogs::AboutInfo info;
        info.icon = static_cast<HICON>(::LoadImageW(hinst_, MAKEINTRESOURCEW(IDI_APP_ICON),
                                                    IMAGE_ICON, 64, 64, LR_SHARED));
        info.app_name = L"NotEdit C++20";
        info.version = NOTEDIT_VERSION_WSTR;
        info.build_info = L"建置：" + to_wide(std::string(__DATE__)) + L" " +
                          to_wide(std::string(__TIME__)) +
#if defined(__clang__)
                          L"，Clang " + to_wide(std::string(__clang_version__));
#elif defined(__GNUC__)
                          L"，GCC " + to_wide(std::string(__VERSION__));
#else
                          L"";
#endif
        info.license_text =
            L"以現代 C++20 與原生 Win32 API 撰寫的文字／十六進位編輯器。\r\n"
            L"介面與快捷鍵參考 Notepad++ 的配置。\r\n以 MIT 授權釋出。";
        info.url = L"https://github.com/urfox101/notedit-cpp";
        dialogs::show_about(hwnd_, info, chrome().is_dark);
    }

    /// 直行編輯器 → lineops::column_fill_text / column_fill_numbers over the selection's
    /// lines, at the display column of the selection start (rectangular or not).
    void show_column_editor_dialog() {
        if (tabs_.empty() || active_tab().hex_mode || active_tab().read_only) {
            return;
        }
        const auto r = dialogs::show_column_editor(hwnd_, last_column_editor_, chrome().is_dark);
        if (!r.has_value()) {
            return;
        }
        last_column_editor_ = *r;
        auto& tab = active_tab();
        lineops::LineRange range{};
        std::size_t col = 0;
        const auto& sels = tab.buffer.selections();
        if (sels.size() > 1) {  // rectangular / multi-caret: one caret per line
            std::size_t first = SIZE_MAX;
            std::size_t last = 0;
            col = SIZE_MAX;
            for (const Sel& s : sels) {
                const std::size_t l = t_char_to_line(tab, s.start());
                first = std::min(first, l);
                last = std::max(last, l);
                col = std::min(col, display_column_at(tab, s.start()));
            }
            range = {first, last};
        } else {
            range = primary_line_range(tab);
            col = display_column_at(tab, sels[tab.buffer.primary_selection()].start());
        }
        if (!r->numeric) {
            apply_line_result(tab, lineops::column_fill_text(tab.buffer, range, col,
                                                             to_utf8(r->text), settings_.tab_width));
            return;
        }
        lineops::NumberFill fill;
        fill.start = r->initial;
        fill.step = r->increment;
        fill.repeat = static_cast<std::size_t>(std::max(1, r->repeat));
        fill.pad = r->pad == dialogs::ColumnPad::Zeros    ? lineops::NumberPad::Zero
                   : r->pad == dialogs::ColumnPad::Spaces ? lineops::NumberPad::Space
                                                          : lineops::NumberPad::None;
        switch (r->format) {
        case dialogs::ColumnNumberFormat::Hex: fill.base = 16; break;
        case dialogs::ColumnNumberFormat::Octal: fill.base = 8; break;
        case dialogs::ColumnNumberFormat::Binary: fill.base = 2; break;
        default: fill.base = 10; break;
        }
        fill.uppercase = r->hex_uppercase;
        apply_line_result(tab, lineops::column_fill_numbers(tab.buffer, range, col, fill,
                                                            settings_.tab_width));
    }

    /// Shortcut mapper rows: every menu item that shows a shortcut, by top-level menu.
    void collect_shortcut_rows(HMENU m, const std::wstring& category,
                               std::vector<dialogs::ShortcutRow>& out) const {
        const int n = ::GetMenuItemCount(m);
        for (int i = 0; i < n; ++i) {
            wchar_t buf[256]{};
            MENUITEMINFOW mii{};
            mii.cbSize = sizeof(mii);
            mii.fMask = MIIM_STRING | MIIM_SUBMENU | MIIM_FTYPE;
            mii.dwTypeData = buf;
            mii.cch = 255;
            if (::GetMenuItemInfoW(m, static_cast<UINT>(i), TRUE, &mii) == 0 ||
                (mii.fType & MFT_SEPARATOR) != 0) {
                continue;
            }
            std::wstring text = buf;
            text.erase(std::remove(text.begin(), text.end(), L'&'), text.end());
            // "全部儲存(V)" / "開啟舊檔(O)..." -> "全部儲存" / "開啟舊檔...": mnemonics are menu-only.
            const auto strip_mnemonic = [](std::wstring s) {
                const std::size_t tab = s.find(L'\t');
                std::wstring label = s.substr(0, tab);
                const std::wstring rest = tab == std::wstring::npos ? L"" : s.substr(tab);
                std::size_t end = label.size();
                while (end > 0 && label[end - 1] == L'.') {
                    --end;
                }
                if (end >= 3 && label[end - 1] == L')' && label[end - 3] == L'(') {
                    label.erase(end - 3, 3);
                }
                return label + rest;
            };
            text = strip_mnemonic(text);
            if (mii.hSubMenu != nullptr) {
                collect_shortcut_rows(mii.hSubMenu, category.empty() ? text : category, out);
                continue;
            }
            const std::size_t tabpos = text.find(L'\t');
            if (tabpos != std::wstring::npos) {
                out.push_back({category, text.substr(0, tabpos), text.substr(tabpos + 1)});
            }
        }
    }

    void show_shortcut_mapper_dialog() {
        std::vector<dialogs::ShortcutRow> rows;
        collect_shortcut_rows(menu_bar_, L"", rows);
        dialogs::show_shortcut_mapper(hwnd_, rows, chrome().is_dark);
    }

    void show_windows_list_dialog() {
        dialogs::WindowsDialogHost host;
        // Cookie = DocumentTab::uid (stable when tabs are sorted or closed); the dialog
        // re-queries the list after every action.
        const auto index_of = [this](std::uintptr_t id) -> std::optional<std::size_t> {
            for (std::size_t i = 0; i < tabs_.size(); ++i) {
                if (tabs_[i].uid == id) {
                    return i;
                }
            }
            return std::nullopt;
        };
        host.list_documents = [this]() {
            std::vector<dialogs::WindowEntry> v;
            for (std::size_t i = 0; i < tabs_.size(); ++i) {
                const auto& t = tabs_[i];
                dialogs::WindowEntry e;
                e.id = t.uid;
                e.name = t.tab_title();
                e.path = t.path.wstring();
                e.type = document_type_description(t.language);
                // Bytes as saved: the in-memory text is LF-only.
                e.size = t.hex_mode ? 0
                                    : t.buffer.text().size() + (t.eol == file_io::Eol::Crlf
                                                                    ? t.buffer.line_count() - 1
                                                                    : 0);
                e.modified = t.is_dirty();
                e.is_active = (i == tab_index_for_pane(active_pane_));
                v.push_back(std::move(e));
            }
            return v;
        };
        host.activate = [this, index_of](std::uintptr_t id) {
            if (const auto i = index_of(id); i.has_value()) {
                activate_tab(*i);
                sync_tabs_ui();
            }
        };
        host.save = [this, index_of](const std::vector<std::uintptr_t>& ids) {
            const std::uintptr_t keep = tabs_[active_index()].uid;
            for (const auto id : ids) {
                if (const auto i = index_of(id); i.has_value()) {
                    activate_tab(*i);
                    cmd_file_save(false);
                }
            }
            if (const auto i = index_of(keep); i.has_value()) {
                activate_tab(*i);
            }
            sync_tabs_ui();
        };
        host.close = [this, index_of](const std::vector<std::uintptr_t>& ids) {
            for (const auto id : ids) {
                if (const auto i = index_of(id); i.has_value()) {
                    close_tab_via_command(*i);
                }
            }
        };
        host.sort_tabs = [this](dialogs::WindowsSortKey key, bool ascending) {
            sort_tabs(static_cast<int>(key), ascending);
        };
        dialogs::show_windows_dialog(hwnd_, host, chrome().is_dark);
    }

    /// Row height without extra spacing (pixels), for the px <-> multiplier conversion.
    double base_row_px() const noexcept {
        const double mult = view_opts_.line_spacing > 0.0 ? view_opts_.line_spacing : 1.0;
        return std::max(8.0, static_cast<double>(line_h_) / mult);
    }

    dialogs::PreferencesModel preferences_from_settings() {
        store_view_options_to_settings();
        const auto& s = settings_;
        dialogs::PreferencesModel m;
        m.show_toolbar = s.toolbar_visible;
        m.large_icons = s.toolbar_large;
        m.caret_width = std::clamp(s.view_caret_width, 1, 3);
        m.highlight_current_line = s.view_highlight_current_line;
        m.multi_edit = s.view_multi_edit;
        m.scroll_beyond_last_line = s.view_scroll_beyond_last_line;
        m.line_spacing = s.line_spacing_px >= 0
                             ? std::clamp(s.line_spacing_px, 0, 8)
                             : std::clamp(static_cast<int>(std::lround((s.view_line_spacing - 1.0) *
                                                                       base_row_px())),
                                          0, 8);
        m.caret_blink_ms = s.caret_blink_ms;
        m.show_statusbar = s.show_statusbar;
        m.tab_close_button = s.tab_close_button;
        m.tab_double_click_close = s.tab_double_click_close;
        m.new_doc_eol = static_cast<dialogs::NewDocEol>(std::clamp(s.new_doc_eol, 0, 2));
        m.new_doc_encoding = static_cast<dialogs::NewDocEncoding>(std::clamp(s.new_doc_encoding, 0, 4));
        m.new_doc_language.clear();
        if (const auto* li = highlight::find_language(s.new_doc_language); li != nullptr) {
            m.new_doc_language = li->id == "plain" ? std::wstring() : to_wide(std::string(li->display_name));
        }
        m.remember_session = s.remember_session;
        m.backup_interval_seconds = s.backup_interval_seconds;
        m.auto_detect_file_status = s.auto_detect_file_status;
        m.single_instance = s.single_instance;
        m.font_name = to_wide(s.font_name);
        m.dark_mode = chrome().is_dark;
        m.theme = editor_theme_name(editor_theme());
        m.show_line_numbers = s.show_line_numbers;
        m.show_bookmark_margin = s.view_show_bookmark_margin;
        m.show_fold_margin = s.view_show_fold_margin;
        m.vertical_edge_column = s.view_edge_column;
        m.tab_width = static_cast<int>(s.tab_width);
        m.tab_to_spaces = s.view_tab_inserts_spaces;
        m.auto_indent = static_cast<dialogs::AutoIndent>(std::clamp(s.view_auto_indent, 0, 2));
        m.smart_highlight = s.view_smart_highlight;
        m.match_brace_highlight = s.view_brace_highlight;
        m.autocomplete = s.autocomplete;
        m.autocomplete_from_char = s.autocomplete_from_char;
        m.auto_close_paren = s.auto_close_paren;
        m.auto_close_bracket = s.auto_close_bracket;
        m.auto_close_brace = s.auto_close_brace;
        m.auto_close_dquote = s.auto_close_dquote;
        m.auto_close_squote = s.auto_close_squote;
        if (!(s.auto_close_paren || s.auto_close_bracket || s.auto_close_brace) &&
            s.view_auto_close_brackets) {  // settings written before the per-pair flags
            m.auto_close_paren = m.auto_close_bracket = m.auto_close_brace = true;
        }
        if (!(s.auto_close_dquote || s.auto_close_squote) && s.view_auto_close_quotes) {
            m.auto_close_dquote = m.auto_close_squote = true;
        }
        m.font_points = s.font_size;
        m.recent_files_max = static_cast<int>(recent_limit());
        return m;
    }

    /// Live apply (also the final apply): model -> Settings / EditorViewOptions / frame.
    void apply_preferences(const dialogs::PreferencesModel& m) {
        auto& s = settings_;
        s.toolbar_visible = m.show_toolbar;
        s.toolbar_large = m.large_icons;
        s.view_caret_width = std::clamp(m.caret_width, 1, 3);
        s.view_highlight_current_line = m.highlight_current_line;
        s.view_multi_edit = m.multi_edit;
        s.view_scroll_beyond_last_line = m.scroll_beyond_last_line;
        s.line_spacing_px = std::clamp(m.line_spacing, 0, 8);
        s.view_line_spacing = 1.0 + static_cast<double>(s.line_spacing_px) / base_row_px();
        s.caret_blink_ms = std::clamp(m.caret_blink_ms, 0, 5000);
        s.show_statusbar = m.show_statusbar;
        s.tab_close_button = m.tab_close_button;
        s.tab_double_click_close = m.tab_double_click_close;
        s.new_doc_eol = static_cast<int>(m.new_doc_eol);
        s.new_doc_encoding = static_cast<int>(m.new_doc_encoding);
        s.new_doc_language.clear();
        for (const auto& li : highlight::languages()) {
            if (!m.new_doc_language.empty() &&
                m.new_doc_language == to_wide(std::string(li.display_name))) {
                s.new_doc_language = std::string(li.id);
            }
        }
        s.remember_session = m.remember_session;
        s.backup_interval_seconds = std::clamp(m.backup_interval_seconds, 0, 3600);
        s.auto_detect_file_status = m.auto_detect_file_status;
        s.single_instance = m.single_instance;
        const std::string face = to_utf8(m.font_name);
        const bool face_changed = !face.empty() && face != s.font_name;
        if (!face.empty()) {
            s.font_name = face;
        }
        s.recent_files_max = std::clamp(m.recent_files_max, 0, static_cast<int>(kMaxRecentFiles));
        if (s.recent_files.size() > recent_limit()) {
            s.recent_files.resize(recent_limit());
        }
        rebuild_recent_menu();
        s.auto_close_paren = m.auto_close_paren;
        s.auto_close_bracket = m.auto_close_bracket;
        s.auto_close_brace = m.auto_close_brace;
        s.auto_close_dquote = m.auto_close_dquote;
        s.auto_close_squote = m.auto_close_squote;
        apply_timers();
        s.show_line_numbers = m.show_line_numbers;
        s.view_show_bookmark_margin = m.show_bookmark_margin;
        s.view_show_fold_margin = m.show_fold_margin;
        s.view_edge_column = std::max(0, m.vertical_edge_column);
        s.tab_width = static_cast<std::size_t>(std::clamp(m.tab_width, 1, 16));
        s.view_tab_inserts_spaces = m.tab_to_spaces;
        s.view_auto_indent = static_cast<int>(m.auto_indent);
        s.view_smart_highlight = m.smart_highlight;
        s.view_brace_highlight = m.match_brace_highlight;
        s.autocomplete = m.autocomplete;
        s.autocomplete_from_char = std::clamp(m.autocomplete_from_char, 1, 9);
        s.view_auto_close_brackets = m.auto_close_paren || m.auto_close_bracket || m.auto_close_brace;
        s.view_auto_close_quotes = m.auto_close_dquote || m.auto_close_squote;
        const bool font_changed = s.font_size != m.font_points;
        s.font_size = std::clamp(m.font_points, 6, 72);
        load_view_options_from_settings();
        commit_view_options();
        for (int i = 0; i < editor_theme_count(); ++i) {
            if (m.theme == editor_theme_name(i) && i != editor_theme()) {
                apply_theme(i);
                break;
            }
        }
        if (m.dark_mode != chrome().is_dark) {
            toggle_dark_theme();
        }
        if (font_changed || face_changed) {
            rebuild_fonts();
        }
        layout_children();
        invalidate_canvases();
    }

    void show_preferences_dialog() {
        dialogs::PreferencesModel model = preferences_from_settings();
        dialogs::PreferencesHost host;
        for (int i = 0; i < editor_theme_count(); ++i) {
            host.theme_names.emplace_back(editor_theme_name(i));
        }
        for (const auto& li : highlight::languages()) {
            host.languages.push_back(to_wide(std::string(li.display_name)));
        }
        host.on_apply = [this](const dialogs::PreferencesModel& m) { apply_preferences(m); };
        if (dialogs::show_preferences(hwnd_, model, host, chrome().is_dark)) {
            apply_preferences(model);
            save_settings_now();
        }
    }

    // ================================================================ word completion
    /// Word range [start, caret) being completed; empty when the caret is not after a word.
    std::pair<std::size_t, std::size_t> ac_prefix_range() {
        const auto& tab = active_tab();
        const Sel s = tab.buffer.selections()[tab.buffer.primary_selection()];
        if (!s.is_empty() || tab.buffer.selections().size() != 1) {
            return {s.head, s.head};
        }
        const auto wr = autocomplete::word_range_at(tab.buffer.text(), s.head);
        if (wr.empty() || wr.start >= s.head || wr.end != s.head) {
            return {s.head, s.head};
        }
        return {wr.start, s.head};
    }

    /// Opens or refreshes the popup. `forced` (Ctrl+Enter) ignores the minimum length.
    void show_autocomplete(bool forced) {
        if (tabs_.empty() || active_tab().hex_mode || active_tab().read_only) {
            ac_hide();
            return;
        }
        const auto& tab = active_tab();
        const auto [a, b] = ac_prefix_range();
        const std::size_t min_len =
            forced ? 1U : static_cast<std::size_t>(std::max(1, settings_.autocomplete_from_char));
        if (b - a < min_len) {
            ac_hide();
            return;
        }
        const std::string& text = tab.buffer.text();
        const std::size_t b0 = utf8::char_to_byte(text, a);
        const std::size_t b1 = utf8::char_to_byte(text, b);
        const std::string prefix = text.substr(b0, b1 - b0);
        ac_items_ = autocomplete::collect_word_completions(text, prefix, 50, true);
        if (ac_items_.empty()) {
            ac_hide();
            return;
        }
        if (ac_popup_ == nullptr) {
            ac_popup_ = ::CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
                                          L"LISTBOX", L"",
                                          WS_POPUP | WS_BORDER | WS_VSCROLL | LBS_NOTIFY |
                                              LBS_NOINTEGRALHEIGHT,
                                          0, 0, 0, 0, hwnd_, nullptr, hinst_, nullptr);
            ::SendMessageW(ac_popup_, WM_SETFONT, reinterpret_cast<WPARAM>(ui_font_), TRUE);
        }
        ::SendMessageW(ac_popup_, LB_RESETCONTENT, 0, 0);
        int widest = 0;
        for (const auto& w : ac_items_) {
            const std::wstring ws = to_wide(w);
            ::SendMessageW(ac_popup_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(ws.c_str()));
            widest = std::max(widest, static_cast<int>(ws.size()));
        }
        ::SendMessageW(ac_popup_, LB_SETCURSEL, 0, 0);
        // Position under the word start, through the editor's visual-row mapping so folded
        // and wrapped rows are accounted for.
        HWND canvas = active_canvas();
        const auto* vrows = view_rows(canvas, tab);
        const std::size_t row = view_row_of_pos(vrows, tab, a);
        const VisualRow vr = view_row_at(vrows, tab, row);
        const std::size_t cell = cell_in_row(tab, vr, a);
        const std::size_t hscroll = settings_.word_wrap ? 0 : tab.left_col;
        POINT pt{text_origin_x(tab) + static_cast<int>(cell > hscroll ? cell - hscroll : 0) * char_w_,
                 canvas_top_pad() +
                     static_cast<int>(row >= tab.top_line ? row - tab.top_line + 1 : 1) * line_h_};
        ::ClientToScreen(canvas, &pt);
        const int item_h = static_cast<int>(::SendMessageW(ac_popup_, LB_GETITEMHEIGHT, 0, 0));
        const int rows = std::min<int>(static_cast<int>(ac_items_.size()), 10);
        const int w = std::clamp(widest * dpi_scale(9) + dpi_scale(30), dpi_scale(120), dpi_scale(420));
        const int h = rows * item_h + dpi_scale(4);
        ::SetWindowPos(ac_popup_, HWND_TOPMOST, pt.x, pt.y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        ac_active_ = true;
    }

    void ac_hide() {
        if (ac_popup_ != nullptr && ac_active_) {
            ::ShowWindow(ac_popup_, SW_HIDE);
        }
        ac_active_ = false;
    }

    /// Replaces the typed prefix with the chosen word (one undo step).
    void ac_accept() {
        const LRESULT sel = ::SendMessageW(ac_popup_, LB_GETCURSEL, 0, 0);
        const auto [a, b] = ac_prefix_range();
        ac_hide();
        if (sel == LB_ERR || static_cast<std::size_t>(sel) >= ac_items_.size() || a == b) {
            return;
        }
        auto& tab = active_tab();
        SelEdit e;
        e.start = a;
        e.end = b;
        e.text = ac_items_[static_cast<std::size_t>(sel)];
        e.caret = utf8::char_count(e.text);
        apply_selection_edits(tab, {std::move(e)}, EditKind::Other);
        sync_tabs_ui();
    }

    /// Keys for the open popup (focus stays in the editor). Returns true when consumed.
    bool ac_handle_key(const MSG& msg) {
        if (!ac_active_) {
            return false;
        }
        if (msg.message == WM_KEYDOWN && msg.hwnd == active_canvas()) {
            const LRESULT cur = ::SendMessageW(ac_popup_, LB_GETCURSEL, 0, 0);
            const int n = static_cast<int>(ac_items_.size());
            int next = static_cast<int>(cur);
            switch (msg.wParam) {
            case VK_UP: next = std::max(0, next - 1); break;
            case VK_DOWN: next = std::min(n - 1, next + 1); break;
            case VK_PRIOR: next = std::max(0, next - 9); break;
            case VK_NEXT: next = std::min(n - 1, next + 9); break;
            case VK_RETURN:
            case VK_TAB:
                ac_accept();
                return true;
            case VK_ESCAPE:
                ac_hide();
                return true;
            case VK_LEFT:
            case VK_RIGHT:
            case VK_HOME:
            case VK_END:
                ac_hide();
                return false;
            default:
                return false;
            }
            ::SendMessageW(ac_popup_, LB_SETCURSEL, static_cast<WPARAM>(next), 0);
            return true;
        }
        if (msg.message == WM_LBUTTONDBLCLK && msg.hwnd == ac_popup_) {
            ac_accept();
            return true;
        }
        if ((msg.message == WM_LBUTTONDOWN || msg.message == WM_NCLBUTTONDOWN) &&
            msg.hwnd != ac_popup_) {
            ac_hide();
        }
        return false;
    }

    /// After a character reached the editor: filter the open popup, or open it while
    /// typing when 自動完成 is on and the word is long enough.
    void ac_after_message(const MSG& msg) {
        if (msg.message != WM_CHAR || tabs_.empty() || msg.hwnd != active_canvas()) {
            if (msg.message == WM_KILLFOCUS) {
                ac_hide();
            }
            return;
        }
        if (ac_active_ || settings_.autocomplete) {
            show_autocomplete(false);
        }
    }

    /// Text prompt: the dialogs module's input box when available.
    std::optional<std::wstring> ask_text(const std::wstring& title, const std::wstring& prompt,
                                         const std::wstring& initial) {
        dialogs::InputBoxOptions o;
        o.title = title;
        o.prompt = prompt;
        o.initial = initial;
        return dialogs::show_input_box(hwnd_, o, chrome().is_dark);
    }

    void run_macro_multiple() {
        std::vector<std::wstring> names{L"目前錄製的巨集"};
        for (const auto& entry : settings_.macros) {
            names.push_back(to_wide(entry.substr(0, entry.find('\t'))));
        }
        const auto choice =
            dialogs::show_run_macro_dialog(hwnd_, names, last_run_macro_choice_, chrome().is_dark);
        if (!choice.has_value()) {
            return;
        }
        last_run_macro_choice_ = *choice;
        std::vector<std::string> steps = macro_current_;
        if (choice->macro_index > 0 && choice->macro_index - 1 < settings_.macros.size()) {
            const std::string& entry = settings_.macros[choice->macro_index - 1];
            const std::size_t tabpos = entry.find('\t');
            steps = tabpos == std::string::npos
                        ? std::vector<std::string>{}
                        : split_macro(std::string_view{entry}.substr(tabpos + 1));
        }
        if (steps.empty() || tabs_.empty()) {
            return;
        }
        if (choice->until_end_of_file) {
            // Run until the caret stops advancing or reaches the end of the document.
            for (int guard = 0; guard < 1000000; ++guard) {
                const auto& t = active_tab();
                const std::size_t before = t.buffer.selections()[t.buffer.primary_selection()].head;
                if (before >= t.buffer.char_length()) {
                    break;
                }
                play_macro(steps);
                const auto& t2 = active_tab();
                const std::size_t after = t2.buffer.selections()[t2.buffer.primary_selection()].head;
                if (after <= before) {
                    break;
                }
            }
        } else {
            for (int i = 0; i < std::clamp(choice->times, 0, 100000); ++i) {
                play_macro(steps);
            }
        }
    }

    // ---------------------------------------------------------------- incremental search
    static constexpr int kIdIncEdit = 1020;

    void create_incremental_bar() {
        if (inc_bar_ != nullptr) {
            return;
        }
        inc_bar_ = ::CreateWindowExW(0, L"NotEditIncBar", L"", WS_CHILD | WS_CLIPCHILDREN, 0, 0, 0,
                                     0, hwnd_, nullptr, hinst_, this);
        const auto mk = [&](const wchar_t* cls, const wchar_t* text, DWORD style, int id,
                            DWORD ex = 0) {
            HWND h = ::CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0,
                                       inc_bar_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                       hinst_, nullptr);
            ::SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(ui_font_), TRUE);
            return h;
        };
        mk(L"BUTTON", L"×", BS_PUSHBUTTON | BS_FLAT, static_cast<int>(kCmdIncClose));
        mk(L"STATIC", L"尋找：", SS_CENTERIMAGE, 0);
        inc_edit_ = mk(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, kIdIncEdit, WS_EX_CLIENTEDGE);
        mk(L"BUTTON", L"<", BS_PUSHBUTTON, static_cast<int>(kCmdIncPrev));
        mk(L"BUTTON", L">", BS_PUSHBUTTON, static_cast<int>(kCmdIncNext));
        inc_case_ = mk(L"BUTTON", L"大小寫須相符", BS_AUTOCHECKBOX, static_cast<int>(kCmdIncCase));
        inc_status_ = mk(L"STATIC", L"", SS_CENTERIMAGE, 0);
    }

    int inc_bar_height() const noexcept {
        return (inc_bar_ != nullptr && ::IsWindowVisible(inc_bar_) != 0) ? dpi_scale(30) : 0;
    }

    void layout_incremental_bar(int x, int y, int w) {
        if (inc_bar_ == nullptr) {
            return;
        }
        const int h = dpi_scale(30);
        ::MoveWindow(inc_bar_, x, y, w, h, TRUE);
        int cx = dpi_scale(4);
        const int ch = dpi_scale(22);
        const int cy = (h - ch) / 2;
        HWND child = ::GetWindow(inc_bar_, GW_CHILD);
        const int widths[] = {24, 48, 240, 28, 28, 120, 260};
        for (int k = 0; child != nullptr && k < 7; ++k) {
            const int cw = dpi_scale(widths[k]);
            ::MoveWindow(child, cx, cy, cw, ch, TRUE);
            cx += cw + dpi_scale(4);
            child = ::GetWindow(child, GW_HWNDNEXT);
        }
    }

    void show_incremental_bar(bool show) {
        create_incremental_bar();
        ::ShowWindow(inc_bar_, show ? SW_SHOW : SW_HIDE);
        layout_children();
        if (show) {
            const std::string seed = selected_text_utf8();
            if (!seed.empty() && seed.find('\n') == std::string::npos) {
                ::SetWindowTextW(inc_edit_, to_wide(seed).c_str());
            }
            ::SetFocus(inc_edit_);
            ::SendMessageW(inc_edit_, EM_SETSEL, 0, -1);
        } else {
            ::SetFocus(active_canvas());
        }
    }

    void incremental_search(bool forward, bool live) {
        if (inc_edit_ == nullptr || tabs_.empty()) {
            return;
        }
        auto& tab = active_tab();
        if (tab.hex_mode) {
            return;
        }
        const int len = ::GetWindowTextLengthW(inc_edit_);
        std::wstring w(static_cast<std::size_t>(len) + 1, L'\0');
        ::GetWindowTextW(inc_edit_, w.data(), len + 1);
        w.resize(static_cast<std::size_t>(len));
        if (w.empty()) {
            ::SetWindowTextW(inc_status_, L"");
            return;
        }
        try {
            const search::SearchOptions opts{
                .match_case = ::SendMessageW(inc_case_, BM_GETCHECK, 0, 0) == BST_CHECKED,
                .whole_word = false,
                .use_regex = false,
            };
            const auto q = compile_buffer_query(to_utf8(w), opts);
            const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
            const std::size_t b0 = utf8::char_to_byte(tab.buffer.text(), sel.start());
            const std::size_t b1 = utf8::char_to_byte(tab.buffer.text(), sel.end());
            const auto m = live ? search::find_next(q, tab.buffer.text(), b0, b0, true)
                                : search::find_next(q, tab.buffer.text(), b0, b1, forward);
            if (!m.has_value()) {
                ::SetWindowTextW(inc_status_, L"找不到符合的文字");
                return;
            }
            ::SetWindowTextW(inc_status_, L"");
            tab.buffer.set_selections({Sel::range(utf8::byte_to_char(tab.buffer.text(), m->start),
                                                  utf8::byte_to_char(tab.buffer.text(), m->end))});
            ensure_caret_visible();
            sync_tabs_ui();
        } catch (const std::exception&) {
            ::SetWindowTextW(inc_status_, L"搜尋字串無效");
        }
    }

    static LRESULT CALLBACK inc_bar_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == WM_COMMAND || msg == WM_CTLCOLOREDIT || msg == WM_CTLCOLORSTATIC ||
            msg == WM_CTLCOLORBTN) {
            const LRESULT r = ::SendMessageW(::GetParent(hwnd), msg, wp, lp);
            if (msg == WM_COMMAND || r != 0) {
                return r;
            }
        }
        const auto* self =
            reinterpret_cast<MainWindow*>(::GetWindowLongPtrW(::GetParent(hwnd), GWLP_USERDATA));
        if (msg == WM_ERASEBKGND && self != nullptr && self->chrome().is_dark) {
            const HBRUSH br = self->frame_bg_brush_;
            if (br != nullptr) {
                RECT rc{};
                ::GetClientRect(hwnd, &rc);
                ::FillRect(reinterpret_cast<HDC>(wp), &rc, br);
                return 1;
            }
        }
        return ::DefWindowProcW(hwnd, msg, wp, lp);
    }

    // ---------------------------------------------------------------- tab bar
    struct TabGeom {
        RECT rc{};
        RECT close_rc{};
    };

    /// Natural (unclipped) widths of every tab.
    std::vector<int> tab_natural_widths() const {
        std::vector<int> widths;
        HDC hdc = ::GetDC(tab_hwnd_);
        HGDIOBJ old = ::SelectObject(hdc, ui_font_ != nullptr ? static_cast<HGDIOBJ>(ui_font_)
                                                              : ::GetStockObject(DEFAULT_GUI_FONT));
        for (const auto& t : tabs_) {
            const std::wstring title = t.tab_title();
            SIZE sz{};
            ::GetTextExtentPoint32W(hdc, title.c_str(), static_cast<int>(title.size()), &sz);
            widths.push_back(std::clamp(static_cast<int>(sz.cx) + dpi_scale(52), dpi_scale(70),
                                        dpi_scale(260)));
        }
        ::SelectObject(hdc, old);
        ::ReleaseDC(tab_hwnd_, hdc);
        return widths;
    }

    int tab_button_w() const noexcept { return dpi_scale(18); }

    /// Right-hand buttons: 0 = scroll left, 1 = scroll right, 2 = document list (▼).
    RECT tab_button_rect(int which) const {
        RECT rc{};
        ::GetClientRect(tab_hwnd_, &rc);
        const int bw = tab_button_w();
        const int x = rc.right - bw * (3 - which);
        return RECT{x, dpi_scale(3), x + bw, rc.bottom - 1};
    }

    int tab_button_at(int x, int y) const {
        const POINT pt{x, y};
        for (int i = tab_overflow_ ? 0 : 2; i < 3; ++i) {
            const RECT r = tab_button_rect(i);
            if (::PtInRect(&r, pt) != 0) {
                return i;
            }
        }
        return -1;
    }

    /// Tab rectangles; tabs scrolled out of view get an empty rectangle.
    std::vector<TabGeom> tab_bar_layout() {
        std::vector<TabGeom> out;
        if (tab_hwnd_ == nullptr) {
            return out;
        }
        RECT rc{};
        ::GetClientRect(tab_hwnd_, &rc);
        std::vector<int> widths = tab_natural_widths();
        const int min_w = dpi_scale(90);
        const int full_avail = std::max(1, static_cast<int>(rc.right) - tab_button_w() - dpi_scale(4));
        int total = 0;
        for (auto& w : widths) {
            total += w;
        }
        // Shrink tabs to share the bar only while they stay readable; past that keep natural
        // widths and scroll (Notepad++ behaviour).
        if (total > full_avail && !widths.empty() &&
            full_avail / static_cast<int>(widths.size()) >= min_w) {
            const int each = full_avail / static_cast<int>(widths.size());
            total = 0;
            for (auto& w : widths) {
                w = std::min(w, each);
                total += w;
            }
        }
        tab_overflow_ = total > full_avail;
        const int avail = tab_overflow_ ? full_avail - 2 * tab_button_w() : full_avail;
        if (!tab_overflow_) {
            tab_scroll_first_ = 0;
        }
        tab_scroll_first_ = std::clamp(tab_scroll_first_, 0,
                                       std::max(0, static_cast<int>(widths.size()) - 1));
        // Back-fill: never leave empty space at the right while tabs are scrolled off the left.
        {
            int tail = 0;
            for (std::size_t i = static_cast<std::size_t>(tab_scroll_first_); i < widths.size(); ++i) {
                tail += widths[i];
            }
            while (tab_scroll_first_ > 0 &&
                   tail + widths[static_cast<std::size_t>(tab_scroll_first_ - 1)] <= avail) {
                --tab_scroll_first_;
                tail += widths[static_cast<std::size_t>(tab_scroll_first_)];
            }
        }
        int x = dpi_scale(2);
        const int top = dpi_scale(3);
        for (std::size_t i = 0; i < widths.size(); ++i) {
            TabGeom g;
            const int w = widths[i];
            if (static_cast<int>(i) >= tab_scroll_first_ && x + w <= avail + dpi_scale(2)) {
                g.rc = RECT{x, top, x + w, rc.bottom};
                const int cs = dpi_scale(14);
                const int cx = g.rc.right - dpi_scale(6) - cs;
                const int cy = (top + rc.bottom - cs) / 2;
                g.close_rc = RECT{cx, cy, cx + cs, cy + cs};
                x += w;
            } else if (static_cast<int>(i) >= tab_scroll_first_) {
                x = avail + dpi_scale(10);  // everything after the first clipped tab is hidden
            }
            out.push_back(g);
        }
        return out;
    }

    /// Scrolls the tab strip so the active tab is fully visible.
    void ensure_active_tab_visible() {
        if (tab_hwnd_ == nullptr || tabs_.empty()) {
            return;
        }
        RECT client{};
        ::GetClientRect(tab_hwnd_, &client);
        if (client.right < dpi_scale(200)) {
            return;  // not laid out yet
        }
        const int cur = static_cast<int>(active_index());
        const int before = tab_scroll_first_;
        if (cur < tab_scroll_first_) {
            tab_scroll_first_ = cur;
        }
        for (int guard = 0; guard < static_cast<int>(tabs_.size()); ++guard) {
            const auto geo = tab_bar_layout();
            if (static_cast<std::size_t>(cur) >= geo.size() ||
                !::IsRectEmpty(&geo[static_cast<std::size_t>(cur)].rc) ||
                tab_scroll_first_ >= cur) {
                break;
            }
            ++tab_scroll_first_;
        }
        if (before != tab_scroll_first_) {
            ::InvalidateRect(tab_hwnd_, nullptr, FALSE);
        }
    }

    void scroll_tabs(int delta) {
        tab_scroll_first_ = std::clamp(tab_scroll_first_ + delta, 0,
                                       std::max(0, static_cast<int>(tabs_.size()) - 1));
        ::InvalidateRect(tab_hwnd_, nullptr, FALSE);
    }

    /// ▼ button: pop-up list of every open document.
    void show_tab_list_menu() {
        HMENU m = ::CreatePopupMenu();
        const std::size_t cur = active_index();
        for (std::size_t i = 0; i < tabs_.size() && i < kMaxWindowMenuDocs; ++i) {
            const auto& t = tabs_[i];
            std::wstring lbl = (t.is_dirty() ? L"*" : L"") + t.tab_title();
            ::AppendMenuW(m, MF_STRING | (i == cur ? MF_CHECKED : 0U),
                          kCmdWinDocBase + static_cast<UINT>(i), lbl.c_str());
        }
        const RECT br = tab_button_rect(2);
        POINT pt{br.right, br.bottom};
        ::ClientToScreen(tab_hwnd_, &pt);
        const UINT id = static_cast<UINT>(::TrackPopupMenu(
            m, TPM_RIGHTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, hwnd_,
            nullptr));
        ::DestroyMenu(m);
        if (id != 0) {
            handle_command(id);
        }
    }

    /// × / middle-click: same command path as Ctrl+W (prompts, macro recording).
    void close_tab_via_command(std::size_t i) {
        if (i >= tabs_.size()) {
            return;
        }
        const std::size_t prev = active_index();
        const std::size_t before = tabs_.size();
        activate_tab(i);
        handle_command(kCmdFileCloseTab);
        if (prev != i && !tabs_.empty()) {
            std::size_t back = prev;
            if (tabs_.size() < before && prev > i) {
                --back;
            }
            if (back < tabs_.size()) {
                activate_tab(back);
            }
        }
        sync_tabs_ui();
    }

    int tab_hit_test(int x, int y, bool* on_close) {
        if (on_close != nullptr) {
            *on_close = false;
        }
        if (tab_button_at(x, y) >= 0) {
            return -1;
        }
        const auto geo = tab_bar_layout();
        const POINT pt{x, y};
        for (std::size_t i = 0; i < geo.size(); ++i) {
            if (::PtInRect(&geo[i].rc, pt) != 0) {
                if (on_close != nullptr) {
                    *on_close = settings_.tab_close_button && ::PtInRect(&geo[i].close_rc, pt) != 0;
                }
                return static_cast<int>(i);
            }
        }
        return -1;
    }
    void paint_tab_bar(HDC hdc, const RECT& rc) {
        const int w = rc.right - rc.left;
        const int h = rc.bottom - rc.top;
        if (w <= 0 || h <= 0) {
            return;
        }
        HDC mem = ::CreateCompatibleDC(hdc);
        GdiObjectGuard bmp(::CreateCompatibleBitmap(hdc, w, h));
        HGDIOBJ old_bmp = ::SelectObject(mem, bmp.get());
        const bool dark = chrome().is_dark;
        const COLORREF bar_bg = frame_bg();
        const COLORREF active_bg = dark ? to_colorref(chrome().palette.background) : RGB(0xFF, 0xFF, 0xFF);
        const COLORREF inactive_bg = dark ? RGB(0x30, 0x34, 0x3C) : RGB(0xE0, 0xE0, 0xE0);
        const COLORREF hover_bg = dark ? RGB(0x38, 0x3D, 0x47) : RGB(0xEC, 0xEC, 0xEC);
        const COLORREF edge = dark ? RGB(0x3E, 0x44, 0x51) : RGB(0xB4, 0xB4, 0xB4);
        const COLORREF text_active = dark ? RGB(0xE6, 0xED, 0xF3) : RGB(0x00, 0x00, 0x00);
        const COLORREF text_inactive = dark ? RGB(0x9D, 0xA5, 0xB4) : RGB(0x60, 0x60, 0x60);
        const COLORREF accent = RGB(0xFA, 0xAA, 0x3C); // Notepad++-like orange
        {
            GdiObjectGuard br(::CreateSolidBrush(bar_bg));
            ::FillRect(mem, &rc, static_cast<HBRUSH>(br.get()));
        }
        HGDIOBJ old_font = ::SelectObject(mem, ui_font_ != nullptr ? static_cast<HGDIOBJ>(ui_font_)
                                                                   : ::GetStockObject(DEFAULT_GUI_FONT));
        ::SetBkMode(mem, TRANSPARENT);
        const auto geo = tab_bar_layout();
        const std::size_t cur = tabs_.empty() ? 0 : active_index();
        const std::size_t other = split_view_ ? tab_index_for_pane(1 - active_pane_) : SIZE_MAX;
        for (std::size_t i = 0; i < geo.size() && i < tabs_.size(); ++i) {
            const auto& t = tabs_[i];
            RECT r = geo[i].rc;
            if (::IsRectEmpty(&r) != FALSE) {
                continue;
            }
            const bool is_active = i == cur;
            const bool hovered = static_cast<int>(i) == tab_hover_idx_;
            if (!is_active) {
                r.top += dpi_scale(2);
            }
            {
                GdiObjectGuard br(::CreateSolidBrush(is_active ? active_bg
                                                               : (hovered ? hover_bg : inactive_bg)));
                ::FillRect(mem, &r, static_cast<HBRUSH>(br.get()));
                GdiObjectGuard pen(::CreatePen(PS_SOLID, 1, edge));
                HGDIOBJ op = ::SelectObject(mem, pen.get());
                ::MoveToEx(mem, r.right - 1, r.top, nullptr);
                ::LineTo(mem, r.right - 1, r.bottom);
                ::SelectObject(mem, op);
            }
            if (is_active || i == other) {
                RECT bar_rc{r.left, r.top, r.right - 1, r.top + dpi_scale(3)};
                GdiObjectGuard br(::CreateSolidBrush(is_active ? accent : RGB(0xF0, 0xC8, 0x90)));
                ::FillRect(mem, &bar_rc, static_cast<HBRUSH>(br.get()));
            }
            // Save-state indicator: small floppy shape. Blue = saved, red = modified, grey = read-only.
            const COLORREF ind = t.read_only ? RGB(0x9A, 0x9A, 0x9A)
                                 : t.is_dirty() ? RGB(0xE0, 0x3C, 0x31)
                                                : RGB(0x1E, 0x7A, 0xD8);
            const int is = dpi_scale(12);
            const int ix = r.left + dpi_scale(7);
            const int iy = (r.top + r.bottom - is) / 2 + dpi_scale(1);
            {
                GdiObjectGuard br(::CreateSolidBrush(ind));
                RECT ir{ix, iy, ix + is, iy + is};
                ::FillRect(mem, &ir, static_cast<HBRUSH>(br.get()));
                GdiObjectGuard wb(::CreateSolidBrush(RGB(0xFF, 0xFF, 0xFF)));
                RECT label{ix + dpi_scale(3), iy + dpi_scale(2), ix + is - dpi_scale(3),
                           iy + is / 2};
                ::FillRect(mem, &label, static_cast<HBRUSH>(wb.get()));
            }
            ::SetTextColor(mem, is_active ? text_active : text_inactive);
            RECT tr{ix + is + dpi_scale(6), r.top, geo[i].close_rc.left - dpi_scale(4), r.bottom};
            const std::wstring title = t.tab_title();
            ::DrawTextW(mem, title.c_str(), static_cast<int>(title.size()), &tr,
                        DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
            // close button
            const RECT& c = geo[i].close_rc;
            const bool close_hot = hovered && tab_hover_close_;
            if (close_hot) {
                GdiObjectGuard br(::CreateSolidBrush(RGB(0xE8, 0x48, 0x3C)));
                ::FillRect(mem, &c, static_cast<HBRUSH>(br.get()));
            }
            if ((is_active || hovered) && settings_.tab_close_button) {
                GdiObjectGuard pen(::CreatePen(PS_SOLID, std::max(1, dpi_scale(1)),
                                               close_hot ? RGB(0xFF, 0xFF, 0xFF)
                                                         : (dark ? RGB(0xC0, 0xC0, 0xC0)
                                                                 : RGB(0x70, 0x70, 0x70))));
                HGDIOBJ op = ::SelectObject(mem, pen.get());
                const int p = dpi_scale(4);
                ::MoveToEx(mem, c.left + p, c.top + p, nullptr);
                ::LineTo(mem, c.right - p + 1, c.bottom - p + 1);
                ::MoveToEx(mem, c.right - p, c.top + p, nullptr);
                ::LineTo(mem, c.left + p - 1, c.bottom - p + 1);
                ::SelectObject(mem, op);
            }
        }
        // Overflow arrows (◀ ▶) and the document-list button (▼).
        for (int b = tab_overflow_ ? 0 : 2; b < 3; ++b) {
            const RECT br = tab_button_rect(b);
            const bool enabled = b == 2 || (b == 0 ? tab_scroll_first_ > 0
                                                   : !geo.empty() && ::IsRectEmpty(&geo.back().rc) != FALSE);
            {
                GdiObjectGuard bg(::CreateSolidBrush(tab_hover_button_ == b ? hover_bg : bar_bg));
                ::FillRect(mem, &br, static_cast<HBRUSH>(bg.get()));
            }
            const COLORREF fg = enabled ? text_active : edge;
            GdiObjectGuard br_fg(::CreateSolidBrush(fg));
            GdiObjectGuard pen(::CreatePen(PS_SOLID, 1, fg));
            HGDIOBJ ob = ::SelectObject(mem, br_fg.get());
            HGDIOBJ op = ::SelectObject(mem, pen.get());
            const int cx = (br.left + br.right) / 2;
            const int cy = (br.top + br.bottom) / 2;
            const int s = dpi_scale(4);
            POINT tri[3]{};
            if (b == 0) {
                tri[0] = {cx + s / 2, cy - s};
                tri[1] = {cx + s / 2, cy + s};
                tri[2] = {cx - s / 2 - 1, cy};
            } else if (b == 1) {
                tri[0] = {cx - s / 2, cy - s};
                tri[1] = {cx - s / 2, cy + s};
                tri[2] = {cx + s / 2 + 1, cy};
            } else {
                tri[0] = {cx - s, cy - s / 2};
                tri[1] = {cx + s, cy - s / 2};
                tri[2] = {cx, cy + s / 2 + 1};
            }
            ::Polygon(mem, tri, 3);
            ::SelectObject(mem, op);
            ::SelectObject(mem, ob);
        }
        {
            GdiObjectGuard pen(::CreatePen(PS_SOLID, 1, edge));
            HGDIOBJ op = ::SelectObject(mem, pen.get());
            ::MoveToEx(mem, 0, h - 1, nullptr);
            ::LineTo(mem, w, h - 1);
            ::SelectObject(mem, op);
        }
        ::SelectObject(mem, old_font);
        ::BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
        ::SelectObject(mem, old_bmp);
        ::DeleteDC(mem);
    }

    static LRESULT CALLBACK tab_bar_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        MainWindow* self = nullptr;
        if (msg == WM_NCCREATE) {
            const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lp);
            self = static_cast<MainWindow*>(cs->lpCreateParams);
            ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        } else {
            self = reinterpret_cast<MainWindow*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        if (self == nullptr) {
            return ::DefWindowProcW(hwnd, msg, wp, lp);
        }
        const int x = static_cast<int>(static_cast<short>(LOWORD(lp)));
        const int y = static_cast<int>(static_cast<short>(HIWORD(lp)));
        switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = ::BeginPaint(hwnd, &ps);
            RECT rc{};
            ::GetClientRect(hwnd, &rc);
            self->paint_tab_bar(hdc, rc);
            ::EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (!self->tab_tracking_mouse_) {
                TRACKMOUSEEVENT tme{};
                tme.cbSize = sizeof(tme);
                tme.dwFlags = TME_LEAVE;
                tme.hwndTrack = hwnd;
                if (::TrackMouseEvent(&tme) != FALSE) {
                    self->tab_tracking_mouse_ = true;
                }
            }
            if (const int hb = self->tab_button_at(x, y); hb != self->tab_hover_button_) {
                self->tab_hover_button_ = hb;
                ::InvalidateRect(hwnd, nullptr, FALSE);
            }
            bool on_close = false;
            const int hit = self->tab_hit_test(x, y, &on_close);
            if (self->tab_drag_idx_ >= 0 && hit >= 0 && hit != self->tab_drag_idx_ &&
                (wp & MK_LBUTTON) != 0) {
                self->move_tab(static_cast<std::size_t>(self->tab_drag_idx_),
                               static_cast<std::size_t>(hit));
                self->tab_drag_idx_ = hit;
            }
            if (hit != self->tab_hover_idx_ || on_close != self->tab_hover_close_) {
                if (hit != self->tab_hover_idx_ && self->tab_tooltip_ != nullptr) {
                    ::SendMessageW(self->tab_tooltip_, TTM_POP, 0, 0);
                }
                self->tab_hover_idx_ = hit;
                self->tab_hover_close_ = on_close;
                ::InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            self->tab_tracking_mouse_ = false;
            self->tab_hover_idx_ = -1;
            self->tab_hover_close_ = false;
            self->tab_hover_button_ = -1;
            ::InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_MOUSEWHEEL:
            if (self->tab_overflow_) {
                self->scroll_tabs(GET_WHEEL_DELTA_WPARAM(wp) > 0 ? -1 : 1);
            }
            return 0;
        case WM_LBUTTONDOWN: {
            if (const int hb = self->tab_button_at(x, y); hb >= 0) {
                if (hb == 2) {
                    self->show_tab_list_menu();
                } else {
                    self->scroll_tabs(hb == 0 ? -1 : 1);
                }
                return 0;
            }
            bool on_close = false;
            const int hit = self->tab_hit_test(x, y, &on_close);
            if (hit >= 0 && !on_close) {
                self->activate_tab(static_cast<std::size_t>(hit));
                self->sync_tabs_ui();
                self->tab_drag_idx_ = hit;
                ::SetCapture(hwnd);
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            if (::GetCapture() == hwnd) {
                ::ReleaseCapture();
            }
            const bool was_drag = self->tab_drag_idx_ >= 0;
            self->tab_drag_idx_ = -1;
            bool on_close = false;
            const int hit = self->tab_hit_test(x, y, &on_close);
            if (!was_drag && hit >= 0 && on_close) {
                self->close_tab_via_command(static_cast<std::size_t>(hit));
            }
            ::SetFocus(self->active_canvas());
            return 0;
        }
        case WM_MBUTTONUP: {
            const int hit = self->tab_hit_test(x, y, nullptr);
            if (hit >= 0) {
                self->close_tab_via_command(static_cast<std::size_t>(hit));
            }
            return 0;
        }
        case WM_LBUTTONDBLCLK: {
            const int hit = self->tab_hit_test(x, y, nullptr);
            if (hit < 0) {
                self->handle_command(kCmdFileNew);
            } else if (self->settings_.tab_double_click_close) {
                self->close_tab_via_command(static_cast<std::size_t>(hit));
            }
            return 0;
        }
        case WM_RBUTTONDOWN: {
            const int hit = self->tab_hit_test(x, y, nullptr);
            if (hit >= 0) {
                self->activate_tab(static_cast<std::size_t>(hit));
                self->sync_tabs_ui();
            }
            return 0;
        }
        case WM_CAPTURECHANGED:
            self->tab_drag_idx_ = -1;
            return 0;
        case WM_NOTIFY: {
            auto* nm = reinterpret_cast<NMHDR*>(lp);
            if (nm->code == TTN_GETDISPINFOW) {
                auto* di = reinterpret_cast<NMTTDISPINFOW*>(lp);
                static std::wstring tip;
                tip.clear();
                if (self->tab_hover_idx_ >= 0 &&
                    static_cast<std::size_t>(self->tab_hover_idx_) < self->tabs_.size()) {
                    const auto& t = self->tabs_[static_cast<std::size_t>(self->tab_hover_idx_)];
                    tip = t.path.empty() ? t.tab_title() : t.path.wstring();
                }
                di->lpszText = tip.data();
                return 0;
            }
            break;
        }
        default:
            break;
        }
        return ::DefWindowProcW(hwnd, msg, wp, lp);
    }

    void init_tab_tooltip() {
        tab_tooltip_ = ::CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
                                         WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, CW_USEDEFAULT,
                                         CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, tab_hwnd_,
                                         nullptr, hinst_, nullptr);
        if (tab_tooltip_ == nullptr) {
            return;
        }
        TOOLINFOW ti{};
        ti.cbSize = sizeof(ti);
        ti.uFlags = TTF_SUBCLASS | TTF_IDISHWND;
        ti.hwnd = tab_hwnd_;
        ti.uId = reinterpret_cast<UINT_PTR>(tab_hwnd_);
        ti.lpszText = LPSTR_TEXTCALLBACKW;
        ::SendMessageW(tab_tooltip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
    }

    // ---------------------------------------------------------------- context menus
    HMENU build_eol_popup() {
        HMENU m = ::CreatePopupMenu();
        menu_add(m, kCmdEolCrlf, L"Windows (CR LF)");
        menu_add(m, kCmdEolLf, L"Unix (LF)");
        menu_add(m, kCmdEolCr, L"Macintosh (CR)");
        return m;
    }

    HMENU build_encoding_popup() {
        HMENU m = ::CreatePopupMenu();
        menu_add(m, kCmdEncAnsi, L"ANSI");
        menu_add(m, kCmdEncAsUtf8, L"UTF-8");
        menu_add(m, kCmdEncAsUtf8Bom, L"UTF-8-BOM");
        menu_add(m, kCmdEncAsUtf16Be, L"UTF-16 BE BOM");
        menu_add(m, kCmdEncAsUtf16Le, L"UTF-16 LE BOM");
        menu_add(m, kCmdEncAsBig5, L"Big5 (繁體)");
        menu_add(m, kCmdEncAsGbk, L"GBK (簡體)");
        menu_add(m, kCmdEncAsShiftJis, L"Shift-JIS");
        menu_add(m, kCmdEncAsWin1252, L"Windows-1252");
        menu_sep(m);
        menu_add(m, kCmdEncUtf8, L"轉換為 UTF-8");
        menu_add(m, kCmdEncUtf8Bom, L"轉換為 UTF-8-BOM");
        menu_add(m, kCmdEncUtf16Be, L"轉換為 UTF-16 BE BOM");
        menu_add(m, kCmdEncUtf16Le, L"轉換為 UTF-16 LE BOM");
        menu_add(m, kCmdEncBig5, L"轉換為 Big5");
        menu_add(m, kCmdEncGbk, L"轉換為 GBK");
        menu_add(m, kCmdEncShiftJis, L"轉換為 Shift-JIS");
        menu_add(m, kCmdEncWin1252, L"轉換為 Windows-1252");
        return m;
    }

    /// Notepad++ layout: 純文字 (Normal text) first, then one submenu per initial letter;
    /// a letter with a single language lists it directly.
    void fill_language_menu(HMENU m) {
        const auto& langs = highlight::languages();
        const std::size_t n = language_command_count();
        std::map<wchar_t, std::vector<std::size_t>> groups;
        for (std::size_t i = 0; i < n; ++i) {
            if (langs[i].id == "plain") {
                menu_add(m, kCmdLangBase + static_cast<UINT>(i), L"純文字 (Normal text)");
                continue;
            }
            const std::wstring name = to_wide(std::string(langs[i].display_name));
            wchar_t k = name.empty() ? L'#' : static_cast<wchar_t>(::towupper(name[0]));
            if (k < L'A' || k > L'Z') {
                k = L'#';
            }
            groups[k].push_back(i);
        }
        menu_sep(m);
        for (const auto& [letter, items] : groups) {
            HMENU target = m;
            if (items.size() > 1) {
                target = ::CreatePopupMenu();
                ::AppendMenuW(m, MF_POPUP, reinterpret_cast<UINT_PTR>(target),
                              std::wstring(1, letter).c_str());
            }
            for (const std::size_t i : items) {
                menu_add(target, kCmdLangBase + static_cast<UINT>(i),
                         to_wide(std::string(langs[i].display_name)).c_str());
            }
        }
    }

    HMENU build_language_popup() {
        HMENU m = ::CreatePopupMenu();
        fill_language_menu(m);
        return m;
    }

    void track_popup(HMENU m, POINT screen_pt) {
        apply_menu_state(m);
        ::TrackPopupMenu(m, TPM_RIGHTBUTTON, screen_pt.x, screen_pt.y, 0, hwnd_, nullptr);
        ::DestroyMenu(m);
    }

    void show_toolbar_context_menu(POINT pt) {
        HMENU m = ::CreatePopupMenu();
        menu_add(m, kCmdViewToolbar, L"顯示工具列");
        menu_add(m, kCmdViewToolbarLarge, L"大圖示");
        track_popup(m, pt);
    }

    void show_sidebar_context_menu(POINT pt) {
        POINT cpt = pt;
        ::ScreenToClient(side_hwnd_, &cpt);
        const LRESULT r = ::SendMessageW(side_hwnd_, LB_ITEMFROMPOINT, 0,
                                         MAKELPARAM(static_cast<WORD>(cpt.x), static_cast<WORD>(cpt.y)));
        if (HIWORD(r) == 0) {
            ::SendMessageW(side_hwnd_, LB_SETCURSEL, LOWORD(r), 0);
        }
        HMENU m = ::CreatePopupMenu();
        if (side_mode_ == SideMode::Workspace) {
            menu_add(m, kCmdSideOpen, L"開啟");
            menu_add(m, kCmdSideReveal, L"在檔案總管顯示");
            menu_add(m, kCmdSideCopyPath, L"複製路徑");
            menu_sep(m);
        } else if (side_mode_ == SideMode::DocList) {
            menu_add(m, kCmdSideOpen, L"切換到此文件");
            menu_sep(m);
        } else if (side_mode_ == SideMode::Functions) {
            menu_add(m, kCmdFuncSort, L"排序");
            menu_add(m, kCmdSideRefresh, L"重新載入");
            track_popup(m, pt);
            return;
        }
        menu_add(m, kCmdSideRefresh, L"重新整理");
        track_popup(m, pt);
    }

    std::optional<std::filesystem::path> sidebar_selected_path() const {
        const LRESULT sel = ::SendMessageW(side_hwnd_, LB_GETCURSEL, 0, 0);
        if (sel == LB_ERR || side_mode_ != SideMode::Workspace ||
            static_cast<std::size_t>(sel) >= side_tree_rows_.size()) {
            return std::nullopt;
        }
        return side_tree_rows_[static_cast<std::size_t>(sel)].path;
    }

    void show_results_context_menu(POINT pt) {
        POINT cpt = pt;
        ::ScreenToClient(bottom_hwnd_, &cpt);
        const LRESULT r = ::SendMessageW(bottom_hwnd_, LB_ITEMFROMPOINT, 0,
                                         MAKELPARAM(static_cast<WORD>(cpt.x), static_cast<WORD>(cpt.y)));
        if (HIWORD(r) == 0) {
            ::SendMessageW(bottom_hwnd_, LB_SETCURSEL, LOWORD(r), 0);
        }
        HMENU m = ::CreatePopupMenu();
        menu_add(m, kCmdResCopy, L"複製");
        menu_add(m, kCmdResCopyAll, L"全部複製");
        menu_add(m, kCmdResClear, L"全部清除");
        menu_sep(m);
        menu_add(m, kCmdResOpen, L"開啟");
        track_popup(m, pt);
    }

    std::wstring listbox_text(HWND lb, int idx) const {
        const LRESULT len = ::SendMessageW(lb, LB_GETTEXTLEN, static_cast<WPARAM>(idx), 0);
        if (len == LB_ERR) {
            return {};
        }
        std::wstring s(static_cast<std::size_t>(len) + 1, L'\0');
        ::SendMessageW(lb, LB_GETTEXT, static_cast<WPARAM>(idx), reinterpret_cast<LPARAM>(s.data()));
        s.resize(static_cast<std::size_t>(len));
        return s;
    }

    /// `row` is a results-list row; its item data holds hit index + 1 (0 = header row).
    void open_result_hit(std::size_t row) {
        const LRESULT data =
            ::SendMessageW(bottom_hwnd_, LB_GETITEMDATA, static_cast<WPARAM>(row), 0);
        if (data == LB_ERR || data <= 0) {
            return;
        }
        const std::size_t idx = static_cast<std::size_t>(data - 1);
        if (idx >= fif_hits_.size()) {
            return;
        }
        const auto hit = fif_hits_[idx];
        const int tab_no = idx < fif_hit_tab_.size() ? fif_hit_tab_[idx] : -1;
        if (tab_no >= 0 && static_cast<std::size_t>(tab_no) < tabs_.size()) {
            activate_tab(static_cast<std::size_t>(tab_no));
        } else {
            open_file_path(hit.path);
        }
        auto& tab = active_tab();
        const std::size_t line =
            std::min(hit.line > 0 ? (hit.line - 1) : 0, tab.buffer.line_count() - 1);
        const std::size_t len = idx < fif_hit_len_.size() ? fif_hit_len_[idx] : 0;
        const std::size_t c0 =
            std::min(t_line_to_char(tab, line) + (hit.col > 0 ? hit.col - 1 : 0),
                     t_char_length(tab));
        tab.buffer.set_selections(
            {Sel::range(c0, std::min(c0 + len, t_char_length(tab)))});
        ensure_line_visible(tab, line);
        ensure_caret_visible();
        sync_tabs_ui();
        ::SetFocus(active_canvas());
    }

    void handle_status_click(int part, bool right) {
        POINT pt{};
        ::GetCursorPos(&pt);
        switch (part) {
        case 0:
            if (right) {
                track_popup(build_language_popup(), pt);
            }
            break;
        case 2:
            if (!right) {
                handle_command(kCmdSearchGotoLine);
            }
            break;
        case 3:
            track_popup(build_eol_popup(), pt);
            break;
        case 4:
            track_popup(build_encoding_popup(), pt);
            break;
        case 5:
            if (!right) {
                overwrite_mode_ = !overwrite_mode_;
                update_status_bar();
            }
            break;
        default:
            break;
        }
    }

    // ---------------------------------------------------------------- themes / view options
    void load_view_options_from_settings() {
        auto& v = view_options();
        const Settings& s = settings_;
        v.show_whitespace = s.view_show_whitespace;
        v.show_eol = s.view_show_eol;
        v.show_indent_guides = s.view_show_indent_guides;
        v.show_wrap_symbol = s.view_show_wrap_symbol;
        v.show_bookmark_margin = s.view_show_bookmark_margin;
        v.show_fold_margin = s.view_show_fold_margin;
        v.highlight_current_line = s.view_highlight_current_line;
        v.smart_highlight = s.view_smart_highlight;
        v.brace_highlight = s.view_brace_highlight;
        v.edge_column = s.view_edge_column;
        v.caret_width = s.view_caret_width;
        v.overwrite_caret_underline = s.view_overwrite_caret_underline;
        v.auto_indent = s.view_auto_indent;
        v.auto_close_brackets = s.view_auto_close_brackets;
        v.auto_close_quotes = s.view_auto_close_quotes;
        v.smart_home = s.view_smart_home;
        v.scroll_beyond_last_line = s.view_scroll_beyond_last_line;
        v.tab_inserts_spaces = s.view_tab_inserts_spaces;
        v.multi_edit = s.view_multi_edit;
        v.line_spacing = s.view_line_spacing;
    }

    void store_view_options_to_settings() {
        const auto& v = view_options();
        Settings& s = settings_;
        s.view_show_whitespace = v.show_whitespace;
        s.view_show_eol = v.show_eol;
        s.view_show_indent_guides = v.show_indent_guides;
        s.view_show_wrap_symbol = v.show_wrap_symbol;
        s.view_show_bookmark_margin = v.show_bookmark_margin;
        s.view_show_fold_margin = v.show_fold_margin;
        s.view_highlight_current_line = v.highlight_current_line;
        s.view_smart_highlight = v.smart_highlight;
        s.view_brace_highlight = v.brace_highlight;
        s.view_edge_column = v.edge_column;
        s.view_caret_width = v.caret_width;
        s.view_overwrite_caret_underline = v.overwrite_caret_underline;
        s.view_auto_indent = v.auto_indent;
        s.view_auto_close_brackets = v.auto_close_brackets;
        s.view_auto_close_quotes = v.auto_close_quotes;
        s.view_smart_home = v.smart_home;
        s.view_scroll_beyond_last_line = v.scroll_beyond_last_line;
        s.view_tab_inserts_spaces = v.tab_inserts_spaces;
        s.view_multi_edit = v.multi_edit;
        s.view_line_spacing = v.line_spacing;
        s.editor_theme = editor_theme();
    }

    void commit_view_options() {
        apply_view_options();
        store_view_options_to_settings();
        invalidate_toolbar();
        refresh_doc_map();
    }

    /// Selects an editor theme; dark_mode follows the theme so both stay consistent.
    void apply_theme(int index) {
        const int idx = std::clamp(index, 0, editor_theme_count() - 1);
        settings_.dark_mode = editor::theme_at(idx).colors.is_dark;
        set_editor_theme(idx);
        settings_.editor_theme = idx;
        apply_frame_colors();
    }

    /// Toolbar moon/sun and 設定 → 深色模式: switch to the other variant of the same family.
    void toggle_dark_theme() {
        const int cur = editor_theme();
        int target = cur;
        if (!editor::theme_at(cur).colors.is_dark) {
            target = editor::theme_at(cur).dark_variant;
        } else {
            for (int i = 0; i < editor_theme_count(); ++i) {
                if (!editor::theme_at(i).colors.is_dark && editor::theme_at(i).dark_variant == cur) {
                    target = i;
                    break;
                }
            }
            if (target == cur) {
                target = 0;
            }
        }
        apply_theme(target);
    }

    /// Pushes the active theme's chrome colours to every frame part.
    void apply_frame_colors() {
        const auto& c = chrome();
        ::DeleteObject(frame_bg_brush_);
        ::DeleteObject(panel_bg_brush_);
        frame_bg_brush_ = ::CreateSolidBrush(frame_bg());
        panel_bg_brush_ = ::CreateSolidBrush(to_colorref(c.palette.background));
        apply_dark_titlebar();
        if (status_hwnd_ != nullptr) {
            // Dark themes paint the status bar themselves (status_subclass_proc).
            ::SendMessageW(status_hwnd_, SB_SETBKCOLOR, 0, static_cast<LPARAM>(CLR_DEFAULT));
        }
        if (doc_map_.hwnd() != nullptr) {
            doc_map_.set_colors(c);
        }
        if (hwnd_ != nullptr) {
            ::DrawMenuBar(hwnd_);
        }
        if (find_dialog_created_) {
            find_dialog_.set_dark(c.is_dark);
        }
        update_toolbar_theme_tooltip();
        invalidate_toolbar();
        invalidate_canvases();
        for (HWND h : {tab_hwnd_, side_hwnd_, bottom_hwnd_, inc_bar_, status_hwnd_, hwnd_}) {
            if (h != nullptr) {
                ::InvalidateRect(h, nullptr, TRUE);
            }
        }
        if (inc_bar_ != nullptr) {
            ::RedrawWindow(inc_bar_, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_ERASE);
        }
        refresh_doc_map();
    }

    /// Status bar painted from chrome() colours in dark themes; light themes keep the
    /// native look.
    static LRESULT CALLBACK status_subclass_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
        auto* self = reinterpret_cast<MainWindow*>(::GetWindowLongPtrW(h, GWLP_USERDATA));
        if (self == nullptr || self->status_old_proc_ == nullptr) {
            return ::DefWindowProcW(h, msg, wp, lp);
        }
        if (self->chrome().is_dark) {
            if (msg == WM_ERASEBKGND) {
                return 1;
            }
            if (msg == WM_PAINT) {
                PAINTSTRUCT ps{};
                HDC dc = ::BeginPaint(h, &ps);
                self->paint_dark_status(h, dc);
                ::EndPaint(h, &ps);
                return 0;
            }
        }
        return ::CallWindowProcW(self->status_old_proc_, h, msg, wp, lp);
    }

    void paint_dark_status(HWND h, HDC dc) {
        RECT rc{};
        ::GetClientRect(h, &rc);
        const COLORREF bg = RGB(0x2B, 0x30, 0x38);
        const COLORREF sep = RGB(0x45, 0x4B, 0x55);
        HBRUSH bgb = ::CreateSolidBrush(bg);
        ::FillRect(dc, &rc, bgb);
        ::DeleteObject(bgb);
        HFONT font = reinterpret_cast<HFONT>(::SendMessageW(h, WM_GETFONT, 0, 0));
        HGDIOBJ old_font = font != nullptr ? ::SelectObject(dc, font) : nullptr;
        ::SetBkMode(dc, TRANSPARENT);
        ::SetTextColor(dc, frame_fg());
        HBRUSH sepb = ::CreateSolidBrush(sep);
        const int parts = static_cast<int>(::SendMessageW(h, SB_GETPARTS, 0, 0));
        for (int i = 0; i < parts; ++i) {
            RECT pr{};
            ::SendMessageW(h, SB_GETRECT, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(&pr));
            const auto len = LOWORD(::SendMessageW(h, SB_GETTEXTLENGTHW, static_cast<WPARAM>(i), 0));
            std::wstring s(static_cast<std::size_t>(len) + 1, L'\0');
            ::SendMessageW(h, SB_GETTEXTW, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(s.data()));
            s.resize(len);
            RECT tr = pr;
            tr.left += dpi_scale(4);
            ::DrawTextW(dc, s.c_str(), static_cast<int>(s.size()), &tr,
                        DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX |
                            (i + 1 < parts ? DT_END_ELLIPSIS : 0U));
            if (i + 1 < parts) {
                RECT line{pr.right - 1, pr.top + 2, pr.right, pr.bottom - 2};
                ::FillRect(dc, &line, sepb);
            }
        }
        ::DeleteObject(sepb);
        if (old_font != nullptr) {
            ::SelectObject(dc, old_font);
        }
    }

    // ---- dark menu bar (undocumented UAH messages used by uxtheme for the menu bar)
    struct UahMenu {
        HMENU hmenu;
        HDC hdc;
        DWORD flags;
    };
    struct UahMenuItem {
        int position;
        DWORD metrics[8];
        DWORD popup_metrics[5];
    };
    struct UahDrawMenuItem {
        DRAWITEMSTRUCT dis;
        UahMenu um;
        UahMenuItem umi;
    };
    static constexpr UINT kWmUahDrawMenu = 0x0091;
    static constexpr UINT kWmUahDrawMenuItem = 0x0092;

    void uah_draw_menu_bar(const UahMenu& um) {
        MENUBARINFO mbi{};
        mbi.cbSize = sizeof(mbi);
        if (::GetMenuBarInfo(hwnd_, OBJID_MENU, 0, &mbi) == FALSE) {
            return;
        }
        RECT wr{};
        ::GetWindowRect(hwnd_, &wr);
        ::OffsetRect(&mbi.rcBar, -wr.left, -wr.top);
        ::FillRect(um.hdc, &mbi.rcBar, frame_bg_brush_);
    }

    void uah_draw_menu_item(UahDrawMenuItem& d) {
        wchar_t text[256]{};
        MENUITEMINFOW mii{};
        mii.cbSize = sizeof(mii);
        mii.fMask = MIIM_STRING;
        mii.dwTypeData = text;
        mii.cch = 255;
        ::GetMenuItemInfoW(d.um.hmenu, static_cast<UINT>(d.umi.position), TRUE, &mii);
        const UINT st = d.dis.itemState;
        COLORREF bg = frame_bg();
        COLORREF fg = frame_fg();
        if ((st & (ODS_HOTLIGHT | ODS_SELECTED)) != 0) {
            bg = RGB(0x3E, 0x45, 0x50);
        }
        if ((st & (ODS_GRAYED | ODS_DISABLED | ODS_INACTIVE)) != 0) {
            fg = RGB(0x80, 0x86, 0x8E);
        }
        HBRUSH b = ::CreateSolidBrush(bg);
        ::FillRect(d.um.hdc, &d.dis.rcItem, b);
        ::DeleteObject(b);
        ::SetBkMode(d.um.hdc, TRANSPARENT);
        ::SetTextColor(d.um.hdc, fg);
        UINT fmt = DT_CENTER | DT_SINGLELINE | DT_VCENTER;
        if ((st & ODS_NOACCEL) != 0) {
            fmt |= DT_HIDEPREFIX;
        }
        ::DrawTextW(d.um.hdc, text, -1, &d.dis.rcItem, fmt);
    }

    /// Covers the light 1px line Windows draws under the menu bar.
    void paint_menu_bar_underline() {
        if (!chrome().is_dark || ::GetMenu(hwnd_) == nullptr) {
            return;
        }
        RECT cr{};
        ::GetClientRect(hwnd_, &cr);
        ::MapWindowPoints(hwnd_, nullptr, reinterpret_cast<POINT*>(&cr), 2);
        RECT wr{};
        ::GetWindowRect(hwnd_, &wr);
        ::OffsetRect(&cr, -wr.left, -wr.top);
        RECT line = cr;
        line.bottom = line.top;
        line.top = line.top - 1;
        HDC dc = ::GetWindowDC(hwnd_);
        ::FillRect(dc, &line, frame_bg_brush_);
        ::ReleaseDC(hwnd_, dc);
    }

    COLORREF frame_bg() const noexcept {
        return chrome().is_dark ? RGB(0x21, 0x25, 0x2B) : RGB(0xF0, 0xF0, 0xF0);
    }
    COLORREF frame_fg() const noexcept {
        return chrome().is_dark ? RGB(0xD4, 0xD8, 0xDE) : RGB(0x00, 0x00, 0x00);
    }

    /// WM_CTLCOLOR* handler for sidebar, results list, incremental bar and status text.
    LRESULT ctl_color(HDC dc, HWND ctl) {
        const bool dark = chrome().is_dark;
        if (!dark) {
            return 0;
        }
        const bool is_panel = ctl == side_hwnd_ || ctl == bottom_hwnd_ || ctl == inc_edit_ ||
                              ctl == func_filter_edit_;
        ::SetTextColor(dc, frame_fg());
        ::SetBkColor(dc, is_panel ? to_colorref(chrome().palette.background) : frame_bg());
        return reinterpret_cast<LRESULT>(is_panel ? panel_bg_brush_ : frame_bg_brush_);
    }

    // ---------------------------------------------------------------- hash tools
    void run_hash_command(UINT id) {
        static constexpr hash::Algorithm kAlgos[] = {hash::Algorithm::Md5, hash::Algorithm::Sha1,
                                                     hash::Algorithm::Sha256,
                                                     hash::Algorithm::Sha512};
        const UINT k = id - kCmdHashMd5Gen;
        const hash::Algorithm algo = kAlgos[k / 3];
        const UINT op = k % 3;  // 0 產生…, 1 從檔案產生…, 2 複製到剪貼簿
        const std::string sel = tabs_.empty() || active_tab().hex_mode ? std::string{}
                                                                       : selected_text_utf8();
        if (op == 0) {
            show_hash_dialog(hwnd_, algo, to_wide(sel), false);
        } else if (op == 1) {
            show_hash_dialog(hwnd_, algo, L"", true);
        } else {
            if (sel.empty()) {
                ::MessageBeep(MB_ICONWARNING);
                return;
            }
            const std::string digest = hash::hex_digest(algo, std::string_view(sel));
            set_clipboard_utf8(digest);
            const std::wstring msg = to_wide(hash::algorithm_name(algo)) + L" 已複製到剪貼簿: " +
                                     to_wide(digest);
            ::SendMessageW(status_hwnd_, SB_SETTEXTW, 0, reinterpret_cast<LPARAM>(msg.c_str()));
            status_texts_[0] = msg;
        }
        ::SetFocus(active_canvas());
    }

    // ---------------------------------------------------------------- document map
    void create_doc_map() {
        if (!doc_map_.create(hwnd_, hinst_)) {
            return;
        }
        editor::DocumentMapView::Source src;
        src.line_count = [this]() -> std::size_t {
            return tabs_.empty() || active_tab().hex_mode ? 0 : active_tab().buffer.line_count();
        };
        src.line_text = [this](std::size_t line) -> std::string {
            if (tabs_.empty() || line >= active_tab().buffer.line_count()) {
                return {};
            }
            return std::string(active_tab().buffer.line_text(line));
        };
        src.line_tokens = [this](std::size_t, std::string_view text) {
            return highlight::tokenize_line(tabs_.empty() ? "plain" : active_tab().language, text);
        };
        src.first_visible_line = [this]() -> std::size_t {
            return tabs_.empty() ? 0 : active_tab().top_line;
        };
        src.visible_line_count = [this]() -> std::size_t {
            return static_cast<std::size_t>(std::max(1, visible_line_count(active_canvas())));
        };
        src.scroll_to = [this](std::size_t top) {
            if (tabs_.empty()) {
                return;
            }
            auto& t = active_tab();
            t.top_line = std::min(top, t.buffer.line_count() - 1);
            update_scrollbars();
            invalidate_canvases();
            refresh_doc_map();
        };
        doc_map_.set_source(std::move(src));
        doc_map_.set_colors(chrome());
    }

    void refresh_doc_map() const noexcept {
        if (doc_map_.hwnd() != nullptr && settings_.show_doc_map) {
            doc_map_.refresh();
        }
    }

    // ---------------------------------------------------------------- pass 2b-1: text APIs
    /// Replaces the whole document as one undoable edit (keeps the caret where possible).
    void replace_whole_text(DocumentTab& tab, const std::string& out) {
        if (out == tab.buffer.text()) {
            return;
        }
        const Sel ps = tab.buffer.selections()[tab.buffer.primary_selection()];
        tab.buffer.apply_edits({TextEdit{0, t_char_length(tab), out}}, EditKind::Other);
        const std::size_t p = std::min(ps.head, t_char_length(tab));
        tab.buffer.set_selections({Sel::caret(p)});
    }

    void apply_line_result(DocumentTab& tab, const lineops::LineEditResult& r) {
        if (!r.changed()) {
            return;
        }
        tab.buffer.apply_edits(r.edits, EditKind::Other);
        tab.buffer.set_selections({r.selection});
        ensure_caret_visible();
        sync_tabs_ui();
    }

    lineops::LineRange primary_line_range(const DocumentTab& tab) const {
        return lineops::lines_of_selection(tab.buffer,
                                           tab.buffer.selections()[tab.buffer.primary_selection()]);
    }

    /// 轉換大小寫: converts every non-empty selection, one undo step, selections preserved.
    void convert_case(const std::function<std::string(std::string_view)>& fn) {
        if (tabs_.empty() || active_tab().hex_mode) {
            return;
        }
        auto& tab = active_tab();
        std::vector<SelEdit> edits;
        const std::string& text = tab.buffer.text();
        for (const Sel& s : tab.buffer.selections()) {
            if (s.is_empty()) {
                continue;  // Notepad++: no selection = nothing converted
            }
            const std::size_t b0 = utf8::char_to_byte(text, s.start());
            const std::size_t b1 = utf8::char_to_byte(text, s.end());
            SelEdit e;
            e.start = s.start();
            e.end = s.end();
            e.text = fn(std::string_view(text).substr(b0, b1 - b0));
            const std::size_t n = utf8::char_count(e.text);
            const bool forward = s.head >= s.anchor;
            e.anchor = forward ? 0 : n;
            e.caret = forward ? n : 0;
            edits.push_back(std::move(e));
        }
        if (edits.empty()) {
            return;
        }
        apply_selection_edits(tab, std::move(edits), EditKind::Other);
        sync_tabs_ui();
    }

    /// Sorting / line cleanup: the selected lines when the selection spans several lines,
    /// otherwise the whole document (Notepad++ behaviour).
    void transform_lines_or_document(const std::function<std::string(std::string_view)>& fn) {
        if (tabs_.empty() || active_tab().hex_mode) {
            return;
        }
        auto& tab = active_tab();
        const auto range = primary_line_range(tab);
        if (range.last > range.first) {
            const std::size_t c0 = t_line_to_char(tab, range.first);
            const std::size_t c1 =
                t_line_to_char(tab, range.last) + utf8::char_count(tab.buffer.line_text(range.last));
            const std::string& text = tab.buffer.text();
            const std::size_t b0 = utf8::char_to_byte(text, c0);
            const std::size_t b1 = utf8::char_to_byte(text, c1);
            std::string out = fn(std::string_view(text).substr(b0, b1 - b0));
            // The block excludes its final line break; drop one a function may have appended.
            if (!out.empty() && out.back() == '\n') {
                out.pop_back();
                if (!out.empty() && out.back() == '\r') {
                    out.pop_back();
                }
            }
            if (out == text.substr(b0, b1 - b0)) {
                return;
            }
            tab.buffer.apply_edits({TextEdit{c0, c1, out}}, EditKind::Other);
            tab.buffer.set_selections({Sel::range(c0, c0 + utf8::char_count(out))});
        } else {
            replace_whole_text(tab, fn(tab.buffer.text()));
        }
        ensure_caret_visible();
        sync_tabs_ui();
    }

    void sort_lines_cmd(textops::LineSort mode) {
        const auto seed = static_cast<std::uint32_t>(::GetTickCount());
        transform_lines_or_document(
            [mode, seed](std::string_view s) { return textops::sort_lines(s, mode, seed); });
    }

    /// 切換/設定/取消單行註解 (0 toggle, 1 set, 2 remove).
    void line_comment_cmd(int op) {
        if (tabs_.empty() || active_tab().hex_mode) {
            return;
        }
        auto& tab = active_tab();
        const auto cs = lineops::comment_style_for(tab.language);
        if (cs.empty()) {
            ::MessageBeep(MB_ICONWARNING);
            return;
        }
        const auto range = primary_line_range(tab);
        apply_line_result(tab, op == 0   ? lineops::toggle_line_comment(tab.buffer, range, cs)
                               : op == 1 ? lineops::set_line_comment(tab.buffer, range, cs)
                                         : lineops::remove_line_comment(tab.buffer, range, cs));
    }

    void block_comment_cmd(bool comment) {
        if (tabs_.empty() || active_tab().hex_mode) {
            return;
        }
        auto& tab = active_tab();
        const auto cs = lineops::comment_style_for(tab.language);
        if (!cs.has_block()) {
            ::MessageBeep(MB_ICONWARNING);
            return;
        }
        const Sel s = tab.buffer.selections()[tab.buffer.primary_selection()];
        apply_line_result(tab, comment ? lineops::block_comment(tab.buffer, s.start(), s.end(), cs)
                                       : lineops::block_uncomment(tab.buffer, s.start(), s.end(), cs));
    }

    /// Width used by 分割行: the edge column when set, else the visible text width.
    std::size_t split_width() {
        if (view_opts_.edge_column > 0) {
            return static_cast<std::size_t>(view_opts_.edge_column);
        }
        RECT rc{};
        ::GetClientRect(active_canvas(), &rc);
        const int w = rc.right - text_origin_x(active_tab()) - dpi_scale(4);
        return static_cast<std::size_t>(std::max(10, w / std::max(1, char_w_)));
    }

    void status_message(const std::wstring& msg) {
        ::SendMessageW(status_hwnd_, SB_SETTEXTW, 0, reinterpret_cast<LPARAM>(msg.c_str()));
        status_texts_[0] = msg;
    }

    /// 計數 — number of matches of `pattern` in the active document.
    std::size_t count_in_document(const std::string& pattern, const search::SearchOptions& opts) {
        if (tabs_.empty() || active_tab().hex_mode || pattern.empty()) {
            return 0;
        }
        const auto q = compile_buffer_query(pattern, opts);
        return search::count_matches(q, active_tab().buffer.text());
    }

    /// 標記全部 — marks every match (mark style 1); optionally bookmarks the matching lines.
    std::size_t mark_all_matches(const std::string& pattern, const search::SearchOptions& opts,
                                 bool bookmark_lines) {
        if (tabs_.empty() || active_tab().hex_mode || pattern.empty()) {
            return 0;
        }
        auto& tab = active_tab();
        const auto q = compile_buffer_query(pattern, opts);
        const std::string& text = tab.buffer.text();
        const auto hits = search::find_all(q, text);
        auto& st = refresh_fold_cache(tab);
        refresh_marks(tab);
        auto& ranges = st.mark_ranges[0];
        for (const auto& h : hits) {
            if (h.end > h.start) {
                ranges.emplace_back(utf8::byte_to_char(text, h.start),
                                    utf8::byte_to_char(text, h.end));
            }
        }
        std::sort(ranges.begin(), ranges.end());
        if (bookmark_lines) {
            for (const std::size_t l : search::matching_lines(q, text)) {
                tab.bookmarks.insert(l);
            }
        }
        invalidate_canvases();
        return hits.size();
    }

    /// 在選取範圍內全部取代 — returns the number of replacements.
    std::size_t replace_in_selection(const std::string& pattern, const std::string& replacement,
                                     const search::SearchOptions& opts) {
        if (tabs_.empty() || active_tab().hex_mode || pattern.empty()) {
            return 0;
        }
        auto& tab = active_tab();
        const Sel s = tab.buffer.selections()[tab.buffer.primary_selection()];
        if (s.is_empty()) {
            return 0;
        }
        const auto q = compile_buffer_query(pattern, opts);
        const std::string& text = tab.buffer.text();
        const std::size_t b0 = utf8::char_to_byte(text, s.start());
        const std::size_t b1 = utf8::char_to_byte(text, s.end());
        const auto res = search::replace_all_in_range(q, text, b0, b1,
                                                      effective_replacement(replacement, opts),
                                                      opts.use_regex);
        if (res.replacements == 0) {
            return 0;
        }
        // Only the selected range changed: replace exactly that span.
        const std::size_t c0 = s.start();
        const std::string piece = res.text.substr(b0, res.range_end - b0);
        tab.buffer.apply_edits({TextEdit{c0, s.end(), piece}}, EditKind::Other);
        tab.buffer.set_selections({Sel::range(c0, c0 + utf8::char_count(piece))});
        sync_tabs_ui();
        return res.replacements;
    }

    /// 在目前文件 / 所有已開啟的文件中尋找全部 → bottom results panel, Notepad++ layout.
    std::size_t find_all_in_documents(const std::string& pattern, const search::SearchOptions& opts,
                                      bool all_open) {
        if (pattern.empty() || tabs_.empty()) {
            return 0;
        }
        const auto q = compile_buffer_query(pattern, opts);
        std::vector<std::size_t> docs;
        if (all_open) {
            for (std::size_t i = 0; i < tabs_.size(); ++i) {
                docs.push_back(i);
            }
        } else {
            docs.push_back(active_index());
        }
        struct Row {
            std::wstring text;
            LPARAM data;
        };
        std::vector<Row> rows;
        fif_hits_.clear();
        fif_hit_tab_.clear();
        fif_hit_len_.clear();
        std::size_t total = 0;
        std::size_t files = 0;
        for (const std::size_t ti : docs) {
            const auto& t = tabs_[ti];
            if (t.hex_mode) {
                continue;
            }
            const std::string& text = t.buffer.text();
            const auto hits = search::find_all(q, text);
            if (hits.empty()) {
                continue;
            }
            ++files;
            total += hits.size();
            const std::wstring name = t.path.empty() ? t.tab_title() : t.path.wstring();
            rows.push_back({L"  " + name + L" (" + std::to_wstring(hits.size()) + L" 個結果)", 0});
            for (const auto& h : hits) {
                const std::size_t c0 = utf8::byte_to_char(text, h.start);
                const std::size_t c1 = utf8::byte_to_char(text, h.end);
                const std::size_t line = t.buffer.char_to_line(c0);
                search::FileHit fh;
                fh.path = t.path;
                fh.line = line + 1;
                fh.col = c0 - t.buffer.line_to_char(line) + 1;
                fif_hits_.push_back(fh);
                fif_hit_tab_.push_back(static_cast<int>(ti));
                fif_hit_len_.push_back(c1 - c0);
                rows.push_back({L"    行 " + std::to_wstring(line + 1) + L": " +
                                    to_wide(t.buffer.line_text(line)),
                                static_cast<LPARAM>(fif_hits_.size())});
            }
        }
        ::SendMessageW(bottom_hwnd_, LB_RESETCONTENT, 0, 0);
        const std::wstring header = L"搜尋 \"" + to_wide(pattern) + L"\" (在 " +
                                    std::to_wstring(files) + L" 個檔案中找到 " +
                                    std::to_wstring(total) + L" 個結果)";
        ::SendMessageW(bottom_hwnd_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(header.c_str()));
        for (const auto& r : rows) {
            const LRESULT at = ::SendMessageW(bottom_hwnd_, LB_ADDSTRING, 0,
                                              reinterpret_cast<LPARAM>(r.text.c_str()));
            ::SendMessageW(bottom_hwnd_, LB_SETITEMDATA, static_cast<WPARAM>(at), r.data);
        }
        if (!show_bottom_panel_) {
            show_bottom_panel_ = true;
            layout_children();
        }
        return total;
    }

    /// Dispatches the pass 2b-1 commands; false when `id` is not one of them.
    bool handle_text_command(UINT id) {
        if (tabs_.empty()) {
            return false;
        }
        auto& tab = active_tab();
        using textops::LineSort;
        const std::string needle = to_utf8(find_buf_);
        const auto opts = current_search_options();
        try {
            switch (id) {
            case kCmdEditUpper: convert_case(textops::to_upper); return true;
            case kCmdEditLower: convert_case(textops::to_lower); return true;
            case kCmdEditProperCase: convert_case(textops::proper_case); return true;
            case kCmdCaseProperBlend: convert_case(textops::proper_case_blend); return true;
            case kCmdEditSentenceCase: convert_case(textops::sentence_case); return true;
            case kCmdCaseSentenceBlend: convert_case(textops::sentence_case_blend); return true;
            case kCmdEditInvertCase: convert_case(textops::invert_case); return true;
            case kCmdEditRandomCase: {
                const auto seed = static_cast<std::uint32_t>(::GetTickCount());
                convert_case([seed](std::string_view s) { return textops::random_case(s, seed); });
                return true;
            }
            case kCmdEditSplitLines:
                if (!tab.hex_mode) {
                    apply_line_result(tab, lineops::split_lines(tab.buffer, primary_line_range(tab),
                                                                split_width(), settings_.tab_width));
                }
                return true;
            case kCmdEditJoinLines:
                if (!tab.hex_mode) {
                    apply_line_result(tab, lineops::join_lines(tab.buffer, primary_line_range(tab)));
                }
                return true;
            case kCmdEditBlankAbove:
            case kCmdEditBlankBelow:
                if (!tab.hex_mode) {
                    const std::size_t line = t_char_to_line(tab, 
                        tab.buffer.selections()[tab.buffer.primary_selection()].head);
                    apply_line_result(tab, id == kCmdEditBlankAbove
                                               ? lineops::insert_blank_line_above(tab.buffer, line)
                                               : lineops::insert_blank_line_below(tab.buffer, line));
                }
                return true;
            case kCmdEditDupLine: {
                if (tab.hex_mode) {
                    return true;
                }
                const Sel s = tab.buffer.selections()[tab.buffer.primary_selection()];
                apply_line_result(tab, lineops::duplicate_lines(tab.buffer, primary_line_range(tab), s));
                return true;
            }
            case kCmdXfSortAsc: sort_lines_cmd(LineSort::LexicographicAscending); return true;
            case kCmdXfSortDesc: sort_lines_cmd(LineSort::LexicographicDescending); return true;
            case kCmdEditSortCiAsc: sort_lines_cmd(LineSort::CaseInsensitiveAscending); return true;
            case kCmdLineSortCiDesc: sort_lines_cmd(LineSort::CaseInsensitiveDescending); return true;
            case kCmdEditSortLenAsc: sort_lines_cmd(LineSort::LengthAscending); return true;
            case kCmdLineSortLenDesc: sort_lines_cmd(LineSort::LengthDescending); return true;
            case kCmdLineSortIntAsc: sort_lines_cmd(LineSort::IntegerAscending); return true;
            case kCmdLineSortIntDesc: sort_lines_cmd(LineSort::IntegerDescending); return true;
            case kCmdLineSortDotAsc: sort_lines_cmd(LineSort::DecimalDotAscending); return true;
            case kCmdLineSortDotDesc: sort_lines_cmd(LineSort::DecimalDotDescending); return true;
            case kCmdLineSortCommaAsc: sort_lines_cmd(LineSort::DecimalCommaAscending); return true;
            case kCmdLineSortCommaDesc: sort_lines_cmd(LineSort::DecimalCommaDescending); return true;
            case kCmdLineSortRandom: sort_lines_cmd(LineSort::Random); return true;
            case kCmdXfReverse:
                transform_lines_or_document([](std::string_view s) {
                    return textops::reorder_lines(s, textops::LineOrder::Reverse);
                });
                return true;
            case kCmdXfSortNatural:
                transform_lines_or_document([](std::string_view s) {
                    return textops::reorder_lines(s, textops::LineOrder::Natural);
                });
                return true;
            case kCmdXfUnique: transform_lines_or_document(textops::unique_lines); return true;
            case kCmdLineRemoveConsecDup:
                transform_lines_or_document(textops::remove_consecutive_duplicate_lines);
                return true;
            case kCmdXfDelEmpty:
                transform_lines_or_document(
                    [](std::string_view s) { return textops::delete_empty_lines(s, true); });
                return true;
            case kCmdEditToggleComment: line_comment_cmd(0); return true;
            case kCmdCommentSet: line_comment_cmd(1); return true;
            case kCmdCommentRemove: line_comment_cmd(2); return true;
            case kCmdEditBlockComment: block_comment_cmd(true); return true;
            case kCmdEditBlockUncomment: block_comment_cmd(false); return true;
            case kCmdWsEolToSpace: transform_document(textops::eol_to_space); return true;
            case kCmdWsTrimEolToSpace:
                transform_document(textops::trim_both_and_eol_to_space);
                return true;
            case kCmdWsLeadingSpaceToTab:
                transform_document([this](std::string_view s) {
                    return textops::leading_spaces_to_tabs(s, settings_.tab_width);
                });
                return true;
            case kCmdSearchToggleExtended:
                search_extended_ = !search_extended_;
                return true;
            case kCmdSearchToggleDotNl:
                search_dot_nl_ = !search_dot_nl_;
                return true;
            case kCmdSearchMarkLinesOpt:
                mark_bookmarks_lines_ = !mark_bookmarks_lines_;
                return true;
            case kCmdFuncSort:
                func_sorted_ = !func_sorted_;
                if (side_mode_ == SideMode::Functions) {
                    fill_function_list();
                }
                return true;
            case kCmdSearchCount: {
                const std::size_t n = count_in_document(needle, opts);
                const std::wstring msg = L"計數：" + std::to_wstring(n) + L" 個符合項目。";
                ::MessageBoxW(hwnd_, msg.c_str(), L"計數", MB_ICONINFORMATION | MB_OK);
                return true;
            }
            case kCmdSearchMarkAll: {
                const std::size_t n = mark_all_matches(needle, opts, mark_bookmarks_lines_);
                status_message(L"已標記 " + std::to_wstring(n) + L" 個符合項目");
                return true;
            }
            case kCmdSearchReplaceInSel: {
                const std::size_t n = replace_in_selection(needle, to_utf8(replace_buf_), opts);
                const std::wstring msg = L"在選取範圍內取代了 " + std::to_wstring(n) + L" 處。";
                ::MessageBoxW(hwnd_, msg.c_str(), L"取代", MB_ICONINFORMATION | MB_OK);
                return true;
            }
            case kCmdSearchFindAllCurrent:
            case kCmdSearchFindAllOpen:
                find_all_in_documents(needle, opts, id == kCmdSearchFindAllOpen);
                return true;
            case kCmdSearchMark:
                open_find_dialog(dialogs::FindTab::Mark);
                return true;
            case kCmdViewSummary:
                show_summary_dialog();
                return true;
            case kCmdEditColumnEditor:
                show_column_editor_dialog();
                return true;
            case kCmdSetShortcuts:
                show_shortcut_mapper_dialog();
                return true;
            case kCmdWinWindows:
                show_windows_list_dialog();
                return true;
            case kCmdSetPrefs:
                show_preferences_dialog();
                return true;
            case kCmdEditAutoComplete:
                show_autocomplete(true);
                return true;
            default:
                return false;
            }
        } catch (const std::exception& e) {
            ::MessageBoxW(hwnd_, to_wide(e.what()).c_str(), L"搜尋錯誤", MB_ICONWARNING | MB_OK);
            return true;
        }
    }

    /// Frame-level commands; returns false when the id belongs to the legacy handler.
    bool handle_frame_command(UINT id) {
        auto& tab = active_tab();
        const std::size_t cur = active_index();
        if (id >= kCmdLangBase && id < kCmdLangBase + language_command_count()) {
            tab.language = std::string(highlight::languages()[id - kCmdLangBase].id);
            sync_tabs_ui();
            return true;
        }
        if (id >= kCmdRecentBase && id < kCmdRecentBase + kMaxRecentFiles) {
            const std::size_t k = id - kCmdRecentBase;
            if (k < settings_.recent_files.size()) {
                const std::filesystem::path p(to_wide(settings_.recent_files[k]));
                std::error_code ec;
                if (std::filesystem::is_regular_file(p, ec)) {
                    open_file_path(p);
                } else if (::MessageBoxW(hwnd_, (L"檔案不存在：\n" + p.wstring() +
                                                 L"\n\n是否從清單中移除？").c_str(),
                                         L"最近開啟的檔案", MB_YESNO | MB_ICONWARNING) == IDYES) {
                    settings_.recent_files.erase(settings_.recent_files.begin() +
                                                 static_cast<std::ptrdiff_t>(k));
                    rebuild_recent_menu();
                }
            }
            return true;
        }
        if (id >= kCmdWinDocBase && id < kCmdWinDocBase + kMaxWindowMenuDocs) {
            activate_tab(id - kCmdWinDocBase);
            sync_tabs_ui();
            ::SetFocus(active_canvas());
            return true;
        }
        if (id >= kCmdMacroBase && id < kCmdMacroBase + kMaxMacros) {
            const std::size_t k = id - kCmdMacroBase;
            if (k < settings_.macros.size()) {
                const std::string& entry = settings_.macros[k];
                const std::size_t tabpos = entry.find('\t');
                if (tabpos != std::string::npos) {
                    play_macro(split_macro(std::string_view{entry}.substr(tabpos + 1)));
                }
            }
            return true;
        }
        if (id > kCmdFoldLevelBase && id <= kCmdFoldLevelBase + 8) {
            fold_level(static_cast<int>(id - kCmdFoldLevelBase), true);
            return true;
        }
        if (id > kCmdUnfoldLevelBase && id <= kCmdUnfoldLevelBase + 8) {
            fold_level(static_cast<int>(id - kCmdUnfoldLevelBase), false);
            return true;
        }
        if (id > kCmdMarkClearBase && id <= kCmdMarkClearBase + 5) {
            clear_marks(static_cast<int>(id - kCmdMarkClearBase));
            return true;
        }
        if (id >= kCmdMarkNextBase && id <= kCmdMarkNextBase + 5) {
            goto_next_mark(static_cast<int>(id - kCmdMarkNextBase), true);
            return true;
        }
        if (id >= kCmdMarkPrevBase && id <= kCmdMarkPrevBase + 5) {
            goto_next_mark(static_cast<int>(id - kCmdMarkPrevBase), false);
            return true;
        }
        if (id >= kCmdThemeBase && id < kCmdThemeBase + static_cast<UINT>(editor_theme_count())) {
            apply_theme(static_cast<int>(id - kCmdThemeBase));
            return true;
        }
        if (handle_text_command(id)) {
            return true;
        }
        if (id >= kCmdHashMd5Gen && id <= kCmdHashSha512Copy) {
            run_hash_command(id);
            return true;
        }
        if (id >= kCmdEditStyle1 && id <= kCmdEditStyle5) {
            const std::size_t n = mark_all_occurrences(static_cast<int>(id - kCmdEditStyle1) + 1);
            const std::wstring s = L"已標記 " + std::to_wstring(n) + L" 個相符項目";
            ::SendMessageW(status_hwnd_, SB_SETTEXTW, 0, reinterpret_cast<LPARAM>(s.c_str()));
            status_texts_[0] = s;
            return true;
        }

        auto& vo = view_opts_;
        switch (id) {
        case kCmdFileNew:
            add_new_tab();
            return true;
        case kCmdViewShowWs:
            vo.show_whitespace = !vo.show_whitespace;
            commit_view_options();
            return true;
        case kCmdViewShowEol:
            vo.show_eol = !vo.show_eol;
            commit_view_options();
            return true;
        case kCmdViewShowAll: {
            const bool on = !(vo.show_whitespace && vo.show_eol);
            vo.show_whitespace = on;
            vo.show_eol = on;
            commit_view_options();
            return true;
        }
        case kCmdViewShowIndent:
            vo.show_indent_guides = !vo.show_indent_guides;
            commit_view_options();
            return true;
        case kCmdViewShowWrapSym:
            vo.show_wrap_symbol = !vo.show_wrap_symbol;
            commit_view_options();
            return true;
        case kCmdViewFoldAll:
            fold_all();
            return true;
        case kCmdViewUnfoldAll:
            unfold_all();
            return true;
        case kCmdViewFoldCurrent:
            fold_current(true);
            return true;
        case kCmdViewUnfoldCurrent:
            fold_current(false);
            return true;
        case kCmdViewToggleFold: {
            const Sel ps = tab.buffer.selections()[tab.buffer.primary_selection()];
            toggle_fold_at_line(t_char_to_line(tab, ps.head));
            return true;
        }
        case kCmdEditHideLines:
            hide_selected_lines();
            return true;
        case kCmdEditShowHiddenLines:
            show_all_hidden_lines();
            return true;
        case kCmdEditMoveLineUp:
            move_lines(true);
            return true;
        case kCmdEditMoveLineDown:
            move_lines(false);
            return true;
        case kCmdEditIndent:
        case kCmdEditOutdent:
            if (!tab.hex_mode) {
                indent_selected_lines(tab, id == kCmdEditIndent);
                sync_tabs_ui();
            }
            return true;
        case kCmdEditClearStyles:
            clear_marks(0);
            return true;
        case kCmdEditColumnModeHelp:
            ::MessageBoxW(hwnd_,
                          L"直行模式 (矩形選取)：\n\n"
                          L"  Alt + 滑鼠拖曳\t以矩形範圍選取文字\n"
                          L"  Alt + Shift + 方向鍵\t以鍵盤延伸矩形選取\n"
                          L"  Ctrl + 滑鼠點選\t新增插入點 (多重編輯)\n\n"
                          L"在矩形選取或多個插入點時輸入文字，會同時寫入每一行。",
                          L"直行模式說明", MB_ICONINFORMATION | MB_OK);
            return true;
        case kCmdViewZoomIn:
            zoom_by(1);
            return true;
        case kCmdViewZoomOut:
            zoom_by(-1);
            return true;
        case kCmdViewDark:
            toggle_dark_theme();
            return true;
        case kCmdViewWordWrap:
            settings_.word_wrap = !settings_.word_wrap;
            ensure_caret_visible();
            sync_tabs_ui();
            refresh_doc_map();
            return true;
        case kCmdViewDocMap:
            settings_.show_doc_map = !settings_.show_doc_map;
            layout_children();
            refresh_doc_map();
            return true;
        case kCmdFileSave:
            save_tab_at(cur, false);
            return true;
        case kCmdFileSaveAs:
            save_tab_at(cur, true);
            return true;
        case kCmdFileSaveAll:
            for (std::size_t i = 0; i < tabs_.size(); ++i) {
                if (tabs_[i].is_dirty() && !save_tab_at(i, false)) {
                    break;
                }
            }
            return true;
        case kCmdFileReload:
            reload_tab(cur, true);
            return true;
        case kCmdFileRename:
            cmd_rename();
            return true;
        case kCmdFileCloseTab:
            close_tab_at(cur, true);
            sync_tabs_ui();
            return true;
        case kCmdFileCloseAll:
            close_tabs_where([](std::size_t) { return true; });
            return true;
        case kCmdFileCloseOthers:
            close_others_than(cur);
            return true;
        case kCmdFileCloseLeft:
            close_tabs_where([cur](std::size_t k) { return k < cur; });
            return true;
        case kCmdFileCloseRight:
            close_tabs_where([cur](std::size_t k) { return k > cur; });
            return true;
        case kCmdFileCloseUnchanged: {
            for (std::size_t k = tabs_.size(); k-- > 0;) {
                if (k < tabs_.size() && !tabs_[k].is_dirty()) {
                    close_tab_at(k, false);
                }
            }
            sync_tabs_ui();
            return true;
        }
        case kCmdFileRecycle:
            cmd_recycle();
            return true;
        case kCmdFilePrint:
            print_active_tab();
            return true;
        case kCmdFileOpenFolder:
        case kCmdRunExplorer:
            open_in_explorer(tab.path);
            return true;
        case kCmdFileOpenCmd:
            open_cmd_at(tab.path);
            return true;
        case kCmdFileCopyPath:
            set_clipboard_utf8(path_utf8(tab.path));
            return true;
        case kCmdFileCopyName:
            set_clipboard_utf8(path_utf8(tab.path.filename()));
            return true;
        case kCmdFileCopyDir:
            set_clipboard_utf8(path_utf8(tab.path.parent_path()));
            return true;
        case kCmdFileRestoreClosed:
            while (!closed_paths_.empty()) {
                const auto p = closed_paths_.back();
                closed_paths_.pop_back();
                std::error_code ec;
                if (std::filesystem::is_regular_file(p, ec)) {
                    open_file_path(p);
                    break;
                }
            }
            return true;
        case kCmdFileOpenAllRecent: {
            const auto list = settings_.recent_files;
            for (const auto& s : list) {
                const std::filesystem::path p(to_wide(s));
                std::error_code ec;
                if (std::filesystem::is_regular_file(p, ec)) {
                    open_file_path(p);
                }
            }
            return true;
        }
        case kCmdFileClearRecent:
            settings_.recent_files.clear();
            rebuild_recent_menu();
            return true;
        case kCmdFileExit:
            ::PostMessageW(hwnd_, WM_CLOSE, 0, 0);
            return true;
        case kCmdEditInsertDateShort:
            insert_date_time(false);
            return true;
        case kCmdEditInsertDateLong:
            insert_date_time(true);
            return true;
        case kCmdEditToggleReadOnly:
            tab.read_only = !tab.read_only;
            sync_tabs_ui();
            ::InvalidateRect(tab_hwnd_, nullptr, FALSE);
            return true;
        case kCmdEditClearReadOnlyAttr: {
            const DWORD attrs = ::GetFileAttributesW(tab.path.c_str());
            if (attrs != INVALID_FILE_ATTRIBUTES) {
                ::SetFileAttributesW(tab.path.c_str(),
                                     attrs & ~static_cast<DWORD>(FILE_ATTRIBUTE_READONLY));
            }
            tab.read_only = false;
            sync_tabs_ui();
            return true;
        }
        case kCmdEditTrimBoth:
            transform_document(textops::trim_both);
            return true;
        case kCmdEditBeginEndSelect: {
            const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
            if (!begin_select_anchor_.has_value()) {
                begin_select_anchor_ = sel.head;
            } else {
                tab.buffer.set_selections(
                    {Sel::range(std::min(*begin_select_anchor_, t_char_length(tab)), sel.head)});
                begin_select_anchor_.reset();
                sync_tabs_ui();
            }
            return true;
        }
        case kCmdEditOpenFileAtCaret: {
            std::string tok = selected_text_utf8();
            if (tok.empty()) {
                tok = token_at_caret(true);
            }
            if (tok.empty()) {
                return true;
            }
            std::filesystem::path p(to_wide(tok));
            if (p.is_relative() && !tab.path.empty()) {
                p = tab.path.parent_path() / p;
            }
            std::error_code ec;
            if (std::filesystem::is_regular_file(p, ec)) {
                open_file_path(p);
            } else {
                ::MessageBoxW(hwnd_, (L"找不到檔案：\n" + p.wstring()).c_str(), L"開啟檔案",
                              MB_ICONWARNING | MB_OK);
            }
            return true;
        }
        case kCmdEditSearchWeb: {
            std::string q = selected_text_utf8();
            if (q.empty()) {
                q = token_at_caret(false);
            }
            std::string enc;
            for (const char ch : q) {
                const auto c = static_cast<unsigned char>(ch);
                if (std::isalnum(c) != 0 || c == '-' || c == '_' || c == '.' || c == '~') {
                    enc.push_back(ch);
                } else {
                    char buf[4]{};
                    std::snprintf(buf, sizeof(buf), "%%%02X", static_cast<unsigned>(c));
                    enc += buf;
                }
            }
            const std::wstring url = L"https://www.google.com/search?q=" + to_wide(enc);
            ::ShellExecuteW(hwnd_, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            return true;
        }
        case kCmdSearchFindPrev:
            run_find_next(false);
            return true;
        case kCmdSearchSelFindNext:
            find_selected(true);
            return true;
        case kCmdSearchSelFindPrev:
            find_selected(false);
            return true;
        case kCmdSearchIncremental:
            show_incremental_bar(inc_bar_ == nullptr || ::IsWindowVisible(inc_bar_) == 0);
            return true;
        case kCmdIncNext:
            incremental_search(true, false);
            return true;
        case kCmdIncPrev:
            incremental_search(false, false);
            return true;
        case kCmdIncCase:
            incremental_search(true, true);
            return true;
        case kCmdIncClose:
            show_incremental_bar(false);
            return true;
        case kCmdSearchResults:
        case kCmdViewBottomPanel:
            show_bottom_panel_ = !show_bottom_panel_;
            layout_children();
            return true;
        case kCmdSearchSelectBrackets:
            select_between_brackets();
            return true;
        case kCmdBookmarkPrev:
            bookmark_prev();
            return true;
        case kCmdBookmarkClear:
            tab.bookmarks.clear();
            invalidate_canvases();
            return true;
        case kCmdBookmarkCut:
            set_clipboard_utf8(bookmarks::collect(tab.buffer, tab.bookmarks));
            tab.buffer.apply_edits(bookmarks::deletions(tab.buffer, tab.bookmarks));
            tab.bookmarks.clear();
            sync_tabs_ui();
            return true;
        case kCmdBookmarkPasteReplace:
            bookmark_paste_replace();
            return true;
        case kCmdBookmarkDelUnmarked:
            tab.buffer.apply_edits(
                bookmarks::deletions(tab.buffer, bookmarks::invert(tab.buffer, tab.bookmarks)));
            tab.bookmarks.clear();
            for (std::size_t l = 0; l < tab.buffer.line_count(); ++l) {
                tab.bookmarks.insert(l);
            }
            sync_tabs_ui();
            return true;
        case kCmdViewAlwaysOnTop:
            settings_.always_on_top = !settings_.always_on_top;
            apply_always_on_top();
            return true;
        case kCmdViewFullScreen:
            toggle_full_screen();
            return true;
        case kCmdViewPostIt:
            toggle_post_it();
            return true;
        case kCmdViewDocList:
            side_mode_ = (side_mode_ == SideMode::DocList) ? SideMode::None : SideMode::DocList;
            refresh_sidebar();
            layout_children();
            return true;
        case kCmdViewMoveOther:
            move_to_other_view(false);
            return true;
        case kCmdViewCloneOther:
            move_to_other_view(true);
            return true;
        case kCmdViewSyncV:
            sync_v_ = !sync_v_;
            reset_scroll_sync_baseline();
            return true;
        case kCmdViewSyncH:
            sync_h_ = !sync_h_;
            reset_scroll_sync_baseline();
            return true;
        case kCmdViewToolbar:
            settings_.toolbar_visible = !settings_.toolbar_visible;
            layout_children();
            refresh_toolbar_tooltips();
            return true;
        case kCmdViewToolbarLarge:
            settings_.toolbar_large = !settings_.toolbar_large;
            layout_children();
            refresh_toolbar_tooltips();
            invalidate_toolbar();
            return true;
        case kCmdEncAsUtf8:
            reinterpret_encoding(file_io::Encoding::Utf8);
            return true;
        case kCmdEncAsUtf8Bom:
            reinterpret_encoding(file_io::Encoding::Utf8Bom);
            return true;
        case kCmdEncAsUtf16Be:
            reinterpret_encoding(file_io::Encoding::Utf16Be);
            return true;
        case kCmdEncAsUtf16Le:
            reinterpret_encoding(file_io::Encoding::Utf16Le);
            return true;
        case kCmdEncAsBig5:
            reinterpret_encoding(file_io::Encoding::Big5);
            return true;
        case kCmdEncAsGbk:
            reinterpret_encoding(file_io::Encoding::Gbk);
            return true;
        case kCmdEncAsShiftJis:
            reinterpret_encoding(file_io::Encoding::ShiftJis);
            return true;
        case kCmdEncAsWin1252:
            reinterpret_encoding(file_io::Encoding::Windows1252);
            return true;
        case kCmdEncAnsi:
            if (const auto enc = ansi_encoding()) {
                reinterpret_encoding(*enc);
            }
            return true;
        case kCmdMacroRecord:
            if (macro_recording_) {
                macro_recording_ = false;
            } else {
                macro_current_.clear();
                macro_recording_ = true;
            }
            invalidate_toolbar();
            return true;
        case kCmdMacroStop:
            macro_recording_ = false;
            invalidate_toolbar();
            update_status_bar();
            return true;
        case kCmdMacroToggle:
            handle_command(macro_recording_ ? kCmdMacroStop : kCmdMacroRecord);
            return true;
        case kCmdMacroPlay:
            play_macro(std::vector<std::string>(macro_current_));
            return true;
        case kCmdMacroSave:
            save_current_macro();
            return true;
        case kCmdMacroRunMulti:
            run_macro_multiple();
            return true;
        case kCmdRunRun:
            cmd_run();
            return true;
        case kCmdRunBrowser:
            ::ShellExecuteW(hwnd_, L"open", tab.path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            return true;
        case kCmdWinSortName:
            sort_tabs(0);
            return true;
        case kCmdWinSortPath:
            sort_tabs(1);
            return true;
        case kCmdWinSortType:
            sort_tabs(2);
            return true;
        case kCmdNextDoc:
        case kCmdPrevDoc:
            if (tabs_.size() > 1) {
                const std::size_t n = tabs_.size();
                activate_tab(id == kCmdNextDoc ? (cur + 1) % n : (cur + n - 1) % n);
                sync_tabs_ui();
                ::SetFocus(active_canvas());
            }
            return true;
        case kCmdSideOpen: {
            const LRESULT sel = ::SendMessageW(side_hwnd_, LB_GETCURSEL, 0, 0);
            if (sel == LB_ERR) {
                return true;
            }
            const auto k = static_cast<std::size_t>(sel);
            if (side_mode_ == SideMode::Workspace && k < side_tree_rows_.size()) {
                const auto row = side_tree_rows_[k];
                if (row.is_dir) {
                    if (!workspace_expanded_.erase(row.path)) {
                        workspace_expanded_.insert(row.path);
                    }
                    refresh_sidebar();
                } else {
                    open_file_path(row.path);
                }
            } else if (side_mode_ == SideMode::DocList && k < tabs_.size()) {
                activate_tab(k);
                sync_tabs_ui();
            }
            return true;
        }
        case kCmdSideReveal:
            if (const auto p = sidebar_selected_path(); p.has_value()) {
                open_in_explorer(*p);
            }
            return true;
        case kCmdSideCopyPath:
            if (const auto p = sidebar_selected_path(); p.has_value()) {
                set_clipboard_utf8(path_utf8(*p));
            }
            return true;
        case kCmdSideRefresh:
            refresh_sidebar();
            return true;
        case kCmdResCopy: {
            const LRESULT sel = ::SendMessageW(bottom_hwnd_, LB_GETCURSEL, 0, 0);
            if (sel != LB_ERR) {
                set_clipboard_utf8(to_utf8(listbox_text(bottom_hwnd_, static_cast<int>(sel))));
            }
            return true;
        }
        case kCmdResCopyAll: {
            std::wstring all;
            const LRESULT n = ::SendMessageW(bottom_hwnd_, LB_GETCOUNT, 0, 0);
            for (int i = 0; i < static_cast<int>(n); ++i) {
                all += listbox_text(bottom_hwnd_, i) + L"\r\n";
            }
            set_clipboard_utf8(to_utf8(all));
            return true;
        }
        case kCmdResClear:
            ::SendMessageW(bottom_hwnd_, LB_RESETCONTENT, 0, 0);
            fif_hits_.clear();
            return true;
        case kCmdResOpen: {
            const LRESULT sel = ::SendMessageW(bottom_hwnd_, LB_GETCURSEL, 0, 0);
            if (sel != LB_ERR) {
                open_result_hit(static_cast<std::size_t>(sel));
            }
            return true;
        }
        case kCmdHelpCmdLine:
            ::MessageBoxW(hwnd_,
                          L"用法：notedit.exe [選項] [檔案或資料夾 ...]\n\n"
                          L"  檔案 ...            開啟一或多個檔案\n"
                          L"  資料夾              以資料夾作為工作區開啟\n"
                          L"  --new-instance      不交給已在執行的視窗，另開新執行個體\n"
                          L"  --help, -h          顯示所有命令列工具說明\n"
                          L"  --version, -v       顯示版本資訊\n"
                          L"  --smoke-test        執行核心自我檢查並退出\n"
                          L"  --install-shell     安裝檔案總管右鍵選單\n"
                          L"  --uninstall-shell   移除檔案總管右鍵選單",
                          L"命令列參數", MB_ICONINFORMATION | MB_OK);
            return true;
        case kCmdHelpAbout:
            show_about_dialog();
            return true;
        default:
            return false;
        }
    }

    void handle_command(UINT id) {
        if (tabs_.empty()) {
            add_new_tab();
        }
        const bool dynamic = id >= kCmdLangBase && id < kCmdDynamicEnd;
        if (!dynamic && !is_cmd_enabled(id) && !(id >= kCmdSpellSuggestBase && id <= kCmdSpellIgnore)) {
            return;
        }
        if (macro_recording_ && !macro_playing_ && is_macro_recordable(id)) {
            macro_current_.push_back("C" + std::to_string(id));
        }
        if (active_tab().read_only && is_macro_recordable(id) && id != kCmdEditCopy &&
            id != kCmdEditSelectAll && id != kCmdSearchFindNext && id != kCmdSearchFindPrev &&
            id != kCmdSearchSelFindNext && id != kCmdSearchSelFindPrev &&
            id != kCmdSearchGotoBracket && id != kCmdSearchSelectBrackets &&
            id != kCmdBookmarkToggle && id != kCmdBookmarkNext && id != kCmdBookmarkPrev &&
            id != kCmdBookmarkCopy && id != kCmdBookmarkClear && id != kCmdBookmarkInvert &&
            id != kCmdEditBeginEndSelect) {
            ::MessageBeep(MB_ICONWARNING);
            return;
        }
        if (!handle_frame_command(id)) {
            handle_command_core(id);
        }
        if (side_mode_ == SideMode::DocList) {
            refresh_sidebar();
        }
        invalidate_toolbar();
    }

    void handle_command_core(UINT id) {
        auto& tab = active_tab();
        switch (id) {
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
            std::string clip = get_clipboard_utf8();
            if (clip.empty()) {
                break;
            }
            // Notepad++ column paste: N carets and exactly N clipboard lines -> one line each.
            const auto sels = tab.buffer.selections();
            if (sels.size() > 1) {
                std::string norm;
                norm.reserve(clip.size());
                for (std::size_t k = 0; k < clip.size(); ++k) {
                    if (clip[k] == '\r') {
                        if (k + 1 < clip.size() && clip[k + 1] == '\n') {
                            continue;
                        }
                        norm.push_back('\n');
                    } else {
                        norm.push_back(clip[k]);
                    }
                }
                if (!norm.empty() && norm.back() == '\n') {
                    norm.pop_back();
                }
                std::vector<std::string> lines;
                std::size_t p = 0;
                while (true) {
                    const std::size_t nl = norm.find('\n', p);
                    lines.push_back(norm.substr(p, nl == std::string::npos ? nl : nl - p));
                    if (nl == std::string::npos) {
                        break;
                    }
                    p = nl + 1;
                }
                if (lines.size() == sels.size()) {
                    std::vector<std::size_t> order(sels.size());
                    for (std::size_t k = 0; k < order.size(); ++k) {
                        order[k] = k;
                    }
                    std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
                        return sels[a].start() < sels[b].start();
                    });
                    std::vector<SelEdit> edits;
                    for (std::size_t k = 0; k < order.size(); ++k) {
                        const Sel& s = sels[order[k]];
                        SelEdit e;
                        e.start = s.start();
                        e.end = s.end();
                        e.text = lines[k];
                        e.caret = utf8::char_count(lines[k]);
                        edits.push_back(std::move(e));
                    }
                    apply_selection_edits(tab, std::move(edits), EditKind::Other);
                    ensure_caret_visible();
                    sync_tabs_ui();
                    break;
                }
            }
            tab.buffer.insert_at_selections(clip);
            ensure_caret_visible();
            sync_tabs_ui();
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
                tab.buffer.set_selections({Sel::range(0, t_char_length(tab))});
                sync_tabs_ui();
            }
            break;
        case kCmdEditDelLine: {
            if (tab.hex_mode) {
                break;
            }
            const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
            const std::size_t line = t_char_to_line(tab, sel.head);
            tab.buffer.apply_edits(bookmarks::deletions(tab.buffer, {line}));
            sync_tabs_ui();
            break;
        }
        case kCmdSearchFind:
            open_find_dialog(dialogs::FindTab::Find);
            break;
        case kCmdSearchReplace:
            open_find_dialog(dialogs::FindTab::Replace);
            break;
        case kCmdSearchFindNext:
            run_find_next(true);
            break;
        case kCmdSearchFindInFiles:
            open_find_dialog(dialogs::FindTab::FindInFiles);
            break;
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
            show_goto_dialog();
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
            const std::size_t line = t_char_to_line(tab, sel.head);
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
            const std::size_t cur = t_char_to_line(tab, sel.head);
            auto it = tab.bookmarks.upper_bound(cur);
            if (it == tab.bookmarks.end()) {
                it = tab.bookmarks.begin();
            }
            tab.buffer.set_selections({Sel::caret(t_line_to_char(tab, *it))});
            ensure_line_visible(tab, *it);
            ensure_caret_visible();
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
        case kCmdViewLineNumbers:
            settings_.show_line_numbers = !settings_.show_line_numbers;
            sync_tabs_ui();
            break;
        case kCmdViewTypewriter:
            settings_.typewriter_mode = !settings_.typewriter_mode;
            ensure_caret_visible();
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
            .match_case = find_match_case_,
            .whole_word = find_whole_word_,
            .use_regex = use_regex_search_,
            .extended = search_extended_ && !use_regex_search_,
            .dot_matches_newline = search_dot_nl_,
        };
    }

    /// Replacement text as typed, with Extended-mode escapes resolved. Documents keep LF-only
    /// text in memory (the file EOL is applied on save), so for in-buffer replacements a typed
    /// \r\n becomes \n; find-in-files works on the on-disk bytes and keeps it.
    std::string effective_replacement(const std::string& rep, const search::SearchOptions& o,
                                      bool in_buffer = true) const {
        if (!o.extended) {
            return rep;
        }
        std::string out = search::unescape_extended(rep);
        if (in_buffer) {
            for (std::size_t p = out.find("\r\n"); p != std::string::npos; p = out.find("\r\n", p)) {
                out.erase(p, 1);
            }
        }
        return out;
    }

    /// Query for the in-memory (LF-only) document text: a typed \r\n in Extended or regex mode
    /// means one line break, as in Notepad++ on a CRLF document.
    static search::CompiledQuery compile_buffer_query(std::string needle,
                                                      const search::SearchOptions& o) {
        if (o.extended || o.use_regex) {
            for (std::size_t p = needle.find("\\r\\n"); p != std::string::npos;
                 p = needle.find("\\r\\n", p)) {
                needle.erase(p, 2);
            }
        }
        return search::compile(needle, o);
    }

    void run_find_next(bool forward) {
        const std::string needle = to_utf8(find_buf_);
        if (needle.empty()) {
            return;
        }
        auto& tab = active_tab();
        try {
            const auto q = compile_buffer_query(needle, current_search_options());
            const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
            const std::size_t b0 = utf8::char_to_byte(tab.buffer.text(), sel.start());
            const std::size_t b1 = utf8::char_to_byte(tab.buffer.text(), sel.end());
            const auto match = search::find_next(q, tab.buffer.text(), b0, b1, forward, find_wrap_);
            if (!match.has_value()) {
                report_find(L"尋找：找不到 \"" + std::wstring(find_buf_) + L"\"",
                            dialogs::StatusKind::NotFound);
                return;
            }
            const bool wrapped = forward ? match->start < b1 : match->start > b0;
            const std::size_t c0 = utf8::byte_to_char(tab.buffer.text(), match->start);
            const std::size_t c1 = utf8::byte_to_char(tab.buffer.text(), match->end);
            tab.buffer.set_selections({Sel::range(c0, c1)});
            ensure_caret_visible();
            sync_tabs_ui();
            if (wrapped) {
                report_find(forward ? L"尋找：已到達文件結尾，從頭繼續尋找"
                                    : L"尋找：已到達文件開頭，從結尾繼續尋找",
                            dialogs::StatusKind::Info);
            } else {
                report_find(L"", dialogs::StatusKind::Info);
            }
        } catch (const std::exception& e) {
            report_find(L"規則運算式錯誤：" + to_wide(e.what()), dialogs::StatusKind::NotFound);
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
            const auto opts = current_search_options();
            const auto q = compile_buffer_query(needle, opts);
            const std::string rep_x = effective_replacement(rep, opts);
            if (replace_all_flag) {
                const auto res = search::replace_all_counted(q, tab.buffer.text(), rep_x,
                                                             use_regex_search_);
                const std::size_t count = res.replacements;
                if (count == 0) {
                    report_find(L"全部取代：已取代 0 個", dialogs::StatusKind::NotFound);
                    return;
                }
                replace_whole_text(tab, res.text);
                sync_tabs_ui();
                report_find(L"全部取代：已取代 " + std::to_wstring(count) + L" 個",
                            dialogs::StatusKind::Success);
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
                        search::replace_all(q, selected, rep_x, use_regex_search_);
                    tab.buffer.insert_at_selections(repl);
                    sync_tabs_ui();
                }
            }
            run_find_next(true);
        } catch (const std::exception& e) {
            report_find(L"規則運算式錯誤：" + to_wide(e.what()), dialogs::StatusKind::NotFound);
        }
    }

    // === editor agent: feature API ===
    // ---- themes / view options -------------------------------------------------------
    const editor::EditorChromeColors& chrome() const noexcept {
        return editor::resolve_theme(editor_theme_, settings_.dark_mode);
    }
    /// 0 "Notepad++ 預設", 1 "Notepad++ 深色", 2 "GitHub Light", 3 "One Dark".
    void set_editor_theme(int theme_index) {
        editor_theme_ = std::clamp(theme_index, 0, editor::theme_count() - 1);
        invalidate_canvases();
    }
    int editor_theme() const noexcept { return editor_theme_; }
    const wchar_t* editor_theme_name(int theme_index) const noexcept {
        return editor::theme_at(theme_index).name;
    }
    int editor_theme_count() const noexcept { return editor::theme_count(); }
    editor::EditorViewOptions& view_options() noexcept { return view_opts_; }
    void apply_view_options() {
        view_opts_.caret_width = std::clamp(view_opts_.caret_width, 1, 3);
        view_opts_.auto_indent = std::clamp(view_opts_.auto_indent, 0, 2);
        view_opts_.edge_column = std::max(0, view_opts_.edge_column);
        view_opts_.line_spacing = std::clamp(view_opts_.line_spacing, 1.0, 3.0);
        rebuild_fonts();
        if (!tabs_.empty()) {
            ensure_caret_visible();
        }
        update_scrollbars();
        invalidate_canvases();
    }

    /// Split-view scroll sync hook: called (re-entrancy guarded) whenever a canvas's
    /// top_line/left_col changed; every scroll path ends in update_scrollbars_for().
    void set_scroll_hook(std::function<void(HWND)> hook) { scroll_hook_ = std::move(hook); }
    void on_canvas_scrolled(HWND canvas) {
        if (scroll_hook_ && !in_scroll_hook_) {
            in_scroll_hook_ = true;
            scroll_hook_(canvas);
            in_scroll_hook_ = false;
        }
    }

    // ---- margins ---------------------------------------------------------------------
    struct MarginLayout {
        int ln_w{0};
        int bm_x{0};
        int bm_w{0};
        int fold_x{0};
        int fold_w{0};
        int total{0};
    };
    MarginLayout margin_layout(const DocumentTab& tab) const noexcept {
        MarginLayout m{};
        if (tab.hex_mode) {
            return m;
        }
        if (settings_.show_line_numbers) {
            std::size_t n = std::max<std::size_t>(1, tab.buffer.line_count());
            int digits = 0;
            while (n > 0) {
                n /= 10;
                ++digits;
            }
            digits = std::max(3, digits);
            m.ln_w = digits * char_w_ + dpi_scale(10);
        }
        m.bm_x = m.ln_w;
        m.bm_w = view_opts_.show_bookmark_margin ? dpi_scale(16) : 0;
        m.fold_x = m.bm_x + m.bm_w;
        m.fold_w = view_opts_.show_fold_margin ? dpi_scale(14) : 0;
        m.total = m.fold_x + m.fold_w;
        return m;
    }
    int text_origin_x(const DocumentTab& tab) const noexcept {
        return compute_gutter_width(tab) + dpi_scale(3);
    }
    static constexpr int canvas_top_pad() noexcept { return 0; }

    // ---- folding / hidden lines cache ------------------------------------------------
    using FoldRangeProvider = std::function<std::vector<std::pair<std::size_t, std::size_t>>(
        const TextBuffer&, std::string_view language)>;
    /// Swap the fold-range source (default: folding::compute_fold_ranges per language).
    void set_fold_range_provider(FoldRangeProvider provider) {
        fold_provider_ = std::move(provider);
        for (auto& t : tabs_) {
            t.ed->fold_key = editor::DocKey{};
        }
        invalidate_canvases();
    }

    /// Fold ranges (header -> last hidden line) and their nesting levels.
    /// `levels` is left empty for a custom provider (levels then come from nesting depth).
    std::vector<std::pair<std::size_t, std::size_t>> compute_fold_ranges(
        const DocumentTab& tab, std::vector<std::size_t>& levels) const {
        levels.clear();
        if (!fold_provider_) {
            const auto fr = folding::compute_fold_ranges(tab.language, tab.buffer.text());
            std::vector<std::pair<std::size_t, std::size_t>> out;
            out.reserve(fr.size());
            levels.reserve(fr.size());
            for (const auto& f : fr) {  // already sorted, one range per start line
                out.emplace_back(f.start_line, f.end_line);
                levels.push_back(f.level);
            }
            return out;
        }
        auto r = fold_provider_(tab.buffer, tab.language);
        std::erase_if(r, [](const auto& p) { return p.second <= p.first; });
        std::sort(r.begin(), r.end(), [](const auto& a, const auto& b) {
            return a.first != b.first ? a.first < b.first : a.second > b.second;
        });
        r.erase(std::unique(r.begin(), r.end(),
                            [](const auto& a, const auto& b) { return a.first == b.first; }),
                r.end());
        return r;
    }

    static const std::pair<std::size_t, std::size_t>* find_fold_range(
        const editor::EditorDocState& st, std::size_t header) noexcept {
        const auto it = std::lower_bound(
            st.fold_ranges.begin(), st.fold_ranges.end(), header,
            [](const std::pair<std::size_t, std::size_t>& p, std::size_t v) { return p.first < v; });
        if (it != st.fold_ranges.end() && it->first == header) {
            return &*it;
        }
        return nullptr;
    }

    /// Innermost fold range whose header is `line` or which contains `line`.
    static const std::pair<std::size_t, std::size_t>* fold_range_containing(
        const editor::EditorDocState& st, std::size_t line) noexcept {
        if (const auto* r = find_fold_range(st, line)) {
            return r;
        }
        const std::pair<std::size_t, std::size_t>* best = nullptr;
        for (const auto& p : st.fold_ranges) {
            if (p.first > line) {
                break;
            }
            if (line <= p.second) {
                best = &p;
            }
        }
        return best;
    }

    static bool is_line_hidden(const editor::EditorDocState& st, std::size_t line) noexcept {
        return st.any_hidden && line < st.hidden.size() && st.hidden[line] != 0;
    }

    mutable bool in_line_sync_{false};
    static constexpr std::size_t kFullCompareLimit = std::size_t{16} << 20;

    /// Detects any edit made since the last call (by whoever: typing, find/replace, undo,
    /// paste, transforms, frame commands) by diffing against a per-document snapshot, and
    /// remaps every line-indexed item (bookmarks, collapsed folds, hidden ranges).
    /// Every editor entry point reaches this through refresh_fold_cache().
    const LineCharIndex& line_chars(const DocumentTab& tab) const {
        if (!in_line_sync_) {
            in_line_sync_ = true;
            sync_line_state(tab);
            in_line_sync_ = false;
        }
        auto& c = tab.lci;
        const std::string& s = tab.buffer.text();
        const std::uint64_t ver = tab.ed->text_version;
        if (c.version == ver && c.data == s.data() && c.bytes == s.size() &&
            c.starts.size() == tab.buffer.line_count()) {
            return c;
        }
        c.starts.clear();
        c.starts.reserve(tab.buffer.line_count());
        c.starts.push_back(0);
        std::size_t ch = 0;
        for (const char b : s) {
            if ((static_cast<unsigned char>(b) & 0xC0U) != 0x80U) {
                ++ch;
            }
            if (b == '\n') {
                c.starts.push_back(ch);
            }
        }
        c.total = ch;
        c.version = ver;
        c.data = s.data();
        c.bytes = s.size();
        return c;
    }

    std::size_t t_char_length(const DocumentTab& tab) const { return line_chars(tab).total; }

    std::size_t t_line_to_char(const DocumentTab& tab, std::size_t line) const {
        const auto& c = line_chars(tab);
        return line < c.starts.size() ? c.starts[line] : c.total;
    }

    std::size_t t_char_to_line(const DocumentTab& tab, std::size_t pos) const {
        const auto& c = line_chars(tab);
        const auto it = std::upper_bound(c.starts.begin(), c.starts.end(), pos);
        return it == c.starts.begin() ? 0 : static_cast<std::size_t>(it - c.starts.begin()) - 1;
    }

    editor::EditorDocState& sync_line_state(const DocumentTab& ctab) const {
        // DocumentTab objects live in the non-const tabs_ vector; paint only holds a const view.
        auto& tab = const_cast<DocumentTab&>(ctab);
        auto& st = *tab.ed;
        if (st.built_lang != tab.language) {
            // language changed (Language menu, Save As...): drop lexer and fold caches
            st.built_lang = tab.language;
            st.lex_states.clear();
            st.lex_valid = st.lex_hint_end = 1;
            st.lex_conv_min = 0;
            ++st.text_version;
        }
        const std::string& cur = tab.buffer.text();
        if (!st.snap_valid) {
            st.snapshot = cur;
            st.snap_valid = true;
            ++st.text_version;
            return st;
        }
        const std::string& old = st.snapshot;
        if (old.size() == cur.size()) {
            if (cur.size() <= kFullCompareLimit) {
                if (std::memcmp(old.data(), cur.data(), cur.size()) == 0) {
                    return st;
                }
            } else {
                bool same = true;
                const std::size_t step = cur.size() / 64;
                for (std::size_t i = 0; i < 64 && same; ++i) {
                    const std::size_t off = i * step;
                    same = std::memcmp(old.data() + off, cur.data() + off,
                                       std::min<std::size_t>(4096, cur.size() - off)) == 0;
                }
                if (same) {
                    return st;
                }
            }
        }
        const std::size_t minlen = std::min(old.size(), cur.size());
        std::size_t p = static_cast<std::size_t>(
            std::mismatch(old.begin(), old.begin() + static_cast<std::ptrdiff_t>(minlen),
                          cur.begin())
                .first -
            old.begin());
        std::size_t s = 0;
        while (s < minlen - p && old[old.size() - 1 - s] == cur[cur.size() - 1 - s]) {
            ++s;
        }
        if (p == minlen && old.size() == cur.size()) {
            return st;
        }
        const std::size_t old_end = old.size() - s;
        const std::size_t new_end = cur.size() - s;
        const auto pb = old.begin();
        const std::size_t a =
            static_cast<std::size_t>(std::count(pb, pb + static_cast<std::ptrdiff_t>(p), '\n'));
        const std::size_t old_nl = static_cast<std::size_t>(
            std::count(pb + static_cast<std::ptrdiff_t>(p), pb + static_cast<std::ptrdiff_t>(old_end), '\n'));
        const auto cb = cur.begin();
        const std::size_t new_nl = static_cast<std::size_t>(
            std::count(cb + static_cast<std::ptrdiff_t>(p), cb + static_cast<std::ptrdiff_t>(new_end), '\n'));
        const std::ptrdiff_t delta =
            static_cast<std::ptrdiff_t>(new_nl) - static_cast<std::ptrdiff_t>(old_nl);
        std::size_t line_a_start = p;
        while (line_a_start > 0 && old[line_a_start - 1] != '\n') {
            --line_a_start;
        }

        // Start offsets of the touched old lines a .. a+old_nl.
        std::vector<std::size_t> old_starts{line_a_start};
        for (std::size_t i = p; i < old_end; ++i) {
            if (old[i] == '\n') {
                old_starts.push_back(i + 1);
            }
        }
        auto line_text_at = [](const std::string& t, std::size_t start) {
            const std::size_t e = t.find('\n', start);
            return std::string_view{t}.substr(start, (e == std::string::npos ? t.size() : e) - start);
        };
        // Lazily built map: text of each touched new line -> new line index.
        std::multimap<std::string_view, std::size_t> new_lines;
        bool new_lines_built = false;
        auto remap_by_text = [&](std::string_view text) -> std::optional<std::size_t> {
            if (!new_lines_built) {
                new_lines_built = true;
                std::size_t idx = a;
                new_lines.emplace(line_text_at(cur, line_a_start), idx);
                for (std::size_t i = p; i < new_end; ++i) {
                    if (cur[i] == '\n') {
                        new_lines.emplace(line_text_at(cur, i + 1), ++idx);
                    }
                }
            }
            const auto it = new_lines.find(text);
            if (it == new_lines.end()) {
                return std::nullopt;
            }
            const std::size_t r = it->second;
            new_lines.erase(it);
            return r;
        };
        auto map_line = [&](std::size_t l) -> std::optional<std::size_t> {
            if (l < a) {
                return l;
            }
            if (l > a + old_nl) {
                return static_cast<std::size_t>(static_cast<std::ptrdiff_t>(l) + delta);
            }
            const std::size_t start = old_starts[l - a];
            if (start < p) {
                return l;  // line keeps its head; edit happened inside it
            }
            if (start >= old_end) {
                // line lies in the unchanged suffix (incl. pure insertion before it)
                return static_cast<std::size_t>(static_cast<std::ptrdiff_t>(l) + delta);
            }
            if (const auto r = remap_by_text(line_text_at(old, start))) {
                return r;
            }
            const std::size_t nl_pos = old.find('\n', start);
            const bool fully_covered = nl_pos != std::string::npos && nl_pos < old_end;
            if (l == a && !fully_covered) {
                return a;
            }
            return std::nullopt;
        };

        std::set<std::size_t> nb;
        for (const std::size_t l : tab.bookmarks) {
            if (const auto m = map_line(l)) {
                nb.insert(*m);
            }
        }
        tab.bookmarks = std::move(nb);
        std::set<std::size_t> nc;
        for (const std::size_t l : st.collapsed) {
            if (const auto m = map_line(l)) {
                nc.insert(*m);
            }
        }
        st.collapsed = std::move(nc);
        std::vector<std::pair<std::size_t, std::size_t>> nh;
        for (const auto& [ha, hb] : st.hidden_ranges) {
            std::vector<std::size_t> mapped;
            for (std::size_t l = ha; l <= hb; ++l) {
                if (const auto m = map_line(l)) {
                    mapped.push_back(*m);
                }
            }
            std::sort(mapped.begin(), mapped.end());
            for (std::size_t i = 0; i < mapped.size();) {
                std::size_t j = i;
                while (j + 1 < mapped.size() && mapped[j + 1] <= mapped[j] + 1) {
                    ++j;
                }
                nh.emplace_back(mapped[i], mapped[j]);
                i = j + 1;
            }
        }
        st.hidden_ranges = std::move(nh);
        st.rect_active = false;
        // (typeover_pos is maintained by handle_char)
        {
            // Lexer cache: states up to line a stay exact; states after the edit are kept as
            // shifted hints so re-lexing stops as soon as it converges with them.
            auto& ls = st.lex_states;
            const std::size_t at = std::min(a + 1, ls.size());
            if (delta > 0) {
                ls.insert(ls.begin() + static_cast<std::ptrdiff_t>(at),
                          static_cast<std::size_t>(delta), highlight::LineState{});
            } else if (delta < 0) {
                const std::size_t n = std::min(static_cast<std::size_t>(-delta), ls.size() - at);
                ls.erase(ls.begin() + static_cast<std::ptrdiff_t>(at),
                         ls.begin() + static_cast<std::ptrdiff_t>(at + n));
            }
            const std::size_t known = std::max(st.lex_valid, st.lex_hint_end);
            const std::size_t first_clean = a + new_nl + 1;  // first line fully after the edit
            st.lex_hint_end = known > a + old_nl + 1
                                  ? static_cast<std::size_t>(static_cast<std::ptrdiff_t>(known) + delta)
                                  : std::min(known, a + 1);
            const std::size_t old_conv = st.lex_conv_min > a + old_nl
                                             ? static_cast<std::size_t>(
                                                   static_cast<std::ptrdiff_t>(st.lex_conv_min) + delta)
                                             : 0;
            st.lex_conv_min = std::max(old_conv, first_clean);
            st.lex_valid = std::max<std::size_t>(1, std::min(st.lex_valid, a + 1));
            st.lex_hint_end = std::max(st.lex_hint_end, st.lex_valid);
        }
        st.snapshot.replace(p, old_end - p, cur, p, new_end - p);
        ++st.text_version;
        ++st.fold_version;
        return st;
    }

    /// Runs the fold recomputation that refresh_fold_cache deferred while typing.
    void flush_deferred_folds() {
        if (tabs_.empty()) {
            return;
        }
        fold_flush_ = true;
        refresh_fold_cache(tabs_[tab_index_for_pane(0)]);
        doc_max_cols(tabs_[tab_index_for_pane(0)], true);
        if (split_view_) {
            refresh_fold_cache(tabs_[tab_index_for_pane(1)]);
            doc_max_cols(tabs_[tab_index_for_pane(1)], true);
        }
        fold_flush_ = false;
        update_scrollbars();
        invalidate_canvases();
    }

    editor::EditorDocState& refresh_fold_cache(const DocumentTab& tab) const {
        auto& st = sync_line_state(tab);
        const editor::DocKey key{tab.buffer.byte_length(), tab.buffer.line_count(),
                                 st.text_version};
        if (!(key == st.fold_key)) {
            // Big documents: recompute fold points once typing pauses (kTimerFoldDefer)
            // and keep the previous ranges meanwhile; collapsed/hidden lines need exact ranges.
            const bool defer = key.lines >= kFoldDeferLines && st.fold_version != 0 &&
                               !fold_flush_ && st.collapsed.empty() && st.hidden_ranges.empty();
            if (defer) {
                ::SetTimer(hwnd_, kTimerFoldDefer, 300, nullptr);
            } else {
                st.fold_levels.clear();
                st.fold_ranges = view_opts_.show_fold_margin || !st.collapsed.empty()
                                     ? compute_fold_ranges(tab, st.fold_levels)
                                     : std::vector<std::pair<std::size_t, std::size_t>>{};
            }
            for (auto it = st.collapsed.begin(); it != st.collapsed.end();) {
                it = (find_fold_range(st, *it) == nullptr) ? st.collapsed.erase(it) : std::next(it);
            }
            std::erase_if(st.hidden_ranges, [&](const auto& p) { return p.first >= key.lines; });
            for (auto& p : st.hidden_ranges) {
                p.second = std::min(p.second, key.lines - 1);
            }
            st.fold_depth.assign(key.lines + 1, 0);
            st.fold_flags.assign(key.lines + 1, 0);
            std::vector<int> diff(key.lines + 2, 0);
            for (const auto& [a, b] : st.fold_ranges) {
                if (b >= key.lines) {
                    continue;
                }
                ++diff[a + 1];
                --diff[b + 1];
                st.fold_flags[a] = static_cast<std::uint8_t>(st.fold_flags[a] | 1U);
                st.fold_flags[b] = static_cast<std::uint8_t>(st.fold_flags[b] | 2U);
            }
            int run = 0;
            for (std::size_t l = 0; l < key.lines; ++l) {
                run += diff[l];
                st.fold_depth[l] = static_cast<std::uint16_t>(std::clamp(run, 0, 65535));
            }
            if (st.fold_levels.size() != st.fold_ranges.size()) {  // custom provider
                st.fold_levels.clear();
                for (const auto& fr : st.fold_ranges) {
                    st.fold_levels.push_back(fr.first < key.lines ? st.fold_depth[fr.first] : 0);
                }
            }
            st.fold_key = key;
            ++st.fold_version;
        }
        if (st.fold_version_built != st.fold_version) {
            st.any_hidden = false;
            st.hidden.clear();
            if (!st.collapsed.empty() || !st.hidden_ranges.empty()) {
                st.hidden.assign(key.lines, 0);
                auto hide = [&](std::size_t a, std::size_t b) {
                    for (std::size_t l = a; l <= b && l < key.lines; ++l) {
                        st.hidden[l] = 1;
                        st.any_hidden = true;
                    }
                };
                for (const std::size_t hl : st.collapsed) {
                    if (const auto* r = find_fold_range(st, hl)) {
                        hide(r->first + 1, r->second);
                    }
                }
                for (const auto& [a, b] : st.hidden_ranges) {
                    hide(a, b);
                }
            }
            st.fold_version_built = st.fold_version;
        }
        return st;
    }

    static constexpr std::size_t kFoldDeferLines = 20000;
    static constexpr UINT_PTR kTimerFoldDefer = 0x4E46;
    mutable bool fold_flush_{false};

    static constexpr std::size_t kLexChunkLines = 40000;
    static constexpr UINT_PTR kTimerLex = 0x4E4C;

    /// Lexer state at the start of `line`. Lexes forward lazily from the last exact state
    /// and stops early once the result converges with the pre-edit states. `budget`
    /// (lines; null = unlimited) bounds the work: when it runs out, a provisional default
    /// state is returned and lex_pending_ asks the canvas to continue on a timer.
    highlight::LineState lex_state_at(const DocumentTab& tab, std::size_t line,
                                      std::size_t* budget = nullptr) const {
        // Callers sync first (refresh_fold_cache/sync_line_state); paint does once per frame.
        auto& st = *tab.ed;
        if (st.built_lang != tab.language) {
            sync_line_state(tab);
        }
        const std::size_t n = tab.buffer.line_count();
        if (line == 0 || n <= 1) {
            return {};
        }
        line = std::min(line, n - 1);
        if (st.lex_states.size() < n) {
            st.lex_states.resize(n);
        }
        st.lex_hint_end = std::min(st.lex_hint_end, n);
        st.lex_valid = std::min(st.lex_valid, n);
        while (st.lex_valid <= line) {
            if (budget != nullptr) {
                if (*budget == 0) {
                    lex_pending_ = true;
                    return {};
                }
                --*budget;
            }
            const std::size_t i = st.lex_valid - 1;
            highlight::LineState out{};
            (void)highlight::tokenize_line(tab.language, tab.buffer.line_text(i),
                                           st.lex_states[i], &out);
            const std::size_t j = i + 1;
            if (j >= st.lex_conv_min && j < st.lex_hint_end && st.lex_states[j] == out) {
                st.lex_valid = st.lex_hint_end;  // converged: the rest is unchanged
            } else {
                st.lex_states[j] = out;
                st.lex_valid = j + 1;
            }
            st.lex_hint_end = std::max(st.lex_hint_end, st.lex_valid);
        }
        return st.lex_states[line];
    }

    /// Italic variant of the editor font (regular or bold), derived lazily from the current
    /// editor fonts and recreated when rebuild_fonts() replaces them.
    HFONT italic_font(bool bold) const {
        const HFONT base = bold ? editor_font_bold_ : editor_font_;
        auto& slot = italic_fonts_[bold ? 1 : 0];
        if (slot.font == nullptr || slot.base != base || slot.char_w != char_w_) {
            if (slot.font != nullptr) {
                ::DeleteObject(slot.font);
            }
            LOGFONTW lf{};
            ::GetObjectW(base, sizeof(lf), &lf);
            lf.lfItalic = TRUE;
            slot = ItalicFontSlot{base, char_w_, ::CreateFontIndirectW(&lf)};
        }
        return slot.font != nullptr ? slot.font : base;
    }

    /// Tokens of `line` with the cross-line lexer state applied.
    std::vector<highlight::Token> line_tokens(const DocumentTab& tab, std::size_t line,
                                              std::string_view text,
                                              std::size_t* budget = nullptr) const {
        return highlight::tokenize_line(tab.language, text, lex_state_at(tab, line, budget),
                                        nullptr);
    }

    /// Bracket match that skips brackets inside comments, strings and regex literals
    /// (using the per-line tokens). Falls back to the plain buffer scan for "plain".
    std::optional<std::size_t> find_code_bracket(const DocumentTab& tab, std::size_t pos,
                                                 bool* masked_out = nullptr) const {
        static constexpr std::u32string_view kOpen = U"([{";
        static constexpr std::u32string_view kClose = U")]}";
        const char32_t c = char_at(tab, pos);
        const auto oi = kOpen.find(c);
        const auto ci = kClose.find(c);
        if (oi == std::u32string_view::npos && ci == std::u32string_view::npos) {
            return std::nullopt;
        }
        if (tab.language == "plain" || highlight::find_language(tab.language) == nullptr) {
            return tab.buffer.find_matching_bracket(pos);
        }
        const bool fwd = oi != std::u32string_view::npos;
        const char32_t open = fwd ? c : kOpen[ci];
        const char32_t close = fwd ? kClose[oi] : c;
        struct Item {
            std::size_t ch;
            char32_t c;
        };
        auto code_brackets = [&](std::size_t line) {
            const std::string_view text = tab.buffer.line_text(line);
            const auto toks = line_tokens(tab, line, text);
            std::vector<Item> v;
            std::size_t b = 0;
            std::size_t ch = t_line_to_char(tab, line);
            std::size_t ti = 0;
            while (b < text.size()) {
                const std::size_t b0 = b;
                const char32_t cp = utf8::next_codepoint(text, b);
                if (cp == open || cp == close) {
                    while (ti < toks.size() && toks[ti].start + toks[ti].length <= b0) {
                        ++ti;
                    }
                    const bool masked =
                        ti < toks.size() && toks[ti].start <= b0 &&
                        (toks[ti].kind == highlight::TokenKind::Comment ||
                         toks[ti].kind == highlight::TokenKind::String ||
                         toks[ti].kind == highlight::TokenKind::Regex);
                    if (!masked) {
                        v.push_back(Item{ch, cp});
                    }
                }
                ++ch;
            }
            return v;
        };
        const std::size_t n = tab.buffer.line_count();
        const std::size_t l0 = t_char_to_line(tab, pos);
        constexpr std::size_t kMaxLines = 3000;  // bounds the cost per paint
        int depth = 0;
        for (std::size_t k = 0; k < kMaxLines; ++k) {
            if (fwd ? (l0 + k >= n) : (k > l0)) {
                break;
            }
            const auto v = code_brackets(fwd ? l0 + k : l0 - k);
            if (k == 0 && std::none_of(v.begin(), v.end(),
                                       [&](const Item& it) { return it.ch == pos; })) {
                if (masked_out != nullptr) {
                    *masked_out = true;
                }
                return std::nullopt;  // the bracket itself is in a comment/string
            }
            if (fwd) {
                for (const Item& it : v) {
                    if (it.ch < pos) {
                        continue;
                    }
                    depth += it.c == open ? 1 : -1;
                    if (depth == 0) {
                        return it.ch;
                    }
                }
            } else {
                for (auto it = v.rbegin(); it != v.rend(); ++it) {
                    if (it->ch > pos) {
                        continue;
                    }
                    depth += it->c == close ? 1 : -1;
                    if (depth == 0) {
                        return it->ch;
                    }
                }
            }
        }
        return std::nullopt;
    }

    /// Visible rows (wrap and/or hidden lines). nullptr = identity (row i == line i).
    const std::vector<VisualRow>* view_rows(HWND canvas, const DocumentTab& tab) const {
        auto& st = refresh_fold_cache(tab);
        const std::size_t wrap = current_wrap_cols(canvas, tab);
        if (wrap == 0 && !st.any_hidden) {
            return nullptr;
        }
        if (st.rows_key == st.fold_key && st.rows_wrap == wrap &&
            st.rows_tab == settings_.tab_width && st.rows_fold_version == st.fold_version) {
            return &st.rows;
        }
        st.rows.clear();
        if (wrap > 0) {
            auto all = tab.buffer.build_layout(wrap, settings_.tab_width);
            if (st.any_hidden) {
                for (const auto& r : all) {
                    if (!is_line_hidden(st, r.line)) {
                        st.rows.push_back(r);
                    }
                }
            } else {
                st.rows = std::move(all);
            }
        } else {
            const std::size_t lines = tab.buffer.line_count();
            st.rows.reserve(lines);
            for (std::size_t l = 0; l < lines; ++l) {
                if (!is_line_hidden(st, l)) {
                    const std::size_t c0 = t_line_to_char(tab, l);
                    st.rows.push_back(
                        VisualRow{l, c0, c0 + utf8::char_count(tab.buffer.line_text(l)), false});
                }
            }
        }
        st.rows_key = st.fold_key;
        st.rows_wrap = wrap;
        st.rows_tab = settings_.tab_width;
        st.rows_fold_version = st.fold_version;
        return &st.rows;
    }

    std::size_t total_view_rows(const std::vector<VisualRow>* rows, const DocumentTab& tab) const {
        return rows != nullptr ? std::max<std::size_t>(1, rows->size()) : tab.buffer.line_count();
    }

    VisualRow view_row_at(const std::vector<VisualRow>* rows, const DocumentTab& tab,
                          std::size_t idx) const {
        if (rows != nullptr && !rows->empty()) {
            return (*rows)[std::min(idx, rows->size() - 1)];
        }
        const std::size_t line =
            rows != nullptr ? 0 : std::min(idx, tab.buffer.line_count() - 1);
        const std::size_t c0 = t_line_to_char(tab, line);
        return VisualRow{line, c0, c0 + utf8::char_count(tab.buffer.line_text(line)), false};
    }

    std::size_t view_row_of_pos(const std::vector<VisualRow>* rows, const DocumentTab& tab,
                                std::size_t pos) const {
        if (rows == nullptr) {
            return t_char_to_line(tab, pos);
        }
        if (rows->empty()) {
            return 0;
        }
        const auto it = std::upper_bound(
            rows->begin(), rows->end(), pos,
            [](std::size_t p, const VisualRow& r) { return p < r.char_start; });
        std::size_t idx = (it == rows->begin()) ? 0 : static_cast<std::size_t>(it - rows->begin()) - 1;
        const VisualRow& r = (*rows)[idx];
        if (idx > 0 && r.is_continuation && r.char_start == pos && (*rows)[idx - 1].char_end == pos) {
            --idx;
        }
        return idx;
    }

    std::string_view row_text(const DocumentTab& tab, const VisualRow& vr) const {
        const std::string_view lt = tab.buffer.line_text(vr.line);
        const std::size_t c0 = t_line_to_char(tab, vr.line);
        const std::size_t b0 = utf8::char_to_byte(lt, vr.char_start - c0);
        const std::size_t b1 = utf8::char_to_byte(lt, vr.char_end - c0);
        return lt.substr(b0, b1 - b0);
    }

    std::size_t pos_in_row(const DocumentTab& tab, const VisualRow& vr, std::size_t cell) const {
        return vr.char_start + cell_col_to_char_index(row_text(tab, vr), cell);
    }

    std::size_t cell_in_row(const DocumentTab& tab, const VisualRow& vr, std::size_t pos) const {
        const std::size_t p = std::clamp(pos, vr.char_start, vr.char_end);
        return char_index_to_cell_col(row_text(tab, vr), p - vr.char_start);
    }

    /// Expands folds / hidden ranges covering `line`. Returns true when something changed.
    bool ensure_line_visible(DocumentTab& tab, std::size_t line) {
        auto& st = refresh_fold_cache(tab);
        if (!is_line_hidden(st, line)) {
            return false;
        }
        for (auto it = st.collapsed.begin(); it != st.collapsed.end();) {
            const auto* r = find_fold_range(st, *it);
            it = (r != nullptr && r->first < line && line <= r->second) ? st.collapsed.erase(it)
                                                                         : std::next(it);
        }
        std::erase_if(st.hidden_ranges,
                      [&](const auto& p) { return p.first <= line && line <= p.second; });
        ++st.fold_version;
        return true;
    }

    void after_fold_change(DocumentTab& tab) {
        auto& st = refresh_fold_cache(tab);
        const Sel ps = tab.buffer.selections()[tab.buffer.primary_selection()];
        const std::size_t line = t_char_to_line(tab, ps.head);
        if (is_line_hidden(st, line)) {
            std::size_t l = line;
            while (l > 0 && is_line_hidden(st, l)) {
                --l;
            }
            if (is_line_hidden(st, l)) {
                l = line;
                while (l + 1 < tab.buffer.line_count() && is_line_hidden(st, l)) {
                    ++l;
                }
            }
            const std::size_t p = t_line_to_char(tab, l);
            tab.buffer.set_selections({Sel::caret(p)});
        }
        update_scrollbars();
        update_status_bar();
        invalidate_canvases();
    }

    /// Folder-margin click / "切換目前摺疊": toggles the fold whose header is (or contains) line.
    void toggle_fold_at_line(std::size_t line) {
        if (tabs_.empty() || active_tab().hex_mode) {
            return;
        }
        auto& tab = active_tab();
        auto& st = refresh_fold_cache(tab);
        const auto* r = fold_range_containing(st, line);
        if (r == nullptr) {
            return;
        }
        if (st.collapsed.erase(r->first) == 0) {
            st.collapsed.insert(r->first);
        }
        ++st.fold_version;
        after_fold_change(tab);
    }

    /// 摺疊全部
    void fold_all() {
        if (tabs_.empty() || active_tab().hex_mode) {
            return;
        }
        auto& tab = active_tab();
        auto& st = refresh_fold_cache(tab);
        for (const auto& r : st.fold_ranges) {
            st.collapsed.insert(r.first);
        }
        ++st.fold_version;
        after_fold_change(tab);
    }

    /// 展開全部
    void unfold_all() {
        if (tabs_.empty()) {
            return;
        }
        auto& tab = active_tab();
        auto& st = refresh_fold_cache(tab);
        st.collapsed.clear();
        ++st.fold_version;
        after_fold_change(tab);
    }

    /// 摺疊/展開目前層級 (the innermost fold containing the caret).
    void fold_current(bool collapse) {
        if (tabs_.empty() || active_tab().hex_mode) {
            return;
        }
        auto& tab = active_tab();
        auto& st = refresh_fold_cache(tab);
        const Sel ps = tab.buffer.selections()[tab.buffer.primary_selection()];
        const auto* r = fold_range_containing(st, t_char_to_line(tab, ps.head));
        if (r == nullptr) {
            return;
        }
        if (collapse) {
            st.collapsed.insert(r->first);
        } else {
            st.collapsed.erase(r->first);
        }
        ++st.fold_version;
        after_fold_change(tab);
    }

    /// 摺疊/展開層級 1..8 (level 1 = outermost blocks).
    void fold_level(int level, bool collapse) {
        if (tabs_.empty() || active_tab().hex_mode || level < 1) {
            return;
        }
        auto& tab = active_tab();
        auto& st = refresh_fold_cache(tab);
        for (std::size_t i = 0; i < st.fold_ranges.size(); ++i) {
            const auto& r = st.fold_ranges[i];
            const std::size_t lvl0 = i < st.fold_levels.size() ? st.fold_levels[i] : 0;
            if (lvl0 + 1 == static_cast<std::size_t>(level)) {
                if (collapse) {
                    st.collapsed.insert(r.first);
                } else {
                    st.collapsed.erase(r.first);
                }
            }
        }
        ++st.fold_version;
        after_fold_change(tab);
    }

    /// 隱藏行: hides the lines covered by the selections.
    void hide_selected_lines() {
        if (tabs_.empty() || active_tab().hex_mode) {
            return;
        }
        auto& tab = active_tab();
        auto& st = refresh_fold_cache(tab);
        std::size_t l0 = tab.buffer.line_count();
        std::size_t l1 = 0;
        for (const Sel& s : tab.buffer.selections()) {
            const auto [a, b] = sel_line_span(tab, s);
            l0 = std::min(l0, a);
            l1 = std::max(l1, b);
        }
        if (l0 > l1 || (l0 == 0 && l1 + 1 >= tab.buffer.line_count())) {
            return;  // never hide every line
        }
        st.hidden_ranges.emplace_back(l0, l1);
        ++st.fold_version;
        const std::size_t target = (l1 + 1 < tab.buffer.line_count()) ? l1 + 1 : l0 - 1;
        tab.buffer.set_selections({Sel::caret(t_line_to_char(tab, target))});
        after_fold_change(tab);
    }

    /// 顯示所有隱藏行
    void show_all_hidden_lines() {
        if (tabs_.empty()) {
            return;
        }
        auto& tab = active_tab();
        auto& st = refresh_fold_cache(tab);
        st.hidden_ranges.clear();
        ++st.fold_version;
        after_fold_change(tab);
    }

    /// First/last line touched by a selection (a selection ending at column 0 excludes that line).
    std::pair<std::size_t, std::size_t> sel_line_span(const DocumentTab& tab, const Sel& s) const {
        const std::size_t a = t_char_to_line(tab, s.start());
        std::size_t b = t_char_to_line(tab, s.end());
        if (b > a && s.end() == t_line_to_char(tab, b)) {
            --b;
        }
        return {a, b};
    }

    // ---- mark styles -----------------------------------------------------------------
    static void find_all_char_ranges(std::string_view text, std::string_view needle,
                                     std::vector<std::pair<std::size_t, std::size_t>>& out) {
        if (needle.empty()) {
            return;
        }
        const std::size_t nc = utf8::char_count(needle);
        std::size_t char_pos = 0;
        std::size_t byte_pos = 0;
        std::size_t f = 0;
        while ((f = text.find(needle, f)) != std::string_view::npos) {
            char_pos += utf8::char_count(text.substr(byte_pos, f - byte_pos));
            byte_pos = f;
            out.emplace_back(char_pos, char_pos + nc);
            f += needle.size();
        }
    }

    void refresh_marks(const DocumentTab& tab) const {
        auto& st = refresh_fold_cache(tab);
        if (st.marks_key == st.fold_key) {
            return;
        }
        for (std::size_t s = 0; s < 5; ++s) {
            st.mark_ranges[s].clear();
            for (const auto& n : st.mark_needles[s]) {
                find_all_char_ranges(tab.buffer.text(), n, st.mark_ranges[s]);
            }
            std::sort(st.mark_ranges[s].begin(), st.mark_ranges[s].end());
        }
        st.marks_key = st.fold_key;
    }

    std::string selected_text_or_word(const DocumentTab& tab) const {
        const Sel ps = tab.buffer.selections()[tab.buffer.primary_selection()];
        const std::string& text = tab.buffer.text();
        if (!ps.is_empty()) {
            const std::size_t b0 = utf8::char_to_byte(text, ps.start());
            const std::size_t b1 = utf8::char_to_byte(text, ps.end());
            return text.substr(b0, b1 - b0);
        }
        const auto [a, b] = word_range_at(tab, ps.head);
        const std::size_t b0 = utf8::char_to_byte(text, a);
        const std::size_t b1 = utf8::char_to_byte(text, b);
        return text.substr(b0, b1 - b0);
    }

    /// 標記樣式 1..5 ("使用第 N 種樣式"): marks every occurrence of the selection / word at caret.
    /// Returns the number of occurrences now marked with that style.
    std::size_t mark_all_occurrences(int style) {
        if (tabs_.empty() || active_tab().hex_mode || style < 1 || style > 5) {
            return 0;
        }
        auto& tab = active_tab();
        const std::string needle = selected_text_or_word(tab);
        if (needle.empty()) {
            return 0;
        }
        auto& st = refresh_fold_cache(tab);
        auto& needles = st.mark_needles[static_cast<std::size_t>(style - 1)];
        if (std::find(needles.begin(), needles.end(), needle) == needles.end()) {
            needles.push_back(needle);
        }
        st.marks_key = editor::DocKey{};
        refresh_marks(tab);
        invalidate_canvases();
        return st.mark_ranges[static_cast<std::size_t>(style - 1)].size();
    }

    /// 清除標記: style 1..5, 0 = all styles.
    void clear_marks(int style) {
        if (tabs_.empty()) {
            return;
        }
        auto& st = *active_tab().ed;
        for (int s = 1; s <= 5; ++s) {
            if (style == 0 || style == s) {
                st.mark_needles[static_cast<std::size_t>(s - 1)].clear();
                st.mark_ranges[static_cast<std::size_t>(s - 1)].clear();
            }
        }
        invalidate_canvases();
    }

    /// 跳到下一個/上一個標記: style 1..5, 0 = any style. Returns false when there is none.
    bool goto_next_mark(int style, bool forward) {
        if (tabs_.empty() || active_tab().hex_mode) {
            return false;
        }
        auto& tab = active_tab();
        refresh_marks(tab);
        const auto& st = *tab.ed;
        const Sel ps = tab.buffer.selections()[tab.buffer.primary_selection()];
        const std::size_t cur = forward ? ps.end() : ps.start();
        std::optional<std::pair<std::size_t, std::size_t>> best;
        std::optional<std::pair<std::size_t, std::size_t>> wrap;
        for (int s = 1; s <= 5; ++s) {
            if (style != 0 && style != s) {
                continue;
            }
            for (const auto& r : st.mark_ranges[static_cast<std::size_t>(s - 1)]) {
                if (forward) {
                    if (r.first >= cur && (!best || r.first < best->first)) {
                        best = r;
                    }
                    if (!wrap || r.first < wrap->first) {
                        wrap = r;
                    }
                } else {
                    if (r.second <= cur && (!best || r.first > best->first)) {
                        best = r;
                    }
                    if (!wrap || r.first > wrap->first) {
                        wrap = r;
                    }
                }
            }
        }
        if (!best) {
            best = wrap;
        }
        if (!best) {
            return false;
        }
        tab.buffer.set_selections({Sel::range(best->first, best->second)});
        ensure_caret_visible();
        sync_tabs_ui();
        return true;
    }

    // ---- words / positions -----------------------------------------------------------
    static int char_class(char32_t c) noexcept {
        if (c == U' ' || c == U'\t') {
            return 0;
        }
        return is_word_codepoint(c) ? 1 : 2;
    }

    std::pair<std::size_t, std::size_t> word_range_at(const DocumentTab& tab,
                                                      std::size_t pos) const {
        const std::size_t line = t_char_to_line(tab, pos);
        const std::size_t c0 = t_line_to_char(tab, line);
        const auto cps = utf8::decode(tab.buffer.line_text(line));
        std::size_t i = pos - c0;
        if (cps.empty()) {
            return {pos, pos};
        }
        if (i >= cps.size() || (i > 0 && char_class(cps[i]) != 1 && char_class(cps[i - 1]) == 1)) {
            i = (i > 0) ? i - 1 : 0;
        }
        const bool is_word = is_word_codepoint(cps[i]);
        std::size_t a = i;
        std::size_t b = i;
        while (a > 0 && is_word_codepoint(cps[a - 1]) == is_word) {
            --a;
        }
        while (b < cps.size() && is_word_codepoint(cps[b]) == is_word) {
            ++b;
        }
        return {c0 + a, c0 + b};
    }

    std::size_t word_boundary(const DocumentTab& tab, std::size_t pos, bool forward) const {
        const std::size_t line = t_char_to_line(tab, pos);
        const std::size_t c0 = t_line_to_char(tab, line);
        const auto cps = utf8::decode(tab.buffer.line_text(line));
        std::size_t i = std::min(pos - c0, cps.size());
        const std::size_t n = cps.size();
        if (forward) {
            if (i >= n) {
                return (line + 1 < tab.buffer.line_count()) ? t_line_to_char(tab, line + 1)
                                                            : pos;
            }
            const int c = char_class(cps[i]);
            if (c != 0) {
                while (i < n && char_class(cps[i]) == c) {
                    ++i;
                }
            }
            while (i < n && char_class(cps[i]) == 0) {
                ++i;
            }
            return c0 + i;
        }
        if (i == 0) {
            return c0 > 0 ? c0 - 1 : 0;
        }
        while (i > 0 && char_class(cps[i - 1]) == 0) {
            --i;
        }
        if (i > 0) {
            const int c = char_class(cps[i - 1]);
            while (i > 0 && char_class(cps[i - 1]) == c) {
                --i;
            }
        }
        return c0 + i;
    }

    char32_t char_at(const DocumentTab& tab, std::size_t pos) const {
        if (pos >= t_char_length(tab)) {
            return 0;
        }
        const std::size_t line = t_char_to_line(tab, pos);
        const std::string_view lt = tab.buffer.line_text(line);
        std::size_t b = utf8::char_to_byte(lt, pos - t_line_to_char(tab, line));
        if (b >= lt.size()) {
            return U'\n';
        }
        return utf8::next_codepoint(lt, b);
    }

    // ---- multi-selection edits -------------------------------------------------------
    struct SelEdit {
        std::size_t start{0};
        std::size_t end{0};
        std::string text{};
        std::size_t caret{0};  ///< caret offset (chars) inside `text`
        std::optional<std::size_t> anchor{};
    };

    /// Applies one edit per selection as a single undo step and places the new carets.
    void apply_selection_edits(DocumentTab& tab, std::vector<SelEdit> edits, EditKind kind) {
        std::sort(edits.begin(), edits.end(),
                  [](const SelEdit& a, const SelEdit& b) { return a.start < b.start; });
        std::vector<TextEdit> te;
        std::vector<Sel> nsels;
        std::ptrdiff_t shift = 0;
        std::size_t prev_end = 0;
        for (const auto& e : edits) {
            if (!te.empty() && e.start < prev_end) {
                continue;
            }
            te.push_back(TextEdit{e.start, e.end, e.text});
            const std::size_t ns =
                static_cast<std::size_t>(static_cast<std::ptrdiff_t>(e.start) + shift);
            const std::size_t caret = ns + e.caret;
            nsels.push_back(Sel::range(e.anchor ? ns + *e.anchor : caret, caret));
            shift += static_cast<std::ptrdiff_t>(utf8::char_count(e.text)) -
                     static_cast<std::ptrdiff_t>(e.end - e.start);
            prev_end = e.end;
        }
        if (te.empty()) {
            return;
        }
        tab.buffer.apply_edits(te, kind);
        const std::size_t primary = nsels.size() - 1;
        tab.buffer.set_selections(std::move(nsels), primary);
    }

    std::string indent_unit(const DocumentTab& tab) const {
        if (view_opts_.tab_inserts_spaces || tab.language == "json") {
            return std::string(settings_.tab_width, ' ');
        }
        return "\t";
    }

    void insert_newline_with_indent(DocumentTab& tab) {
        std::vector<SelEdit> edits;
        for (const Sel& s : tab.buffer.selections()) {
            const std::size_t line = t_char_to_line(tab, s.start());
            const std::string_view lt = tab.buffer.line_text(line);
            const std::size_t caret_b =
                utf8::char_to_byte(lt, s.start() - t_line_to_char(tab, line));
            std::string ins = "\n";
            std::string tail;
            std::optional<MarkdownListContinuation> cont;
            if (tab.language == "markdown") {
                cont = markdown_list_next(lt);
            }
            if (cont.has_value() && !cont->item_is_empty) {
                ins += cont->prefix;
            } else if (view_opts_.auto_indent > 0) {
                std::string_view ws = editor::leading_ws(lt);
                ws = ws.substr(0, std::min(ws.size(), caret_b));
                ins += ws;
                if (view_opts_.auto_indent == 2) {
                    std::string_view before = lt.substr(0, caret_b);
                    while (!before.empty() && (before.back() == ' ' || before.back() == '\t')) {
                        before.remove_suffix(1);
                    }
                    const bool colon_lang = tab.language == "python" || tab.language == "yaml";
                    if (!before.empty() &&
                        (before.back() == '{' || (colon_lang && before.back() == ':'))) {
                        ins += indent_unit(tab);
                        const std::size_t after_b =
                            utf8::char_to_byte(lt, s.end() - t_line_to_char(tab, line));
                        std::string_view after = after_b < lt.size() ? lt.substr(after_b) : "";
                        while (!after.empty() && (after.front() == ' ' || after.front() == '\t')) {
                            after.remove_prefix(1);
                        }
                        if (before.back() == '{' && !after.empty() && after.front() == '}' &&
                            t_char_to_line(tab, s.end()) == line) {
                            tail = "\n" + std::string(ws);
                        }
                    }
                }
            }
            const std::size_t caret = utf8::char_count(ins);
            edits.push_back(SelEdit{s.start(), s.end(), ins + tail, caret, std::nullopt});
        }
        apply_selection_edits(tab, std::move(edits), EditKind::Insert);
    }

    /// Indents (Tab) or unindents (Shift+Tab) every line touched by the selections.
    void indent_selected_lines(DocumentTab& tab, bool indent) {
        std::set<std::size_t> lines;
        for (const Sel& s : tab.buffer.selections()) {
            const auto [a, b] = sel_line_span(tab, s);
            for (std::size_t l = a; l <= b; ++l) {
                lines.insert(l);
            }
        }
        const std::string unit = indent_unit(tab);
        std::vector<TextEdit> edits;
        for (const std::size_t l : lines) {
            const std::string_view lt = tab.buffer.line_text(l);
            const std::size_t c0 = t_line_to_char(tab, l);
            if (indent) {
                if (!lt.empty()) {
                    edits.push_back(TextEdit{c0, c0, unit});
                }
            } else {
                std::size_t n = 0;
                if (!lt.empty() && lt[0] == '\t') {
                    n = 1;
                } else {
                    while (n < lt.size() && n < settings_.tab_width && lt[n] == ' ') {
                        ++n;
                    }
                    if (n < settings_.tab_width && n < lt.size() && lt[n] == '\t') {
                        ++n;
                    }
                }
                if (n > 0) {
                    edits.push_back(TextEdit{c0, c0 + n, ""});
                }
            }
        }
        if (edits.empty()) {
            return;
        }
        auto map_pos = [&](std::size_t p) {
            std::ptrdiff_t d = 0;
            for (const auto& e : edits) {
                if (e.start == e.end) {
                    if (p > e.start) {
                        d += static_cast<std::ptrdiff_t>(utf8::char_count(e.replacement));
                    }
                } else if (p >= e.end) {
                    d -= static_cast<std::ptrdiff_t>(e.end - e.start);
                } else if (p > e.start) {
                    d -= static_cast<std::ptrdiff_t>(p - e.start);
                }
            }
            return static_cast<std::size_t>(static_cast<std::ptrdiff_t>(p) + d);
        };
        std::vector<Sel> nsels;
        for (const Sel& s : tab.buffer.selections()) {
            nsels.push_back(Sel::range(map_pos(s.anchor), map_pos(s.head)));
        }
        const std::size_t primary = tab.buffer.primary_selection();
        tab.buffer.apply_edits(edits, EditKind::Other);
        tab.buffer.set_selections(std::move(nsels), primary);
    }

    /// 上移/下移目前行 (Ctrl+Shift+Up/Down): moves the selected lines as one undo step.
    void move_lines(bool up) {
        if (tabs_.empty() || active_tab().hex_mode || active_tab().read_only) {
            return;
        }
        auto& tab = active_tab();
        std::size_t l0 = tab.buffer.line_count();
        std::size_t l1 = 0;
        for (const Sel& s : tab.buffer.selections()) {
            const auto [a, b] = sel_line_span(tab, s);
            l0 = std::min(l0, a);
            l1 = std::max(l1, b);
        }
        const std::size_t count = tab.buffer.line_count();
        if (l0 > l1 || (up && l0 == 0) || (!up && l1 + 1 >= count)) {
            return;
        }
        auto block_text = [&](std::size_t a, std::size_t b) {
            const std::size_t b0 = utf8::char_to_byte(tab.buffer.text(), t_line_to_char(tab, a));
            const std::size_t e_char =
                t_line_to_char(tab, b) + utf8::char_count(tab.buffer.line_text(b));
            const std::size_t b1 = utf8::char_to_byte(tab.buffer.text(), e_char);
            return tab.buffer.text().substr(b0, b1 - b0);
        };
        const std::size_t first = up ? l0 - 1 : l0;
        const std::size_t last = up ? l1 : l1 + 1;
        const std::string blk = block_text(l0, l1);
        const std::string other(up ? tab.buffer.line_text(l0 - 1) : tab.buffer.line_text(l1 + 1));
        const std::size_t start = t_line_to_char(tab, first);
        const std::size_t end =
            t_line_to_char(tab, last) + utf8::char_count(tab.buffer.line_text(last));
        const std::string repl = up ? (blk + "\n" + other) : (other + "\n" + blk);
        const std::ptrdiff_t delta = static_cast<std::ptrdiff_t>(utf8::char_count(other) + 1) *
                                     (up ? -1 : 1);
        std::vector<Sel> nsels;
        for (const Sel& s : tab.buffer.selections()) {
            auto mv = [&](std::size_t p) {
                return static_cast<std::size_t>(static_cast<std::ptrdiff_t>(p) + delta);
            };
            nsels.push_back(Sel::range(mv(s.anchor), mv(s.head)));
        }
        const std::size_t primary = tab.buffer.primary_selection();
        tab.buffer.apply_edits({TextEdit{start, end, repl}}, EditKind::Other);
        tab.buffer.set_selections(std::move(nsels), primary);
        ensure_caret_visible();
        sync_tabs_ui();
    }

    // ---- caret movement --------------------------------------------------------------
    Sel move_sel(const DocumentTab& tab, const std::vector<VisualRow>* rows, Sel s, WPARAM vk,
                 bool shift, bool ctrl, std::size_t page) const {
        const std::size_t max_pos = t_char_length(tab);
        std::size_t head = s.head;
        std::optional<std::size_t> goal;
        const std::size_t line = t_char_to_line(tab, head);
        const std::size_t line_start = t_line_to_char(tab, line);
        switch (vk) {
        case VK_LEFT:
            if (!shift && !s.is_empty() && !ctrl) {
                return Sel::caret(s.start());
            }
            head = ctrl ? word_boundary(tab, head, false) : (head > 0 ? head - 1 : 0);
            break;
        case VK_RIGHT:
            if (!shift && !s.is_empty() && !ctrl) {
                return Sel::caret(s.end());
            }
            head = ctrl ? word_boundary(tab, head, true) : std::min(max_pos, head + 1);
            break;
        case VK_UP:
        case VK_DOWN:
        case VK_PRIOR:
        case VK_NEXT: {
            const std::size_t total = total_view_rows(rows, tab);
            const std::size_t r = view_row_of_pos(rows, tab, head);
            const VisualRow cur = view_row_at(rows, tab, r);
            const std::size_t g = s.goal.value_or(cell_in_row(tab, cur, head));
            const std::size_t step = (vk == VK_UP || vk == VK_DOWN) ? 1 : page;
            std::size_t target = r;
            if (vk == VK_UP || vk == VK_PRIOR) {
                if (r == 0) {
                    head = 0;
                    break;
                }
                target = r > step ? r - step : 0;
            } else {
                if (r + 1 >= total) {
                    head = max_pos;
                    break;
                }
                target = std::min(total - 1, r + step);
            }
            head = pos_in_row(tab, view_row_at(rows, tab, target), g);
            goal = g;
            break;
        }
        case VK_HOME: {
            if (ctrl) {
                head = 0;
                break;
            }
            const std::string_view lt = tab.buffer.line_text(line);
            const std::size_t first_nb =
                line_start + utf8::char_count(editor::leading_ws(lt));
            head = (view_opts_.smart_home && head != first_nb) ? first_nb : line_start;
            break;
        }
        case VK_END:
            head = ctrl ? max_pos : line_start + utf8::char_count(tab.buffer.line_text(line));
            break;
        default:
            break;
        }
        Sel out = shift ? Sel::range(s.anchor, head) : Sel::caret(head);
        out.goal = goal;
        return out;
    }

    /// Rebuilds one selection per line from the rectangular anchor/head (column mode).
    void apply_rect_selection(DocumentTab& tab) {
        auto& st = refresh_fold_cache(tab);
        const std::size_t l0 = std::min(st.rect_anchor_line, st.rect_head_line);
        const std::size_t l1 = std::min(std::max(st.rect_anchor_line, st.rect_head_line),
                                        tab.buffer.line_count() - 1);
        std::vector<Sel> sels;
        std::size_t primary = 0;
        for (std::size_t l = l0; l <= l1; ++l) {
            if (is_line_hidden(st, l)) {
                continue;
            }
            const std::string_view lt = tab.buffer.line_text(l);
            const std::size_t c0 = t_line_to_char(tab, l);
            const std::size_t a = c0 + cell_col_to_char_index(lt, st.rect_anchor_col);
            const std::size_t h = c0 + cell_col_to_char_index(lt, st.rect_head_col);
            if (l == st.rect_head_line) {
                primary = sels.size();
            }
            sels.push_back(Sel::range(a, h));
        }
        if (sels.empty()) {
            return;
        }
        st.rect_active = true;
        tab.buffer.set_selections(std::move(sels), primary);
    }

    /// Ends a mouse drag; completes a pending text drag-and-drop (Ctrl = copy instead of move).
    void finish_mouse_drag(HWND canvas, bool copy) {
        ::KillTimer(canvas, kTimerAutoScroll);
        autoscroll_timer_on_ = false;
        dragging_ = false;
        drag_lines_ = false;
        drag_rect_ = false;
        if (!dnd_pending_ || tabs_.empty()) {
            dnd_pending_ = false;
            dnd_active_ = false;
            return;
        }
        auto& tab = active_tab();
        const bool active = dnd_active_;
        dnd_pending_ = false;
        dnd_active_ = false;
        const Sel s = tab.buffer.selections()[tab.buffer.primary_selection()];
        const std::size_t drop = dnd_drop_pos_;
        if (!active || tab.read_only || (drop >= s.start() && drop <= s.end())) {
            tab.buffer.set_selections({Sel::caret(dnd_click_pos_)});
            sync_tabs_ui();
            return;
        }
        const std::string text = selected_text_or_word(tab);
        const std::size_t n = utf8::char_count(text);
        std::vector<TextEdit> edits;
        std::size_t new_start = drop;
        if (copy) {
            edits.push_back(TextEdit{drop, drop, text});
        } else if (drop < s.start()) {
            edits.push_back(TextEdit{drop, drop, text});
            edits.push_back(TextEdit{s.start(), s.end(), ""});
        } else {
            edits.push_back(TextEdit{s.start(), s.end(), ""});
            edits.push_back(TextEdit{drop, drop, text});
            new_start = drop - n;
        }
        tab.buffer.apply_edits(edits, EditKind::Other);
        tab.buffer.set_selections({Sel::range(new_start, new_start + n)});
        tab.ed->fold_key = editor::DocKey{};
        ensure_caret_visible();
        sync_tabs_ui();
    }

    void zoom_by(int step) {
        settings_.font_size = std::clamp(settings_.font_size + step, 9, 48);
        rebuild_fonts();
        sync_tabs_ui();
    }

    /// Updates the selection while the left button is held (normal / line / column drag).
    void update_drag_selection(HWND canvas, int x, int y) {
        auto& tab = active_tab();
        if (tab.hex_mode) {
            return;
        }
        if (drag_lines_) {
            const auto* rows = view_rows(canvas, tab);
            const std::size_t r = std::min(total_view_rows(rows, tab) - 1,
                                           tab.top_line + static_cast<std::size_t>(
                                                              std::max(0, y) / line_h_));
            const std::size_t line =
                (y < 0 && tab.top_line > 0) ? view_row_at(rows, tab, tab.top_line - 1).line
                                            : view_row_at(rows, tab, r).line;
            auto line_end_incl = [&](std::size_t l) {
                return (l + 1 < tab.buffer.line_count()) ? t_line_to_char(tab, l + 1)
                                                         : t_char_length(tab);
            };
            if (line >= drag_line_anchor_) {
                tab.buffer.set_selections({Sel::range(t_line_to_char(tab, drag_line_anchor_),
                                                      line_end_incl(line))});
            } else {
                tab.buffer.set_selections({Sel::range(line_end_incl(drag_line_anchor_),
                                                      t_line_to_char(tab, line))});
            }
            return;
        }
        if (drag_rect_) {
            auto& st = *tab.ed;
            const std::size_t pos = hit_test_char_pos(canvas, tab, x, y);
            st.rect_head_line = t_char_to_line(tab, pos);
            st.rect_head_col = hit_cell_col(tab, x);
            apply_rect_selection(tab);
            return;
        }
        const std::size_t pos = hit_test_char_pos(canvas, tab, x, y);
        if (dnd_pending_) {
            dnd_active_ = dnd_active_ || pos != dnd_click_pos_;
            dnd_drop_pos_ = pos;
            return;
        }
        tab.buffer.set_selections({Sel::range(drag_anchor_, pos)});
    }

    std::size_t hit_cell_col(const DocumentTab& tab, int x) const {
        const int rel = std::max(0, x - text_origin_x(tab) + char_w_ / 2);
        return (settings_.word_wrap ? 0 : tab.left_col) + static_cast<std::size_t>(rel / char_w_);
    }

    static constexpr UINT_PTR kTimerAutoScroll = 0x4E45;

    void auto_scroll_tick(HWND canvas) {
        if (!dragging_ || tabs_.empty()) {
            ::KillTimer(canvas, kTimerAutoScroll);
        autoscroll_timer_on_ = false;
            return;
        }
        RECT rc{};
        ::GetClientRect(canvas, &rc);
        auto& tab = active_tab();
        bool moved = false;
        if (drag_pt_.y < 0 && tab.top_line > 0) {
            --tab.top_line;
            moved = true;
        } else if (drag_pt_.y >= rc.bottom) {
            ++tab.top_line;
            moved = true;
        }
        if (!settings_.word_wrap) {
            if (drag_pt_.x < text_origin_x(tab) && tab.left_col > 0) {
                --tab.left_col;
                moved = true;
            } else if (drag_pt_.x >= rc.right) {
                ++tab.left_col;
                moved = true;
            }
        }
        if (!moved) {
            ::KillTimer(canvas, kTimerAutoScroll);
        autoscroll_timer_on_ = false;
            return;
        }
        update_scrollbars_for(canvas, tab);
        update_drag_selection(canvas, std::clamp<int>(drag_pt_.x, 0, rc.right - 1),
                              std::clamp<int>(drag_pt_.y, 0, rc.bottom - 1));
        update_status_bar();
        invalidate_canvases();
    }

    /// Mouse-down handling for the text canvas (margins, multi-click, carets, column mode).
    void canvas_mouse_down(HWND canvas, int x, int y, WPARAM keys, bool is_dblclick) {
        auto& tab = active_tab();
        auto& st = refresh_fold_cache(tab);
        const MarginLayout ml = margin_layout(tab);
        const auto* rows = view_rows(canvas, tab);
        const std::size_t total = total_view_rows(rows, tab);
        const std::size_t r = std::min(
            total - 1, tab.top_line + static_cast<std::size_t>(std::max(0, y - canvas_top_pad()) /
                                                               line_h_));
        const VisualRow vr = view_row_at(rows, tab, r);
        const bool shift = (keys & MK_SHIFT) != 0;
        const bool ctrl = (keys & MK_CONTROL) != 0;
        const bool alt = (::GetKeyState(VK_MENU) & 0x8000) != 0;
        st.typeover_pos = static_cast<std::size_t>(-1);
        if (x < ml.total) {
            if (x < ml.ln_w) {
                const Sel cur = tab.buffer.selections()[tab.buffer.primary_selection()];
                drag_line_anchor_ = shift ? t_char_to_line(tab, cur.anchor) : vr.line;
                drag_lines_ = true;
                dragging_ = true;
                drag_rect_ = false;
                st.rect_active = false;
                ::SetCapture(canvas);
                update_drag_selection(canvas, x, y);
            } else if (x < ml.fold_x) {
                bool unhid = false;
                for (auto it = st.hidden_ranges.begin(); it != st.hidden_ranges.end(); ++it) {
                    if (it->first == vr.line + 1 || it->second + 1 == vr.line) {
                        st.hidden_ranges.erase(it);
                        ++st.fold_version;
                        unhid = true;
                        break;
                    }
                }
                if (!unhid && !tab.bookmarks.erase(vr.line)) {
                    tab.bookmarks.insert(vr.line);
                }
            } else if (vr.line < st.fold_flags.size() && (st.fold_flags[vr.line] & 1U) != 0) {
                toggle_fold_at_line(vr.line);
                return;
            }
            update_scrollbars();
            update_status_bar();
            invalidate_canvases();
            return;
        }

        const DWORD now = ::GetMessageTime() >= 0 ? static_cast<DWORD>(::GetMessageTime()) : 0;
        if (!is_dblclick && now - last_dblclk_time_ <= ::GetDoubleClickTime() &&
            std::abs(x - last_dblclk_pt_.x) <= ::GetSystemMetrics(SM_CXDOUBLECLK) &&
            std::abs(y - last_dblclk_pt_.y) <= ::GetSystemMetrics(SM_CYDOUBLECLK)) {
            last_dblclk_time_ = 0;
            const std::size_t s0 = t_line_to_char(tab, vr.line);
            const std::size_t s1 = (vr.line + 1 < tab.buffer.line_count())
                                       ? t_line_to_char(tab, vr.line + 1)
                                       : t_char_length(tab);
            tab.buffer.set_selections({Sel::range(s0, s1)});
            st.rect_active = false;
            caret_visible_ = true;
            sync_tabs_ui();
            return;
        }

        const std::size_t pos = hit_test_char_pos(canvas, tab, x, y);
        if (is_dblclick) {
            const auto [a, b] = word_range_at(tab, pos);
            tab.buffer.set_selections({Sel::range(a, b)});
            last_dblclk_time_ = now;
            last_dblclk_pt_ = POINT{x, y};
            st.rect_active = false;
            update_status_bar();
            invalidate_canvases();
            return;
        }
        drag_lines_ = false;
        drag_rect_ = false;
        dnd_pending_ = false;
        dnd_active_ = false;
        const Sel cur_sel = tab.buffer.selections()[tab.buffer.primary_selection()];
        if (!alt && !shift && !ctrl && tab.buffer.selections().size() == 1 && !cur_sel.is_empty() &&
            pos > cur_sel.start() && pos < cur_sel.end()) {
            dnd_pending_ = true;
            dnd_click_pos_ = pos;
            dnd_drop_pos_ = pos;
            dragging_ = true;
            ::SetCapture(canvas);
            return;
        }
        if (alt) {
            const Sel cur = tab.buffer.selections()[tab.buffer.primary_selection()];
            if (shift && st.rect_active) {
                // extend existing column selection
            } else if (shift) {
                st.rect_anchor_line = t_char_to_line(tab, cur.anchor);
                st.rect_anchor_col = char_index_to_cell_col(
                    tab.buffer.line_text(st.rect_anchor_line),
                    cur.anchor - t_line_to_char(tab, st.rect_anchor_line));
            } else {
                st.rect_anchor_line = t_char_to_line(tab, pos);
                st.rect_anchor_col = hit_cell_col(tab, x);
            }
            st.rect_head_line = t_char_to_line(tab, pos);
            st.rect_head_col = hit_cell_col(tab, x);
            apply_rect_selection(tab);
            drag_rect_ = true;
            dragging_ = true;
            alt_drag_used_ = true;
            ::SetCapture(canvas);
        } else if (ctrl && view_opts_.multi_edit) {
            auto sels = tab.buffer.selections();
            sels.push_back(Sel::caret(pos));
            const std::size_t primary = sels.size() - 1;
            tab.buffer.set_selections(std::move(sels), primary);
            st.rect_active = false;
        } else if (shift) {
            const Sel cur = tab.buffer.selections()[tab.buffer.primary_selection()];
            tab.buffer.set_selections({Sel::range(cur.anchor, pos)});
            drag_anchor_ = cur.anchor;
            dragging_ = true;
            st.rect_active = false;
            ::SetCapture(canvas);
        } else {
            tab.buffer.set_selections({Sel::caret(pos)});
            dragging_ = true;
            drag_anchor_ = pos;
            st.rect_active = false;
            ::SetCapture(canvas);
        }
        caret_visible_ = true;
        sync_tabs_ui();
    }

    void scroll_wheel(HWND canvas, int pane, int delta, bool horizontal) {
        auto& tab = tabs_[tab_index_for_pane(pane)];
        UINT lines = 3;
        ::SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
        if (lines == WHEEL_PAGESCROLL || lines == 0) {
            lines = static_cast<UINT>(std::max(1, visible_line_count(canvas) - 1));
        }
        const int per = static_cast<int>(lines);
        int& acc = horizontal ? hwheel_accum_ : wheel_accum_;
        acc += delta;
        const int steps = acc * per / WHEEL_DELTA;
        if (steps == 0) {
            return;
        }
        acc -= steps * WHEEL_DELTA / per;
        if (horizontal) {
            if (settings_.word_wrap) {
                return;
            }
            const std::ptrdiff_t next = static_cast<std::ptrdiff_t>(tab.left_col) + steps * 2;
            tab.left_col = static_cast<std::size_t>(std::max<std::ptrdiff_t>(0, next));
        } else {
            const std::ptrdiff_t next = static_cast<std::ptrdiff_t>(tab.top_line) - steps;
            tab.top_line = static_cast<std::size_t>(std::max<std::ptrdiff_t>(0, next));
        }
        update_scrollbars_for(canvas, tab);
        ::InvalidateRect(canvas, nullptr, FALSE);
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
        const int origin = text_origin_x(tab);
        const auto* rows = view_rows(canvas, tab);
        const std::size_t total = total_view_rows(rows, tab);
        std::size_t row_idx = tab.top_line;
        if (y >= canvas_top_pad()) {
            row_idx += static_cast<std::size_t>((y - canvas_top_pad()) / line_h_);
        } else if (row_idx > 0) {
            --row_idx;
        }
        const VisualRow vr = view_row_at(rows, tab, std::min(row_idx, total - 1));
        const std::size_t cell_col = (settings_.word_wrap ? 0 : tab.left_col) +
                                     static_cast<std::size_t>(std::max(0, x - origin) / char_w_);
        return pos_in_row(tab, vr, cell_col);
    }

    void draw_grid_segment(HDC hdc, int origin_x, int row_y, std::string_view seg,
                           std::size_t& cell_col, std::size_t left_col, int max_x,
                           highlight::Rgb color, bool bold = false, bool italic = false) const {
        if (seg.empty()) {
            return;
        }
        const HFONT latin_font = italic ? italic_font(bold) : (bold ? editor_font_bold_ : editor_font_);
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
            ::SelectObject(hdc, latin_font);
            // Explicit advances keep bold/regular runs exactly on the cell grid.
            std::vector<INT> dx(latin_run.size(), char_w_);
            ::ExtTextOutW(hdc, latin_start_x, y_latin, 0, nullptr, latin_run.c_str(),
                          static_cast<UINT>(latin_run.size()), dx.data());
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
                ::SelectObject(hdc, w == 2 ? cjk_font_ : latin_font);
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

    void paint_hex_view(HDC mem_dc, const DocumentTab& tab, const editor::EditorChromeColors& th,
                        int h) {
        const int top_pad = canvas_top_pad();
        const int visible_rows = (h / line_h_) + 2;
        const int y_off = std::max(0, (line_h_ - static_cast<int>(tm_latin_.tmHeight)) / 2);

        GdiObjectGuard act_brush(::CreateSolidBrush(th.hex_active));
        GdiObjectGuard comp_brush(::CreateSolidBrush(th.hex_companion));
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

            ::SetTextColor(mem_dc, to_colorref(th.palette.plain));
            const std::wstring row_w = to_wide(tab.hex_buf->format_row(offset));
            ::TextOutW(mem_dc, origin_x, y + y_off, row_w.c_str(), static_cast<int>(row_w.size()));
        }
    }

    struct PaintSpan {
        std::size_t b0{0};
        std::size_t b1{0};
        highlight::Rgb col{};
        bool bold{false};
        bool italic{false};
    };

    static void dotted_vline(HDC dc, int x, int y0, int y1, COLORREF c) {
        for (int y = y0 + (y0 & 1); y < y1; y += 2) {
            ::SetPixelV(dc, x, y, c);
        }
    }

    static void solid_line(HDC dc, int x0, int y0, int x1, int y1) {
        ::MoveToEx(dc, x0, y0, nullptr);
        ::LineTo(dc, x1, y1);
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
        const auto& th = chrome();
        const highlight::Palette& pal = th.palette;
        const auto& opt = view_opts_;

        HDC mem_dc = ::CreateCompatibleDC(hdc);
        GdiObjectGuard bmp(::CreateCompatibleBitmap(hdc, w, h));
        HGDIOBJ old_bmp = ::SelectObject(mem_dc, bmp.get());
        HGDIOBJ old_font = ::SelectObject(mem_dc, editor_font_);

        GdiObjectGuard bg_brush(::CreateSolidBrush(to_colorref(pal.background)));
        ::FillRect(mem_dc, &rc, static_cast<HBRUSH>(bg_brush.get()));

        const MarginLayout ml = margin_layout(tab);
        const int gutter_w = ml.total;
        const int text_origin_x = gutter_w + dpi_scale(3);

        if (ml.ln_w > 0) {
            RECT gr{0, 0, ml.ln_w, h};
            GdiObjectGuard gb(::CreateSolidBrush(th.gutter_bg));
            ::FillRect(mem_dc, &gr, static_cast<HBRUSH>(gb.get()));
        }
        if (ml.bm_w > 0) {
            RECT gr{ml.bm_x, 0, ml.bm_x + ml.bm_w, h};
            GdiObjectGuard gb(::CreateSolidBrush(th.symbol_margin_bg));
            ::FillRect(mem_dc, &gr, static_cast<HBRUSH>(gb.get()));
        }
        if (ml.fold_w > 0) {
            RECT gr{ml.fold_x, 0, ml.fold_x + ml.fold_w, h};
            if (th.fold_margin_bg == th.fold_margin_bg2) {
                GdiObjectGuard gb(::CreateSolidBrush(th.fold_margin_bg));
                ::FillRect(mem_dc, &gr, static_cast<HBRUSH>(gb.get()));
            } else {
                static const WORD kChecker[8] = {0xAAAA, 0x5555, 0xAAAA, 0x5555,
                                                 0xAAAA, 0x5555, 0xAAAA, 0x5555};
                GdiObjectGuard pat(::CreateBitmap(8, 8, 1, 1, kChecker));
                GdiObjectGuard pb(::CreatePatternBrush(static_cast<HBITMAP>(pat.get())));
                const COLORREF otc = ::SetTextColor(mem_dc, th.fold_margin_bg);
                const COLORREF obc = ::SetBkColor(mem_dc, th.fold_margin_bg2);
                ::FillRect(mem_dc, &gr, static_cast<HBRUSH>(pb.get()));
                ::SetTextColor(mem_dc, otc);
                ::SetBkColor(mem_dc, obc);
            }
        }
        if (split_view_) {
            GdiObjectGuard bpen(::CreatePen(PS_SOLID, is_focused_pane ? 2 : 1,
                                            is_focused_pane ? RGB(0x2F, 0x81, 0xF7) : th.border));
            HGDIOBJ op = ::SelectObject(mem_dc, bpen.get());
            solid_line(mem_dc, 0, 0, w, 0);
            ::SelectObject(mem_dc, op);
        }

        ::SetBkMode(mem_dc, TRANSPARENT);
        if (tab.hex_mode && tab.hex_buf.has_value()) {
            paint_hex_view(mem_dc, tab, th, h);
        } else {
            paint_text_rows(canvas, mem_dc, tab, pane, is_focused_pane, th, opt, ml, text_origin_x,
                            w, h);
            if (lex_pending_) {
                // painted with a provisional lexer state: continue lexing in the next chunk
                lex_pending_ = false;
                ::SetTimer(canvas, kTimerLex, 1, nullptr);
            }
        }

        ::BitBlt(hdc, 0, 0, w, h, mem_dc, 0, 0, SRCCOPY);
        ::SelectObject(mem_dc, old_font);
        ::SelectObject(mem_dc, old_bmp);
        ::DeleteDC(mem_dc);
    }

    void paint_text_rows(HWND canvas, HDC mem_dc, const DocumentTab& tab, int pane,
                         bool is_focused_pane, const editor::EditorChromeColors& th,
                         const editor::EditorViewOptions& opt, const MarginLayout& ml,
                         int text_origin_x, int w, int h) {
        const highlight::Palette& pal = th.palette;
        const int gutter_w = ml.total;
        const int top_pad = canvas_top_pad();
        const int visible_rows = (h / line_h_) + 2;
        const std::size_t tab_w = std::max<std::size_t>(1, settings_.tab_width);
        auto& st = refresh_fold_cache(tab);
        refresh_marks(tab);
        std::size_t lex_budget = kLexChunkLines;  // lines lexed ahead per paint
        const auto* rows = view_rows(canvas, tab);
        const std::size_t total_rows = total_view_rows(rows, tab);
        const std::size_t line_count = tab.buffer.line_count();
        const auto& sels = tab.buffer.selections();
        const Sel primary_sel = sels[tab.buffer.primary_selection()];
        const std::size_t caret_line = t_char_to_line(tab, primary_sel.head);
        const int left = static_cast<int>(tab.left_col);
        auto cell_x = [&](std::size_t col) {
            return text_origin_x + (static_cast<int>(col) - left) * char_w_;
        };

        // --- brace matching ---
        auto is_brace = [](char32_t c) {
            return c == U'(' || c == U')' || c == U'[' || c == U']' || c == U'{' || c == U'}';
        };
        std::optional<std::pair<std::size_t, std::size_t>> bracket_pair;
        std::optional<std::size_t> bad_brace;
        if (opt.brace_highlight && sels.size() == 1) {
            bool masked0 = false;
            bool masked1 = false;
            if (const auto m = find_code_bracket(tab, primary_sel.head, &masked0); m.has_value()) {
                bracket_pair = {primary_sel.head, *m};
            } else if (primary_sel.head > 0) {
                if (const auto m2 = find_code_bracket(tab, primary_sel.head - 1, &masked1);
                    m2.has_value()) {
                    bracket_pair = {primary_sel.head - 1, *m2};
                }
            }
            if (!bracket_pair) {
                if (!masked0 && is_brace(char_at(tab, primary_sel.head))) {
                    bad_brace = primary_sel.head;
                } else if (primary_sel.head > 0 && !masked1 &&
                           is_brace(char_at(tab, primary_sel.head - 1))) {
                    bad_brace = primary_sel.head - 1;
                }
            }
        }
        std::optional<std::size_t> guide_col;
        std::size_t guide_l0 = 0;
        std::size_t guide_l1 = 0;
        if (bracket_pair && opt.show_indent_guides) {
            const std::size_t pa = std::min(bracket_pair->first, bracket_pair->second);
            const std::size_t pb = std::max(bracket_pair->first, bracket_pair->second);
            guide_l0 = t_char_to_line(tab, pa);
            guide_l1 = t_char_to_line(tab, pb);
            if (guide_l1 > guide_l0 + 1) {
                const std::size_t ca = char_index_to_cell_col(tab.buffer.line_text(guide_l0),
                                                              pa - t_line_to_char(tab, guide_l0));
                const std::size_t cb = char_index_to_cell_col(tab.buffer.line_text(guide_l1),
                                                              pb - t_line_to_char(tab, guide_l1));
                guide_col = std::min(ca, cb);
            }
        }

        // --- smart highlight needle (whole word) ---
        std::string mark_needle;
        if (opt.smart_highlight && !primary_sel.is_empty() &&
            (primary_sel.end() - primary_sel.start()) <= 64 &&
            t_char_to_line(tab, primary_sel.start()) ==
                t_char_to_line(tab, primary_sel.end())) {
            const auto [wa, wb] = word_range_at(tab, primary_sel.start());
            if (wa == primary_sel.start() && wb == primary_sel.end() &&
                is_word_codepoint(char_at(tab, wa))) {
                mark_needle = selected_text_or_word(tab);
            }
        }
        auto is_word_byte_at = [](std::string_view s, std::size_t b) {
            const auto c = static_cast<unsigned char>(s[b]);
            return c >= 0x80 || std::isalnum(c) != 0 || c == '_';
        };

        GdiObjectGuard cur_brush(::CreateSolidBrush(th.current_line));
        GdiObjectGuard sel_brush(::CreateSolidBrush(th.selection));
        GdiObjectGuard smart_brush(::CreateSolidBrush(th.smart_hl));
        GdiObjectGuard add_brush(::CreateSolidBrush(th.diff_add));
        GdiObjectGuard del_brush(::CreateSolidBrush(th.diff_del));
        GdiObjectGuard chg_brush(::CreateSolidBrush(th.diff_chg));
        GdiObjectGuard bm_brush(::CreateSolidBrush(th.bookmark_fill));
        GdiObjectGuard bm_pen(::CreatePen(PS_SOLID, 1, th.bookmark_edge));
        GdiObjectGuard hid_brush(::CreateSolidBrush(th.hidden_marker));
        GdiObjectGuard hid_pen(::CreatePen(PS_SOLID, 1, th.hidden_marker));
        GdiObjectGuard fold_pen(::CreatePen(PS_SOLID, 1, th.fold_marker_fg));
        GdiObjectGuard fold_box_brush(::CreateSolidBrush(th.fold_marker_bg));
        GdiObjectGuard rule_pen(::CreatePen(PS_SOLID, 1, th.fold_rule));
        GdiObjectGuard edge_pen(::CreatePen(PS_SOLID, 1, th.edge_line));
        GdiObjectGuard ws_pen(::CreatePen(PS_SOLID, 1, th.whitespace_fg));
        GdiObjectGuard ws_brush(::CreateSolidBrush(th.whitespace_fg));
        GdiObjectGuard eol_brush(::CreateSolidBrush(th.eol_box_bg));
        GdiObjectGuard caret_brush(::CreateSolidBrush(th.caret));
        std::array<GdiObjectGuard, 5> mark_brushes{
            GdiObjectGuard(::CreateSolidBrush(th.mark_styles[0])),
            GdiObjectGuard(::CreateSolidBrush(th.mark_styles[1])),
            GdiObjectGuard(::CreateSolidBrush(th.mark_styles[2])),
            GdiObjectGuard(::CreateSolidBrush(th.mark_styles[3])),
            GdiObjectGuard(::CreateSolidBrush(th.mark_styles[4]))};
        GdiObjectGuard eol_font(
            opt.show_eol ? ::CreateFontW(-std::max(dpi_scale(8), line_h_ * 9 / 20), 0, 0, 0,
                                         FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                         CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI")
                         : nullptr);
        const wchar_t* eol_label = tab.eol == file_io::Eol::Crlf ? L"CRLF"
                                   : tab.eol == file_io::Eol::Lf ? L"LF"
                                                                 : L"CR";

        const auto& diff_map = (pane == 0) ? diff_left_tags_ : diff_right_tags_;
        const bool show_ws = opt.show_whitespace;

        auto line_indent_cells = [&](std::size_t line, bool& blank) {
            const std::string_view lt = tab.buffer.line_text(line);
            const std::string_view ws = editor::leading_ws(lt);
            blank = ws.size() == lt.size();
            return char_index_to_cell_col(lt, ws.size());
        };

        for (int r = 0; r < visible_rows; ++r) {
            const std::size_t row_idx = tab.top_line + static_cast<std::size_t>(r);
            if (row_idx >= total_rows) {
                break;
            }
            const VisualRow vr = view_row_at(rows, tab, row_idx);
            const int y = top_pad + r * line_h_;
            const int mid_y = y + line_h_ / 2;
            const bool is_cur_line = (vr.line == caret_line);
            const std::string_view full_line = tab.buffer.line_text(vr.line);
            const std::size_t line_c0 = t_line_to_char(tab, vr.line);
            const std::size_t line_c1 = line_c0 + utf8::char_count(full_line);
            const bool last_row_of_line = vr.char_end >= line_c1;
            const bool has_newline = vr.line + 1 < line_count;
            const std::uint8_t fflags =
                vr.line < st.fold_flags.size() ? st.fold_flags[vr.line] : std::uint8_t{0};
            const int fdepth = vr.line < st.fold_depth.size() ? st.fold_depth[vr.line] : 0;
            const bool is_header = (fflags & 1U) != 0;
            const bool is_collapsed = is_header && st.collapsed.contains(vr.line);

            // ---------------- margins ----------------
            if (ml.ln_w > 0 && !vr.is_continuation) {
                ::SelectObject(mem_dc, editor_font_);
                ::SetTextColor(mem_dc, is_cur_line ? th.gutter_active_fg : th.gutter_fg);
                const std::wstring lnum = std::to_wstring(vr.line + 1);
                const UINT old_align = ::SetTextAlign(mem_dc, TA_RIGHT | TA_TOP | TA_NOUPDATECP);
                ::ExtTextOutW(mem_dc, ml.ln_w - dpi_scale(4),
                              y + std::max(0, (line_h_ - static_cast<int>(tm_latin_.tmHeight)) / 2),
                              0, nullptr, lnum.c_str(), static_cast<UINT>(lnum.size()), nullptr);
                ::SetTextAlign(mem_dc, old_align);
            }
            if (ml.bm_w > 0 && !vr.is_continuation) {
                const int cx = ml.bm_x + ml.bm_w / 2;
                if (tab.bookmarks.contains(vr.line)) {
                    const int rad = std::max(4, dpi_scale(5));
                    HGDIOBJ ob = ::SelectObject(mem_dc, bm_brush.get());
                    HGDIOBJ op = ::SelectObject(mem_dc, bm_pen.get());
                    ::Ellipse(mem_dc, cx - rad, mid_y - rad, cx + rad + 1, mid_y + rad + 1);
                    ::SelectObject(mem_dc, op);
                    ::SelectObject(mem_dc, ob);
                }
                for (const auto& [ha, hb] : st.hidden_ranges) {
                    const int s = std::max(3, dpi_scale(4));
                    HGDIOBJ ob = ::SelectObject(mem_dc, hid_brush.get());
                    HGDIOBJ op = ::SelectObject(mem_dc, hid_pen.get());
                    if (ha > 0 && ha - 1 == vr.line) {
                        const POINT pts[3] = {{cx - s, y + line_h_ - s - 1},
                                              {cx + s, y + line_h_ - s - 1},
                                              {cx, y + line_h_ - 1}};
                        ::Polygon(mem_dc, pts, 3);
                    }
                    if (hb + 1 == vr.line) {
                        const POINT pts[3] = {{cx - s, y + s}, {cx + s, y + s}, {cx, y}};
                        ::Polygon(mem_dc, pts, 3);
                    }
                    ::SelectObject(mem_dc, op);
                    ::SelectObject(mem_dc, ob);
                }
            }
            if (ml.fold_w > 0) {
                const int fx = ml.fold_x + ml.fold_w / 2;
                const int bs = std::max(4, dpi_scale(4));
                HGDIOBJ op = ::SelectObject(mem_dc, fold_pen.get());
                if (!vr.is_continuation && is_header) {
                    if (fdepth > 0) {
                        solid_line(mem_dc, fx, y, fx, mid_y - bs);
                    }
                    HGDIOBJ ob = ::SelectObject(mem_dc, fold_box_brush.get());
                    ::Rectangle(mem_dc, fx - bs, mid_y - bs, fx + bs + 1, mid_y + bs + 1);
                    ::SelectObject(mem_dc, ob);
                    solid_line(mem_dc, fx - bs + 2, mid_y, fx + bs - 1, mid_y);
                    if (is_collapsed) {
                        solid_line(mem_dc, fx, mid_y - bs + 2, fx, mid_y + bs - 1);
                        if (fdepth > 0) {
                            solid_line(mem_dc, fx, mid_y + bs + 1, fx, y + line_h_);
                        }
                    } else {
                        solid_line(mem_dc, fx, mid_y + bs + 1, fx, y + line_h_);
                    }
                } else if (!vr.is_continuation && fdepth > 0) {
                    if ((fflags & 2U) != 0) {
                        solid_line(mem_dc, fx, y, fx, mid_y);
                        solid_line(mem_dc, fx, mid_y, ml.fold_x + ml.fold_w - dpi_scale(2), mid_y);
                        if (fdepth > 1) {
                            solid_line(mem_dc, fx, mid_y, fx, y + line_h_);
                        }
                    } else {
                        solid_line(mem_dc, fx, y, fx, y + line_h_);
                    }
                } else if (vr.is_continuation &&
                           ((is_header && !is_collapsed) ||
                            (fdepth > 0 && !((fflags & 2U) != 0 && fdepth <= 1)))) {
                    solid_line(mem_dc, fx, y, fx, y + line_h_);
                }
                ::SelectObject(mem_dc, op);
            }

            // ---------------- text area ----------------
            const int saved_dc = ::SaveDC(mem_dc);
            ::IntersectClipRect(mem_dc, gutter_w, y, w, y + line_h_);

            bool diff_painted = false;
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
                    diff_painted = true;
                }
            }
            if (!diff_painted && is_cur_line && opt.highlight_current_line) {
                RECT lr{gutter_w, y, w, y + line_h_};
                ::FillRect(mem_dc, &lr, static_cast<HBRUSH>(cur_brush.get()));
            }

            const std::size_t seg_c0 = vr.char_start - line_c0;
            const std::size_t seg_c1 = vr.char_end - line_c0;
            const std::size_t seg_b0 = utf8::char_to_byte(full_line, seg_c0);
            const std::size_t seg_b1 = utf8::char_to_byte(full_line, seg_c1);
            const std::string_view seg_line = full_line.substr(seg_b0, seg_b1 - seg_b0);
            auto fill_chars = [&](std::size_t c0, std::size_t c1, HBRUSH b, int extra = 0) {
                const std::size_t col0 = char_index_to_cell_col(seg_line, c0);
                const std::size_t col1 = char_index_to_cell_col(seg_line, c1);
                RECT fr{cell_x(col0), y, cell_x(col1) + extra, y + line_h_};
                if (fr.right > fr.left) {
                    ::FillRect(mem_dc, &fr, b);
                }
            };

            // mark styles 1..5
            for (std::size_t s = 0; s < 5; ++s) {
                const auto& mr = st.mark_ranges[s];
                if (mr.empty()) {
                    continue;
                }
                auto it = std::partition_point(mr.begin(), mr.end(), [&](const auto& p) {
                    return p.first < vr.char_start;
                });
                while (it != mr.begin() && std::prev(it)->second > vr.char_start) {
                    --it;
                }
                for (; it != mr.end() && it->first < vr.char_end; ++it) {
                    const std::size_t a = std::max(it->first, vr.char_start) - vr.char_start;
                    const std::size_t b = std::min(it->second, vr.char_end) - vr.char_start;
                    fill_chars(a, b, static_cast<HBRUSH>(mark_brushes[s].get()));
                }
            }

            // smart highlight
            if (!mark_needle.empty()) {
                std::size_t find_pos = 0;
                while ((find_pos = seg_line.find(mark_needle, find_pos)) !=
                       std::string_view::npos) {
                    const std::size_t end_b = find_pos + mark_needle.size();
                    const bool whole = (find_pos == 0 || !is_word_byte_at(seg_line, find_pos - 1)) &&
                                       (end_b >= seg_line.size() || !is_word_byte_at(seg_line, end_b));
                    if (whole) {
                        fill_chars(utf8::byte_to_char(seg_line, find_pos),
                                   utf8::byte_to_char(seg_line, end_b),
                                   static_cast<HBRUSH>(smart_brush.get()));
                    }
                    find_pos = end_b;
                }
            }

            // selections (grey band; text keeps its syntax colours)
            for (const Sel& sel : sels) {
                if (sel.is_empty()) {
                    continue;
                }
                const bool covers_eol =
                    last_row_of_line && has_newline && sel.end() > vr.char_end;
                if (sel.end() > vr.char_start && sel.start() < vr.char_end) {
                    const std::size_t s0 = std::max(sel.start(), vr.char_start) - vr.char_start;
                    const std::size_t s1 = std::min(sel.end(), vr.char_end) - vr.char_start;
                    fill_chars(s0, s1, static_cast<HBRUSH>(sel_brush.get()),
                               covers_eol ? char_w_ : 0);
                } else if (covers_eol && sel.start() <= vr.char_end) {
                    fill_chars(vr.char_end - vr.char_start, vr.char_end - vr.char_start,
                               static_cast<HBRUSH>(sel_brush.get()), char_w_);
                }
            }

            // indent guides
            if (opt.show_indent_guides && !vr.is_continuation) {
                bool blank = false;
                std::size_t indent = line_indent_cells(vr.line, blank);
                if (blank) {
                    indent = 0;
                    for (std::size_t l = vr.line + 1; l < line_count && l < vr.line + 200; ++l) {
                        bool b2 = false;
                        const std::size_t ind2 = line_indent_cells(l, b2);
                        if (!b2) {
                            indent = ind2;
                            break;
                        }
                    }
                }
                for (std::size_t c = tab_w; c < indent; c += tab_w) {
                    dotted_vline(mem_dc, cell_x(c), y, y + line_h_, th.indent_guide);
                }
                if (guide_col && vr.line > guide_l0 && vr.line < guide_l1 &&
                    (*guide_col < indent || *guide_col == 0 || blank)) {
                    dotted_vline(mem_dc, cell_x(*guide_col), y, y + line_h_,
                                 th.indent_guide_active);
                }
            }

            // edge line
            if (opt.edge_column > 0 && !settings_.word_wrap) {
                HGDIOBJ op = ::SelectObject(mem_dc, edge_pen.get());
                const int ex = cell_x(static_cast<std::size_t>(opt.edge_column));
                solid_line(mem_dc, ex, y, ex, y + line_h_);
                ::SelectObject(mem_dc, op);
            }

            // text: token spans with brace overrides
            std::vector<PaintSpan> spans;
            {
                const auto toks = line_tokens(tab, vr.line, full_line, &lex_budget);
                std::size_t cursor = seg_b0;
                for (const auto& tok : toks) {
                    const std::size_t t0 = std::max(tok.start, seg_b0);
                    const std::size_t t1 = std::min(tok.start + tok.length, seg_b1);
                    if (t1 <= t0) {
                        continue;
                    }
                    if (t0 > cursor) {
                        spans.push_back(PaintSpan{cursor, t0, pal.plain, false, false});
                    }
                    const auto ts = highlight::style_for(pal, tok.kind, th.token_theme);
                    spans.push_back(PaintSpan{t0, t1, ts.color, ts.bold, ts.italic});
                    cursor = t1;
                }
                if (cursor < seg_b1) {
                    spans.push_back(PaintSpan{cursor, seg_b1, pal.plain, false, false});
                }
                auto override_char = [&](std::size_t pos, COLORREF c) {
                    if (pos < vr.char_start || pos >= vr.char_end) {
                        return;
                    }
                    const std::size_t b = utf8::char_to_byte(full_line, pos - line_c0);
                    const highlight::Rgb rgbc{GetRValue(c), GetGValue(c), GetBValue(c)};
                    for (std::size_t i = 0; i < spans.size(); ++i) {
                        PaintSpan sp = spans[i];
                        if (b < sp.b0 || b >= sp.b1) {
                            continue;
                        }
                        std::vector<PaintSpan> parts;
                        if (b > sp.b0) {
                            parts.push_back(PaintSpan{sp.b0, b, sp.col, sp.bold, sp.italic});
                        }
                        parts.push_back(PaintSpan{b, b + 1, rgbc, true, false});
                        if (b + 1 < sp.b1) {
                            parts.push_back(PaintSpan{b + 1, sp.b1, sp.col, sp.bold, sp.italic});
                        }
                        spans.erase(spans.begin() + static_cast<std::ptrdiff_t>(i));
                        spans.insert(spans.begin() + static_cast<std::ptrdiff_t>(i), parts.begin(),
                                     parts.end());
                        break;
                    }
                };
                if (bracket_pair) {
                    override_char(bracket_pair->first, th.brace_fg);
                    override_char(bracket_pair->second, th.brace_fg);
                }
                if (bad_brace) {
                    override_char(*bad_brace, th.brace_bad_fg);
                }
            }
            // Fewer ExtTextOut calls: blank spans join their neighbour, equal styles merge.
            std::vector<PaintSpan> merged;
            merged.reserve(spans.size());
            for (const auto& sp : spans) {
                const std::string_view txt = full_line.substr(sp.b0, sp.b1 - sp.b0);
                const bool blank = txt.find_first_not_of(" \t") == std::string_view::npos;
                if (!merged.empty() && merged.back().b1 == sp.b0 &&
                    (blank || (to_colorref(merged.back().col) == to_colorref(sp.col) &&
                               merged.back().bold == sp.bold &&
                               merged.back().italic == sp.italic))) {
                    merged.back().b1 = sp.b1;
                } else {
                    merged.push_back(sp);
                }
            }
            spans = std::move(merged);
            std::size_t cell_col = 0;
            for (const auto& sp : spans) {
                draw_grid_segment(mem_dc, text_origin_x, y, full_line.substr(sp.b0, sp.b1 - sp.b0),
                                  cell_col, tab.left_col, w, sp.col, sp.bold, sp.italic);
            }
            const std::size_t end_col = cell_col;

            // whitespace symbols
            if (show_ws) {
                std::size_t pos = 0;
                std::size_t col = 0;
                HGDIOBJ op = ::SelectObject(mem_dc, ws_pen.get());
                const int dot = std::max(1, dpi_scale(2)) ;
                while (pos < seg_line.size()) {
                    const char32_t cp = utf8::next_codepoint(seg_line, pos);
                    const std::size_t cw =
                        (cp == U'\t') ? (tab_w - (col % tab_w)) : utf8::char_width(cp);
                    if (cp == U' ') {
                        const int dx = cell_x(col) + char_w_ / 2 - dot / 2;
                        RECT dr{dx, mid_y - dot / 2, dx + dot, mid_y - dot / 2 + dot};
                        ::FillRect(mem_dc, &dr, static_cast<HBRUSH>(ws_brush.get()));
                    } else if (cp == U'\t') {
                        const int x0 = cell_x(col) + dpi_scale(2);
                        const int x1 = cell_x(col + cw) - dpi_scale(2);
                        const int ah = std::max(2, dpi_scale(3));
                        solid_line(mem_dc, x0, mid_y, x1, mid_y);
                        solid_line(mem_dc, x1, mid_y, x1 - ah, mid_y - ah);
                        solid_line(mem_dc, x1, mid_y, x1 - ah, mid_y + ah);
                    }
                    col += cw;
                }
                ::SelectObject(mem_dc, op);
            }

            // EOL marker box
            if (opt.show_eol && last_row_of_line && has_newline && eol_font.get() != nullptr) {
                HGDIOBJ of = ::SelectObject(mem_dc, eol_font.get());
                SIZE ts{};
                const int len = static_cast<int>(std::wcslen(eol_label));
                ::GetTextExtentPoint32W(mem_dc, eol_label, len, &ts);
                const int bx = cell_x(end_col) + dpi_scale(2);
                const int pad = dpi_scale(2);
                RECT br{bx, mid_y - ts.cy / 2 - 1, bx + ts.cx + 2 * pad, mid_y + ts.cy / 2 + 1};
                ::FillRect(mem_dc, &br, static_cast<HBRUSH>(eol_brush.get()));
                ::SetTextColor(mem_dc, th.eol_box_fg);
                ::TextOutW(mem_dc, bx + pad, mid_y - ts.cy / 2, eol_label, len);
                ::SelectObject(mem_dc, of);
            }

            // wrap symbol
            if (opt.show_wrap_symbol && !last_row_of_line) {
                HGDIOBJ op = ::SelectObject(mem_dc, ws_pen.get());
                const int x0 = cell_x(end_col) + dpi_scale(3);
                const int x1 = x0 + char_w_;
                const int yt = y + dpi_scale(4);
                const int yb = y + line_h_ - dpi_scale(5);
                const int ah = std::max(2, dpi_scale(3));
                solid_line(mem_dc, x1, yt, x1, yb);
                solid_line(mem_dc, x1, yb, x0, yb);
                solid_line(mem_dc, x0, yb, x0 + ah, yb - ah);
                solid_line(mem_dc, x0, yb, x0 + ah, yb + ah);
                ::SelectObject(mem_dc, op);
            }

            // spell-check squiggles
            if (spell_check_enabled_ && (tab.language == "plain" || tab.language == "markdown")) {
                const auto errs = spell_.check_line(seg_line);
                if (!errs.empty()) {
                    GdiObjectGuard sp_pen(::CreatePen(PS_DOT, 1, th.spell));
                    HGDIOBJ op = ::SelectObject(mem_dc, sp_pen.get());
                    const int uy = y + line_h_ - dpi_scale(2);
                    for (const auto& ms : errs) {
                        const std::size_t mc0 = utf8::byte_to_char(seg_line, ms.byte_start);
                        const std::size_t mc1 = utf8::byte_to_char(seg_line, ms.byte_end);
                        solid_line(mem_dc, cell_x(char_index_to_cell_col(seg_line, mc0)), uy,
                                   cell_x(char_index_to_cell_col(seg_line, mc1)), uy);
                    }
                    ::SelectObject(mem_dc, op);
                }
            }

            // collapsed fold: horizontal rule under the header line
            if (is_collapsed && last_row_of_line) {
                HGDIOBJ op = ::SelectObject(mem_dc, rule_pen.get());
                solid_line(mem_dc, gutter_w, y + line_h_ - 1, w, y + line_h_ - 1);
                ::SelectObject(mem_dc, op);
            }

            // carets
            if (caret_visible_ && is_focused_pane) {
                for (const Sel& sel : sels) {
                    if (sel.head >= vr.char_start && sel.head <= vr.char_end &&
                        !(vr.is_continuation && sel.head == vr.char_start && r > 0)) {
                        const std::size_t caret_col =
                            char_index_to_cell_col(seg_line, sel.head - vr.char_start);
                        const int cx = cell_x(caret_col);
                        if (cx >= gutter_w && cx < w) {
                            if (overwrite_mode_) {
                                if (opt.overwrite_caret_underline) {
                                    RECT cr{cx, y + line_h_ - std::max(2, dpi_scale(2)),
                                            cx + char_w_, y + line_h_};
                                    ::FillRect(mem_dc, &cr,
                                               static_cast<HBRUSH>(caret_brush.get()));
                                } else {
                                    RECT cr{cx, y, cx + char_w_, y + line_h_};
                                    ::InvertRect(mem_dc, &cr);
                                }
                            } else {
                                const int cw = std::max(1, dpi_scale(opt.caret_width));
                                RECT cr{cx, y, cx + cw, y + line_h_};
                                ::FillRect(mem_dc, &cr, static_cast<HBRUSH>(caret_brush.get()));
                            }
                        }
                    }
                }
            }
            // drag-and-drop insertion point
            if (dnd_active_ && is_focused_pane && dnd_drop_pos_ >= vr.char_start &&
                dnd_drop_pos_ <= vr.char_end) {
                const int cx = cell_x(char_index_to_cell_col(seg_line, dnd_drop_pos_ - vr.char_start));
                RECT cr{cx, y, cx + std::max(2, dpi_scale(2)), y + line_h_};
                ::FillRect(mem_dc, &cr, static_cast<HBRUSH>(caret_brush.get()));
            }
            ::RestoreDC(mem_dc, saved_dc);
        }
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
        if (tab.read_only) {
            return;
        }
        if (tab.hex_mode) {
            handle_hex_char(wch);
            return;
        }
        auto& st = *tab.ed;
        const std::size_t typeover = st.typeover_pos;
        st.typeover_pos = static_cast<std::size_t>(-1);
        if (wch == 0x7F) {
            return;  // Ctrl+Backspace: handled in handle_keydown
        }
        if (wch >= 0xD800 && wch <= 0xDBFF) {
            pending_high_surrogate_ = wch;
            return;
        }
        std::wstring ws(1, wch);
        if (wch >= 0xDC00 && wch <= 0xDFFF) {
            if (pending_high_surrogate_ == 0) {
                return;
            }
            ws.insert(ws.begin(), pending_high_surrogate_);
        }
        pending_high_surrogate_ = 0;
        st.rect_active = false;

        auto finish = [&]() {
            tab.ed->fold_key = editor::DocKey{};
            ensure_caret_visible();
            caret_visible_ = true;
            sync_tabs_ui();
        };
        if (wch == L'\r') {
            insert_newline_with_indent(tab);
            finish();
            return;
        }
        if (wch == L'\b') {
            if ((::GetKeyState(VK_CONTROL) & 0x8000) != 0) {
                return;
            }
            auto sels = tab.buffer.selections();
            for (Sel& s : sels) {
                if (s.is_empty() && s.head > 0) {
                    s = Sel::range(s.head - 1, s.head);
                }
            }
            tab.buffer.set_selections(std::move(sels), tab.buffer.primary_selection());
            tab.buffer.insert_at_selections("");
            finish();
            return;
        }
        if (wch == L'\t') {
            const bool shift = (::GetKeyState(VK_SHIFT) & 0x8000) != 0;
            bool multi_line = false;
            for (const Sel& s : tab.buffer.selections()) {
                multi_line = multi_line ||
                             t_char_to_line(tab, s.start()) != t_char_to_line(tab, s.end());
            }
            if (shift || multi_line) {
                indent_selected_lines(tab, !shift);
            } else if (indent_unit(tab) == "\t") {
                tab.buffer.insert_at_selections("\t");
            } else {
                std::vector<SelEdit> edits;
                for (const Sel& s : tab.buffer.selections()) {
                    const std::size_t ln = t_char_to_line(tab, s.start());
                    const std::size_t col = char_index_to_cell_col(
                        tab.buffer.line_text(ln), s.start() - t_line_to_char(tab, ln));
                    const std::size_t tw = std::max<std::size_t>(1, settings_.tab_width);
                    const std::size_t n = tw - (col % tw);
                    edits.push_back(SelEdit{s.start(), s.end(), std::string(n, ' '), n, std::nullopt});
                }
                apply_selection_edits(tab, std::move(edits), EditKind::Insert);
            }
            finish();
            return;
        }
        if (wch < 0x20) {
            return;
        }

        // auto-close pairs and type-over of the closing character
        const auto& sels0 = tab.buffer.selections();
        if (sels0.size() == 1 && sels0[0].is_empty() &&
            (view_opts_.auto_close_brackets || view_opts_.auto_close_quotes)) {
            const std::size_t head = sels0[0].head;
            const char32_t next = char_at(tab, head);
            const char32_t prev = head > 0 ? char_at(tab, head - 1) : 0;
            const bool is_quote = (wch == L'"' || wch == L'\'');
            const bool is_closer = (wch == L')' || wch == L']' || wch == L'}');
            const bool enabled =
                is_quote ? view_opts_.auto_close_quotes : view_opts_.auto_close_brackets;
            if (enabled && (is_quote || is_closer) && typeover == head &&
                next == static_cast<char32_t>(wch)) {
                tab.buffer.set_selections({Sel::caret(head + 1)});
                st.typeover_pos = static_cast<std::size_t>(-1);
                finish();
                return;
            }
            wchar_t closer = 0;
            if (wch == L'(') {
                closer = L')';
            } else if (wch == L'[') {
                closer = L']';
            } else if (wch == L'{') {
                closer = L'}';
            } else if (is_quote && !is_word_codepoint(prev)) {
                closer = wch;
            }
            const bool next_ok = next == 0 || next == U'\n' || next == U' ' || next == U'\t' ||
                                 next == U')' || next == U']' || next == U'}' || next == U';' ||
                                 next == U',';
            if (enabled && closer != 0 && next_ok && !overwrite_mode_) {
                std::string pair = to_utf8(std::wstring{wch, closer});
                apply_selection_edits(tab, {SelEdit{head, head, std::move(pair), 1, std::nullopt}},
                                      EditKind::Insert);
                st.typeover_pos = head + 1;
                finish();
                return;
            }
        }
        // typing inside an auto-closed pair keeps the pending closer reachable
        if (typeover != static_cast<std::size_t>(-1) && tab.buffer.selections().size() == 1) {
            const Sel& s0 = tab.buffer.selections()[0];
            if (s0.is_empty() && s0.head <= typeover) {
                st.typeover_pos = typeover + 1;
            }
        }

        if (overwrite_mode_) {
            auto sels = tab.buffer.selections();
            const std::size_t max_chars = t_char_length(tab);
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
        tab.buffer.insert_at_selections(to_utf8(ws));
        finish();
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
                if (!tab.read_only && !tab.hex_buf->is_mapped() &&
                    tab.hex_buf->erase(tab.hex_pos)) {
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
        const bool ctrl = (::GetKeyState(VK_CONTROL) & 0x8000) != 0;
        const bool alt = (::GetKeyState(VK_MENU) & 0x8000) != 0;
        const HWND canvas = active_canvas();
        auto& st = refresh_fold_cache(tab);
        const Sel sel = tab.buffer.selections()[tab.buffer.primary_selection()];
        const std::size_t page =
            static_cast<std::size_t>(std::max(1, visible_line_count(canvas) - 1));
        auto finish_edit = [&]() {
            st.rect_active = false;
            st.fold_key = editor::DocKey{};
            ensure_caret_visible();
            caret_visible_ = true;
            sync_tabs_ui();
        };

        switch (vk) {
        case VK_ESCAPE:
            st.rect_active = false;
            if (tab.buffer.selections().size() > 1) {
                tab.buffer.set_selections({sel});
                sync_tabs_ui();
            }
            return;
        case VK_BACK:
            if (ctrl && !tab.read_only) {
                std::vector<SelEdit> edits;
                for (const Sel& s : tab.buffer.selections()) {
                    edits.push_back(s.is_empty()
                                        ? SelEdit{word_boundary(tab, s.head, false), s.head, "", 0,
                                                  std::nullopt}
                                        : SelEdit{s.start(), s.end(), "", 0, std::nullopt});
                }
                apply_selection_edits(tab, std::move(edits), EditKind::Delete);
                finish_edit();
            }
            return;
        case VK_DELETE: {
            if (tab.read_only) {
                return;
            }
            if (ctrl) {
                std::vector<SelEdit> edits;
                for (const Sel& s : tab.buffer.selections()) {
                    edits.push_back(s.is_empty()
                                        ? SelEdit{s.head, word_boundary(tab, s.head, true), "", 0,
                                                  std::nullopt}
                                        : SelEdit{s.start(), s.end(), "", 0, std::nullopt});
                }
                apply_selection_edits(tab, std::move(edits), EditKind::Delete);
                finish_edit();
                return;
            }
            const std::size_t max_pos = t_char_length(tab);
            auto sels = tab.buffer.selections();
            for (Sel& s : sels) {
                if (s.is_empty() && s.head < max_pos) {
                    s = Sel::range(s.head, s.head + 1);
                }
            }
            tab.buffer.set_selections(std::move(sels), tab.buffer.primary_selection());
            tab.buffer.insert_at_selections("");
            finish_edit();
            return;
        }
        case VK_UP:
        case VK_DOWN:
            if (ctrl && shift) {
                move_lines(vk == VK_UP);
                return;
            }
            if (ctrl && !alt) {
                if (vk == VK_UP && tab.top_line > 0) {
                    --tab.top_line;
                } else if (vk == VK_DOWN) {
                    ++tab.top_line;
                }
                update_scrollbars();
                invalidate_canvases();
                return;
            }
            break;
        default:
            break;
        }

        if (alt && shift &&
            (vk == VK_LEFT || vk == VK_RIGHT || vk == VK_UP || vk == VK_DOWN)) {
            if (!st.rect_active) {
                const std::size_t ln = t_char_to_line(tab, sel.anchor);
                st.rect_anchor_line = ln;
                st.rect_anchor_col = char_index_to_cell_col(tab.buffer.line_text(ln),
                                                            sel.anchor - t_line_to_char(tab, ln));
                const std::size_t hl = t_char_to_line(tab, sel.head);
                st.rect_head_line = hl;
                st.rect_head_col = char_index_to_cell_col(tab.buffer.line_text(hl),
                                                          sel.head - t_line_to_char(tab, hl));
            }
            switch (vk) {
            case VK_LEFT:
                st.rect_head_col = st.rect_head_col > 0 ? st.rect_head_col - 1 : 0;
                break;
            case VK_RIGHT:
                ++st.rect_head_col;
                break;
            case VK_UP:
                while (st.rect_head_line > 0) {
                    --st.rect_head_line;
                    if (!is_line_hidden(st, st.rect_head_line)) {
                        break;
                    }
                }
                break;
            default:
                while (st.rect_head_line + 1 < tab.buffer.line_count()) {
                    ++st.rect_head_line;
                    if (!is_line_hidden(st, st.rect_head_line)) {
                        break;
                    }
                }
                break;
            }
            apply_rect_selection(tab);
            ensure_caret_visible();
            caret_visible_ = true;
            update_status_bar();
            update_scrollbars();
            invalidate_canvases();
            return;
        }

        switch (vk) {
        case VK_LEFT:
        case VK_RIGHT:
        case VK_UP:
        case VK_DOWN:
        case VK_PRIOR:
        case VK_NEXT:
        case VK_HOME:
        case VK_END:
            break;
        default:
            return;
        }

        const auto* rows = view_rows(canvas, tab);
        std::vector<Sel> nsels;
        const bool single = !(view_opts_.multi_edit || st.rect_active) ||
                            tab.buffer.selections().size() == 1 || (ctrl && (vk == VK_HOME || vk == VK_END));
        if (single) {
            nsels.push_back(move_sel(tab, rows, sel, vk, shift, ctrl, page));
        } else {
            for (const Sel& s : tab.buffer.selections()) {
                nsels.push_back(move_sel(tab, rows, s, vk, shift, ctrl, page));
            }
        }
        if (vk == VK_PRIOR) {
            tab.top_line = tab.top_line > page ? tab.top_line - page : 0;
        } else if (vk == VK_NEXT) {
            tab.top_line += page;
        }
        const std::size_t primary = single ? 0 : tab.buffer.primary_selection();
        tab.buffer.set_selections(std::move(nsels), primary);
        st.rect_active = false;
        st.typeover_pos = static_cast<std::size_t>(-1);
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


        if (self != nullptr) {
            switch (msg) {
            case kMsgFifDone:
                self->handle_fif_done();
                return 0;
            case kMsgCheckDisk:
                self->check_disk_changes();
                return 0;
            case kWmUahDrawMenu:
                if (self->chrome().is_dark) {
                    self->uah_draw_menu_bar(*reinterpret_cast<UahMenu*>(lp));
                    return TRUE;
                }
                break;
            case kWmUahDrawMenuItem:
                if (self->chrome().is_dark) {
                    self->uah_draw_menu_item(*reinterpret_cast<UahDrawMenuItem*>(lp));
                    return TRUE;
                }
                break;
            case WM_NCPAINT:
            case WM_NCACTIVATE: {
                const LRESULT r = ::DefWindowProcW(hwnd, msg, wp, lp);
                self->paint_menu_bar_underline();
                return r;
            }
            case WM_CTLCOLORLISTBOX:
            case WM_CTLCOLOREDIT:
            case WM_CTLCOLORSTATIC:
                if (const LRESULT r = self->ctl_color(reinterpret_cast<HDC>(wp),
                                                      reinterpret_cast<HWND>(lp));
                    r != 0) {
                    return r;
                }
                break;
            case WM_SETFOCUS:
                // Keep keyboard focus in the editor when the frame is (re)activated.
                if (self->canvas_left_ != nullptr) {
                    ::SetFocus(self->active_canvas());
                }
                return 0;
            case WM_ACTIVATEAPP:
                if (wp != FALSE && self->settings_.auto_detect_file_status) {
                    ::PostMessageW(hwnd, kMsgCheckDisk, 0, 0);
                }
                break;
            case WM_INITMENUPOPUP: {
                auto* popup = reinterpret_cast<HMENU>(wp);
                if (HIWORD(lp) != 0) {
                    break; // system (window) menu: leave to DefWindowProc
                }
                if (popup == self->recent_menu_) {
                    self->rebuild_recent_menu();
                } else if (popup == self->window_menu_) {
                    self->rebuild_window_menu();
                } else if (popup == self->macro_menu_) {
                    self->rebuild_macro_menu();
                }
                self->apply_menu_state(popup);
                return 0;
            }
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
                if (id == kIdIncEdit) {
                    if (code == EN_CHANGE) {
                        self->incremental_search(true, true);
                    }
                    return 0;
                }
                if (id == kIdFuncFilter && code == EN_CHANGE) {
                    if (self->side_mode_ == SideMode::Functions) {
                        self->fill_function_list();
                    }
                    return 0;
                }
                if (id == kIdSidebar) {
                    const LRESULT sel = ::SendMessageW(self->side_hwnd_, LB_GETCURSEL, 0, 0);
                    if (sel != LB_ERR) {
                        const auto idx = static_cast<std::size_t>(sel);
                        if (self->side_mode_ == SideMode::DocList) {
                            if (code == LBN_SELCHANGE && idx < self->tabs_.size() &&
                                idx != self->active_index()) {
                                self->activate_tab(idx);
                                self->sync_tabs_ui();
                            }
                        } else if (self->side_mode_ == SideMode::Workspace &&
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
                        } else if (self->side_mode_ == SideMode::Functions && code == LBN_DBLCLK) {
                            self->jump_to_function_row(idx);
                        }
                    }
                    return 0;
                }
                if (id == kIdBottomList && code == LBN_DBLCLK) {
                    const LRESULT sel = ::SendMessageW(self->bottom_hwnd_, LB_GETCURSEL, 0, 0);
                    if (sel != LB_ERR) {
                        self->open_result_hit(static_cast<std::size_t>(sel));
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
                    if (pt.x == -1 && pt.y == -1) {
                        ::GetCursorPos(&pt);
                    } else {
                        self->move_caret_for_context_menu(target, pt);
                    }
                    self->show_editor_context_menu(pt);
                    return 0;
                }
                if (target == self->toolbar_hwnd_) {
                    self->show_toolbar_context_menu(pt);
                    return 0;
                }
                if (target == self->side_hwnd_) {
                    self->show_sidebar_context_menu(pt);
                    return 0;
                }
                if (target == self->bottom_hwnd_) {
                    self->show_results_context_menu(pt);
                    return 0;
                }
                if (target == self->status_hwnd_) {
                    return 0; // handled through NM_RCLICK
                }
                break;
            }
            case WM_NOTIFY: {
                const auto* nm = reinterpret_cast<const NMHDR*>(lp);
                if (nm->hwndFrom == self->status_hwnd_ &&
                    (nm->code == NM_DBLCLK || nm->code == NM_RCLICK)) {
                    const auto* mouse = reinterpret_cast<const NMMOUSE*>(lp);
                    self->handle_status_click(static_cast<int>(mouse->dwItemSpec),
                                              nm->code == NM_RCLICK);
                    return TRUE;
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
                    self->caret_visible_ =
                        self->settings_.caret_blink_ms > 0 ? !self->caret_visible_ : true;
                    self->invalidate_canvases();
                    // Catch scrollbar drags / keyboard scrolling for the document map.
                    if (!self->tabs_.empty() &&
                        self->active_tab().top_line != self->doc_map_last_top_) {
                        self->doc_map_last_top_ = self->active_tab().top_line;
                        self->refresh_doc_map();
                    }
                    self->tick_function_list();
                } else if (wp == kTimerRecovery) {
                    self->write_periodic_recovery();
                } else if (wp == kTimerFoldDefer) {
                    ::KillTimer(hwnd, kTimerFoldDefer);
                    self->flush_deferred_folds();
                }
                return 0;
            case WM_CLOSE:
                if (!self->confirm_close_all_dirty()) {
                    return 0;
                }
                self->save_settings_now();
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
                    if (hit == pressed && pressed == kToolbarChevron) {
                        self->show_toolbar_overflow_menu();
                        return 0;
                    }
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
                    const int top_pad = canvas_top_pad();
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

                self->canvas_mouse_down(hwnd, x, y, wp, false);
                return 0;
            }
            case WM_MOUSEMOVE: {
                if (self->dragging_ && !self->active_tab().hex_mode) {
                    const int x = static_cast<int>(static_cast<short>(LOWORD(lp)));
                    const int y = static_cast<int>(static_cast<short>(HIWORD(lp)));
                    self->drag_pt_ = POINT{x, y};
                    RECT crc{};
                    ::GetClientRect(hwnd, &crc);
                    if (y < 0 || y >= crc.bottom || x >= crc.right ||
                        (x < self->text_origin_x(self->active_tab()) &&
                         self->active_tab().left_col > 0 && !self->drag_lines_)) {
                        if (!self->autoscroll_timer_on_) {
                            // do not re-arm on every move: that would postpone the tick forever
                            self->autoscroll_timer_on_ = true;
                            ::SetTimer(hwnd, kTimerAutoScroll, 40, nullptr);
                        }
                    }
                    self->update_drag_selection(hwnd, x, y);
                    self->update_status_bar();
                    self->invalidate_canvases();
                }
                return 0;
            }
            case WM_LBUTTONUP: {
                if (self->dragging_) {
                    ::ReleaseCapture();
                    self->finish_mouse_drag(hwnd, (wp & MK_CONTROL) != 0);
                }
                return 0;
            }
            case WM_TIMER:
                if (wp == kTimerAutoScroll) {
                    self->auto_scroll_tick(hwnd);
                    return 0;
                }
                if (wp == kTimerLex) {
                    ::KillTimer(hwnd, kTimerLex);
                    ::InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                break;
            case WM_LBUTTONDBLCLK: {
                self->active_pane_ = pane;
                auto& tab = self->active_tab();
                if (!tab.hex_mode) {
                    const int x = static_cast<int>(static_cast<short>(LOWORD(lp)));
                    const int y = static_cast<int>(static_cast<short>(HIWORD(lp)));
                    self->canvas_mouse_down(hwnd, x, y, wp,
                                            x >= self->compute_gutter_width(tab));
                }
                return 0;
            }
            case WM_SYSKEYDOWN:
                if ((wp == VK_LEFT || wp == VK_RIGHT || wp == VK_UP || wp == VK_DOWN) &&
                    (::GetKeyState(VK_SHIFT) & 0x8000) != 0) {
                    self->active_pane_ = pane;
                    self->handle_keydown(wp);
                    return 0;
                }
                break;
            case WM_SYSKEYUP:
                if (wp == VK_MENU && self->alt_drag_used_) {
                    self->alt_drag_used_ = false;
                    return 0;  // do not activate the menu bar after an Alt+drag
                }
                break;
            case WM_MOUSEWHEEL: {
                const int delta = GET_WHEEL_DELTA_WPARAM(wp);
                const auto keys = GET_KEYSTATE_WPARAM(wp);
                if ((keys & MK_CONTROL) != 0) {
                    self->zoom_by(delta > 0 ? 1 : -1);
                    return 0;
                }
                const bool horiz = (keys & MK_SHIFT) != 0;
                self->scroll_wheel(hwnd, pane, horiz ? -delta : delta, horiz);
                return 0;
            }
            case WM_MOUSEHWHEEL:
                self->scroll_wheel(hwnd, pane, GET_WHEEL_DELTA_WPARAM(wp), true);
                return 0;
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
        std::string needle{};
        std::vector<search::FileHit> hits{};
        search::ReplaceInFilesReport report{};
        std::string error{};
    };

    // --- editor agent members ---
    int editor_theme_{0};
    editor::EditorViewOptions view_opts_{};
    FoldRangeProvider fold_provider_{};
    bool drag_lines_{false};
    bool drag_rect_{false};
    std::size_t drag_line_anchor_{0};
    POINT drag_pt_{};
    bool alt_drag_used_{false};
    DWORD last_dblclk_time_{0};
    POINT last_dblclk_pt_{};
    int wheel_accum_{0};
    int hwheel_accum_{0};
    wchar_t pending_high_surrogate_{0};
    std::function<void(HWND)> scroll_hook_{};
    bool in_scroll_hook_{false};
    std::array<std::size_t, 2> last_notified_top_{};
    std::array<std::size_t, 2> last_notified_left_{};
    bool autoscroll_timer_on_{false};
    struct ItalicFontSlot {
        HFONT base{nullptr};
        int char_w{0};
        HFONT font{nullptr};
    };
    mutable std::array<ItalicFontSlot, 2> italic_fonts_{};
    mutable bool lex_pending_{false};
    bool dnd_pending_{false};
    bool dnd_active_{false};
    std::size_t dnd_click_pos_{0};
    std::size_t dnd_drop_pos_{0};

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

    dialogs::FindReplaceDialog find_dialog_{};
    bool find_dialog_created_{false};
    bool find_dialog_used_{false};
    bool find_match_case_{false};
    bool find_whole_word_{false};
    bool find_wrap_{true};
    dialogs::RunMacroChoice last_run_macro_choice_{};
    HWND ac_popup_{nullptr};
    bool ac_active_{false};
    std::vector<std::string> ac_items_{};
    dialogs::ColumnEditorResult last_column_editor_{};
    wchar_t find_buf_[256]{};
    wchar_t replace_buf_[256]{};

    bool spell_check_enabled_{false};
    spell::SpellChecker spell_{};
    std::string spell_ctx_word_{};
    std::size_t spell_ctx_start_{0};
    std::size_t spell_ctx_end_{0};
    std::vector<std::string> spell_ctx_suggestions_{};

    // --- frame agent members ---
    HMENU recent_menu_{nullptr};
    HMENU macro_menu_{nullptr};
    HMENU window_menu_{nullptr};
    HMENU lang_menu_{nullptr};
    std::vector<std::filesystem::path> closed_paths_{};
    int untitled_counter_{0};
    bool checking_disk_{false};
    std::optional<std::size_t> begin_select_anchor_{};
    bool full_screen_{false};
    bool post_it_{false};
    WINDOWPLACEMENT saved_placement_{};
    LONG_PTR saved_style_{0};
    bool sync_v_{false};
    bool sync_h_{false};
    std::size_t sync_last_top_[2]{0, 0};
    std::size_t sync_last_left_[2]{0, 0};
    // tab bar
    int tab_hover_idx_{-1};
    bool tab_hover_close_{false};
    int tab_drag_idx_{-1};
    bool tab_tracking_mouse_{false};
    HWND tab_tooltip_{nullptr};
    int tab_tooltip_idx_{-1};
    // incremental search bar
    HWND inc_bar_{nullptr};
    HWND inc_edit_{nullptr};
    HWND inc_case_{nullptr};
    HWND inc_status_{nullptr};
    // macro recording: steps "C<id>" command, "K<vk>,<mods>" key, "T<code unit>" char
    bool macro_recording_{false};
    bool macro_playing_{false};
    std::vector<std::string> macro_current_{};
    std::wstring last_run_cmd_{};
    editor::DocumentMapView doc_map_{};
    HBRUSH frame_bg_brush_{nullptr};
    HBRUSH panel_bg_brush_{nullptr};
    int toolbar_first_hidden_{-1};  // first toolbar item index that did not fit (chevron)
    int tab_scroll_first_{0};       // first visible tab when the tab bar overflows
    bool tab_overflow_{false};
    int tab_hover_button_{-1};
    std::size_t doc_map_last_top_{0};
    // pass 2b-1
    WNDPROC status_old_proc_{nullptr};
    bool search_extended_{false};
    bool search_dot_nl_{false};
    bool mark_bookmarks_lines_{false};
    std::vector<int> fif_hit_tab_{};          // per result hit: open-tab index, -1 = file on disk
    std::vector<std::size_t> fif_hit_len_{};  // per result hit: match length in characters
    // pass 2b-2a: function list
    HWND func_filter_edit_{nullptr};
    std::vector<std::size_t> func_rows_{};  // list row -> side_symbols_ index
    bool func_sorted_{false};
    int func_caret_row_{-2};
    std::size_t func_sig_seen_{0};
    std::size_t func_sig_built_{0};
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
