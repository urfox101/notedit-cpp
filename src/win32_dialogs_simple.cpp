// Small modal dialogs: Go To, input box, column editor, Run, Run macro, About,
// Summary and Shortcut mapper.  See include/notedit/win32_dialogs.hpp.
#ifdef _WIN32

#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <cwctype>

#include "notedit/win32_dialogs.hpp"
#include "win32_dialogs_base.hpp"

namespace notedit::win32::dialogs {

namespace {

using detail::DialogBase;

void ensure_common_controls() {
    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES | ICC_LISTVIEW_CLASSES | ICC_BAR_CLASSES | ICC_TAB_CLASSES;
    ::InitCommonControlsEx(&icc);
}

// Owns a font created with arbitrary attributes (GdiFont only covers the plain UI font).
class ExtraFont {
public:
    ExtraFont() = default;
    ExtraFont(const ExtraFont&) = delete;
    ExtraFont& operator=(const ExtraFont&) = delete;
    ~ExtraFont() { reset(); }
    void reset() {
        if (h_) ::DeleteObject(h_);
        h_ = nullptr;
    }
    void create(UINT dpi, int points, int weight, bool underline) {
        reset();
        h_ = ::CreateFontW(-MulDiv(points, static_cast<int>(dpi), 72), 0, 0, 0, weight, FALSE, underline ? TRUE : FALSE,
                           FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                           DEFAULT_PITCH | FF_SWISS, L"Microsoft JhengHei UI");
    }
    HFONT get() const noexcept { return h_; }

private:
    HFONT h_ = nullptr;
};

bool parse_u64(const std::wstring& s, std::uint64_t& out) {
    const std::wstring t = detail::trim(s);
    if (t.empty()) return false;
    std::uint64_t v = 0;
    for (wchar_t c : t) {
        if (c < L'0' || c > L'9') return false;
        const auto d = static_cast<std::uint64_t>(c - L'0');
        if (v > (UINT64_MAX - d) / 10) return false;
        v = v * 10 + d;
    }
    out = v;
    return true;
}

bool parse_i64(const std::wstring& s, std::int64_t& out) {
    const std::wstring t = detail::trim(s);
    if (t.empty()) return false;
    wchar_t* end = nullptr;
    errno = 0;
    const long long v = std::wcstoll(t.c_str(), &end, 10);
    if (errno != 0 || !end || *end != L'\0') return false;
    out = static_cast<std::int64_t>(v);
    return true;
}

void push_front_unique(std::vector<std::wstring>& h, const std::wstring& s, std::size_t max = 30) {
    if (s.empty()) return;
    h.erase(std::remove(h.begin(), h.end(), s), h.end());
    h.insert(h.begin(), s);
    if (h.size() > max) h.resize(max);
}

bool copy_to_clipboard(HWND owner, const std::wstring& text) {
    if (!::OpenClipboard(owner)) return false;
    ::EmptyClipboard();
    const std::size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    bool ok = false;
    if (HGLOBAL g = ::GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        if (void* p = ::GlobalLock(g)) {
            std::memcpy(p, text.c_str(), bytes);
            ::GlobalUnlock(g);
            ok = ::SetClipboardData(CF_UNICODETEXT, g) != nullptr;
        }
        if (!ok) ::GlobalFree(g);
    }
    ::CloseClipboard();
    return ok;
}

std::wstring to_lower(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(std::towlower(c));
    return s;
}

std::wstring to_upper(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(std::towupper(c));
    return s;
}

constexpr int kBtnW = 88;
constexpr int kBtnH = 26;

// ===========================================================================
// Go To
// ===========================================================================
enum : int { IDC_GT_LINE = 200, IDC_GT_OFFSET, IDC_GT_CUR, IDC_GT_EDIT_LABEL, IDC_GT_EDIT, IDC_GT_MAX };

class GoToDialog final : public DialogBase {
public:
    using DialogBase::run_modal;
    GoToDialog(const GoToRequest& r, bool dark) : req_(r) { set_dark_flag(dark); }
    std::optional<GoToResult> result;

protected:
    HWND on_init() override {
        set_client_size(300, 160);
        radio(IDC_GT_LINE, L"行(&L)", 16, 12, 100, 20, WS_GROUP | WS_TABSTOP);
        radio(IDC_GT_OFFSET, L"位移(&O)", 130, 12, 120, 20);
        label(L"目前位置:", 16, 44, 110, 18, -1, WS_GROUP);
        label(L"", 130, 44, 160, 18, IDC_GT_CUR);
        label(L"移至(&T):", 16, 72, 110, 18, IDC_GT_EDIT_LABEL);
        edit(IDC_GT_EDIT, 130, 68, 154, 24, ES_NUMBER);
        label(L"最大值:", 16, 102, 110, 18);
        label(L"", 130, 102, 160, 18, IDC_GT_MAX);
        push(IDOK, L"到(&G)", 300 - 2 * kBtnW - 22, 126, kBtnW, kBtnH);
        push(IDCANCEL, L"取消", 300 - kBtnW - 14, 126, kBtnW, kBtnH);
        set_default_button(IDOK);
        mode_ = req_.mode;
        set_checked(mode_ == GoToMode::Line ? IDC_GT_LINE : IDC_GT_OFFSET, true);
        refresh();
        return item(IDC_GT_EDIT);
    }
    bool on_command(int id, int code, HWND) override {
        if ((id == IDC_GT_LINE || id == IDC_GT_OFFSET) && code == BN_CLICKED) {
            const GoToMode m = checked(IDC_GT_LINE) ? GoToMode::Line : GoToMode::Offset;
            if (m != mode_) {
                mode_ = m;
                refresh();
            }
            return true;
        }
        return false;
    }
    bool on_ok() override {
        std::uint64_t v = 0;
        if (!parse_u64(text_of(IDC_GT_EDIT), v)) {
            ::MessageBeep(MB_ICONWARNING);
            HWND e = item(IDC_GT_EDIT);
            ::SetFocus(e);
            ::SendMessageW(e, EM_SETSEL, 0, -1);
            return false;
        }
        if (mode_ == GoToMode::Line)
            v = std::clamp<std::uint64_t>(v, 1, std::max<std::uint64_t>(req_.max_line, 1));
        else
            v = std::min(v, req_.max_offset);
        result = GoToResult{mode_, v};
        end(IDOK);
        return true;
    }

private:
    void refresh() {
        const bool line = mode_ == GoToMode::Line;
        set_text(IDC_GT_CUR, std::to_wstring(line ? req_.current_line : req_.current_offset));
        set_text(IDC_GT_MAX, std::to_wstring(line ? req_.max_line : req_.max_offset));
        set_text(IDC_GT_EDIT, L"");
    }
    GoToRequest req_;
    GoToMode mode_ = GoToMode::Line;
};

// ===========================================================================
// Input box
// ===========================================================================
enum : int { IDC_IB_PROMPT = 220, IDC_IB_EDIT, IDC_IB_ERROR };

class InputBox final : public DialogBase {
public:
    using DialogBase::run_modal;
    InputBox(const InputBoxOptions& o, bool dark) : opt_(o) { set_dark_flag(dark); }
    std::optional<std::wstring> result;

protected:
    HWND on_init() override {
        set_client_size(380, 134);
        label(opt_.prompt, 12, 12, 356, 36, IDC_IB_PROMPT);
        edit(IDC_IB_EDIT, 12, 50, 356, 24);
        label(L"", 12, 78, 356, 18, IDC_IB_ERROR, SS_NOPREFIX);
        push(IDOK, L"確定", 380 - 2 * kBtnW - 20, 100, kBtnW, kBtnH);
        push(IDCANCEL, L"取消", 380 - kBtnW - 12, 100, kBtnW, kBtnH);
        set_default_button(IDOK);
        set_text(IDC_IB_EDIT, opt_.initial);
        validate();
        HWND e = item(IDC_IB_EDIT);
        ::SendMessageW(e, EM_SETSEL, 0, -1);
        return e;
    }
    bool on_command(int id, int code, HWND) override {
        if (id == IDC_IB_EDIT && code == EN_CHANGE) {
            validate();
            return true;
        }
        return false;
    }
    bool on_ok() override {
        if (!validate()) {
            ::MessageBeep(MB_ICONWARNING);
            return false;
        }
        result = text_of(IDC_IB_EDIT);
        end(IDOK);
        return true;
    }
    bool on_message(UINT msg, WPARAM wp, LPARAM lp, LRESULT& res) override {
        if (msg == WM_CTLCOLORSTATIC && reinterpret_cast<HWND>(lp) == item(IDC_IB_ERROR)) {
            HDC dc = reinterpret_cast<HDC>(wp);
            ::SetTextColor(dc, dark() ? RGB(255, 110, 110) : RGB(200, 0, 0));
            ::SetBkColor(dc, bg_color());
            res = reinterpret_cast<LRESULT>(dark() ? bg_brush() : ::GetSysColorBrush(COLOR_BTNFACE));
            return true;
        }
        return false;
    }

private:
    bool validate() {
        std::wstring err;
        if (opt_.validate) err = opt_.validate(text_of(IDC_IB_EDIT));
        set_text(IDC_IB_ERROR, err);
        enable(IDOK, err.empty());
        return err.empty();
    }
    const InputBoxOptions& opt_;
};

// ===========================================================================
// Column editor
// ===========================================================================
enum : int {
    IDC_CE_TEXT_RADIO = 240,
    IDC_CE_TEXT,
    IDC_CE_NUM_RADIO,
    IDC_CE_INIT_L,
    IDC_CE_INIT,
    IDC_CE_INC_L,
    IDC_CE_INC,
    IDC_CE_REP_L,
    IDC_CE_REP,
    IDC_CE_PAD_L,
    IDC_CE_PAD,
    IDC_CE_FMT_GROUP,
    IDC_CE_DEC,
    IDC_CE_HEX,
    IDC_CE_OCT,
    IDC_CE_BIN,
    IDC_CE_UPPER,
};

class ColumnEditor final : public DialogBase {
public:
    using DialogBase::run_modal;
    ColumnEditor(const ColumnEditorResult& init, bool dark) : init_(init) { set_dark_flag(dark); }
    std::optional<ColumnEditorResult> result;

protected:
    HWND on_init() override {
        set_client_size(360, 380);
        group(L"", 8, 6, 344, 64);
        radio(IDC_CE_TEXT_RADIO, L"插入文字(&T)", 18, 6, 140, 20, WS_GROUP | WS_TABSTOP);
        edit(IDC_CE_TEXT, 22, 34, 316, 24, WS_GROUP);
        group(L"", 8, 80, 344, 252);
        radio(IDC_CE_NUM_RADIO, L"插入數字(&N)", 18, 80, 140, 20, WS_GROUP | WS_TABSTOP);
        label(L"初始值(&I):", 22, 112, 110, 18, IDC_CE_INIT_L, WS_GROUP);
        edit(IDC_CE_INIT, 140, 108, 198, 24);
        label(L"遞增值(&B):", 22, 142, 110, 18, IDC_CE_INC_L);
        edit(IDC_CE_INC, 140, 138, 198, 24);
        label(L"重複次數(&E):", 22, 172, 110, 18, IDC_CE_REP_L);
        edit(IDC_CE_REP, 140, 168, 198, 24, ES_NUMBER);
        label(L"前置字元(&L):", 22, 202, 110, 18, IDC_CE_PAD_L);
        add(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 140, 198, 198, 200, IDC_CE_PAD);
        group(L"格式", 22, 232, 316, 90, IDC_CE_FMT_GROUP);
        radio(IDC_CE_DEC, L"十進位(&D)", 34, 252, 130, 20, WS_GROUP | WS_TABSTOP);
        radio(IDC_CE_HEX, L"十六進位(&X)", 180, 252, 140, 20);
        radio(IDC_CE_OCT, L"八進位(&O)", 34, 274, 130, 20);
        radio(IDC_CE_BIN, L"二進位(&Y)", 180, 274, 140, 20);
        check(IDC_CE_UPPER, L"大寫十六進位字母(&U)", 34, 298, 280, 20, WS_GROUP);
        push(IDOK, L"確定", 360 - 2 * kBtnW - 20, 344, kBtnW, kBtnH, WS_GROUP);
        push(IDCANCEL, L"取消", 360 - kBtnW - 12, 344, kBtnW, kBtnH);
        set_default_button(IDOK);

        HWND pad = item(IDC_CE_PAD);
        for (const wchar_t* s : {L"無", L"零", L"空格"}) ::SendMessageW(pad, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(s));
        ::SendMessageW(pad, CB_SETCURSEL, static_cast<WPARAM>(init_.pad), 0);

        set_text(IDC_CE_TEXT, init_.text);
        set_text(IDC_CE_INIT, std::to_wstring(init_.initial));
        set_text(IDC_CE_INC, std::to_wstring(init_.increment));
        set_text(IDC_CE_REP, std::to_wstring(std::max(init_.repeat, 1)));
        set_checked(IDC_CE_TEXT_RADIO, !init_.numeric);
        set_checked(IDC_CE_NUM_RADIO, init_.numeric);
        const int fmt_ids[] = {IDC_CE_DEC, IDC_CE_HEX, IDC_CE_OCT, IDC_CE_BIN};
        set_checked(fmt_ids[static_cast<int>(init_.format)], true);
        set_checked(IDC_CE_UPPER, init_.hex_uppercase);
        update_enables();
        return item(init_.numeric ? IDC_CE_INIT : IDC_CE_TEXT);
    }
    bool on_command(int id, int code, HWND) override {
        if (code != BN_CLICKED) return false;
        if (id == IDC_CE_TEXT_RADIO || id == IDC_CE_NUM_RADIO) {
            // The two radios are in separate groups (each heads its own group box), so
            // keep them mutually exclusive by hand.
            set_checked(IDC_CE_TEXT_RADIO, id == IDC_CE_TEXT_RADIO);
            set_checked(IDC_CE_NUM_RADIO, id == IDC_CE_NUM_RADIO);
            update_enables();
            return true;
        }
        if (id == IDC_CE_DEC || id == IDC_CE_HEX || id == IDC_CE_OCT || id == IDC_CE_BIN) {
            update_enables();
            return true;
        }
        return false;
    }
    bool on_ok() override {
        ColumnEditorResult r = init_;
        r.numeric = checked(IDC_CE_NUM_RADIO);
        r.text = text_of(IDC_CE_TEXT);
        if (r.numeric) {
            std::uint64_t rep = 0;
            if (!parse_i64(text_of(IDC_CE_INIT), r.initial)) return fail(IDC_CE_INIT);
            if (!parse_i64(text_of(IDC_CE_INC), r.increment)) return fail(IDC_CE_INC);
            if (!parse_u64(text_of(IDC_CE_REP), rep) || rep == 0 || rep > 1000000) return fail(IDC_CE_REP);
            r.repeat = static_cast<int>(rep);
        }
        const LRESULT pad = ::SendMessageW(item(IDC_CE_PAD), CB_GETCURSEL, 0, 0);
        r.pad = pad == 1 ? ColumnPad::Zeros : pad == 2 ? ColumnPad::Spaces : ColumnPad::None;
        r.format = checked(IDC_CE_HEX)   ? ColumnNumberFormat::Hex
                   : checked(IDC_CE_OCT) ? ColumnNumberFormat::Octal
                   : checked(IDC_CE_BIN) ? ColumnNumberFormat::Binary
                                         : ColumnNumberFormat::Decimal;
        r.hex_uppercase = checked(IDC_CE_UPPER);
        result = r;
        end(IDOK);
        return true;
    }

private:
    bool fail(int id) {
        ::MessageBeep(MB_ICONWARNING);
        HWND e = item(id);
        ::SetFocus(e);
        ::SendMessageW(e, EM_SETSEL, 0, -1);
        return false;
    }
    void update_enables() {
        const bool num = checked(IDC_CE_NUM_RADIO);
        enable(IDC_CE_TEXT, !num);
        for (int id : {IDC_CE_INIT_L, IDC_CE_INIT, IDC_CE_INC_L, IDC_CE_INC, IDC_CE_REP_L, IDC_CE_REP, IDC_CE_PAD_L,
                       IDC_CE_PAD, IDC_CE_FMT_GROUP, IDC_CE_DEC, IDC_CE_HEX, IDC_CE_OCT, IDC_CE_BIN})
            enable(id, num);
        enable(IDC_CE_UPPER, num && checked(IDC_CE_HEX));
    }
    ColumnEditorResult init_;
};

// ===========================================================================
// Run
// ===========================================================================
enum : int { IDC_RUN_LABEL = 280, IDC_RUN_COMBO, IDC_RUN_BROWSE };

class RunDialog final : public DialogBase {
public:
    using DialogBase::run_modal;
    RunDialog(std::wstring& cmd, std::vector<std::wstring>& hist, bool dark) : cmd_(cmd), hist_(hist) {
        set_dark_flag(dark);
    }

protected:
    HWND on_init() override {
        set_client_size(420, 100);
        label(L"要執行的程式(&P):", 12, 12, 396, 18, IDC_RUN_LABEL);
        combo(IDC_RUN_COMBO, 12, 34, 356, 220);
        push(IDC_RUN_BROWSE, L"…", 374, 33, 34, 24);
        push(IDOK, L"執行(&R)", 420 - 2 * kBtnW - 20, 66, kBtnW, kBtnH);
        push(IDCANCEL, L"取消", 420 - kBtnW - 12, 66, kBtnW, kBtnH);
        set_default_button(IDOK);
        HWND c = item(IDC_RUN_COMBO);
        for (const auto& s : hist_) ::SendMessageW(c, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(s.c_str()));
        ::SetWindowTextW(c, (cmd_.empty() && !hist_.empty() ? hist_.front() : cmd_).c_str());
        ::SendMessageW(c, CB_SETEDITSEL, 0, MAKELPARAM(0, -1));
        return c;
    }
    bool on_command(int id, int code, HWND) override {
        if (id == IDC_RUN_BROWSE && code == BN_CLICKED) {
            browse();
            return true;
        }
        return false;
    }
    bool on_ok() override {
        const std::wstring c = detail::trim(text_of(IDC_RUN_COMBO));
        if (c.empty()) {
            ::MessageBeep(MB_ICONWARNING);
            ::SetFocus(item(IDC_RUN_COMBO));
            return false;
        }
        cmd_ = c;
        push_front_unique(hist_, c);
        end(IDOK);
        return true;
    }

private:
    void browse() {
        wchar_t buf[MAX_PATH * 4]{};
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = hwnd_;
        ofn.lpstrFilter = L"可執行檔 (*.exe;*.com;*.bat;*.cmd)\0*.exe;*.com;*.bat;*.cmd\0所有檔案 (*.*)\0*.*\0";
        ofn.lpstrFile = buf;
        ofn.nMaxFile = static_cast<DWORD>(std::size(buf));
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR | OFN_EXPLORER;
        if (!::GetOpenFileNameW(&ofn)) return;
        std::wstring p = buf;
        if (p.find(L' ') != std::wstring::npos) p = L"\"" + p + L"\"";
        HWND c = item(IDC_RUN_COMBO);
        ::SetWindowTextW(c, p.c_str());
        ::SetFocus(c);
        ::SendMessageW(c, CB_SETEDITSEL, 0, MAKELPARAM(-1, -1));
    }
    std::wstring& cmd_;
    std::vector<std::wstring>& hist_;
};

// ===========================================================================
// Run macro multiple times
// ===========================================================================
enum : int { IDC_RM_LABEL = 300, IDC_RM_COMBO, IDC_RM_TIMES_RADIO, IDC_RM_TIMES, IDC_RM_TIMES_L, IDC_RM_EOF };

class RunMacroDialog final : public DialogBase {
public:
    using DialogBase::run_modal;
    RunMacroDialog(const std::vector<std::wstring>& names, const RunMacroChoice& init, bool dark)
        : names_(names), init_(init) {
        set_dark_flag(dark);
    }
    std::optional<RunMacroChoice> result;

protected:
    HWND on_init() override {
        set_client_size(340, 160);
        label(L"要執行的巨集(&M):", 12, 14, 120, 18, IDC_RM_LABEL);
        add(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 134, 10, 194, 220, IDC_RM_COMBO);
        radio(IDC_RM_TIMES_RADIO, L"執行(&R)", 12, 50, 80, 20, WS_GROUP | WS_TABSTOP);
        edit(IDC_RM_TIMES, 96, 48, 70, 24, ES_NUMBER | WS_GROUP);
        label(L"次", 172, 52, 40, 18, IDC_RM_TIMES_L);
        radio(IDC_RM_EOF, L"執行到檔案結尾(&E)", 12, 80, 300, 20, WS_GROUP | WS_TABSTOP);
        push(IDOK, L"執行", 340 - 2 * kBtnW - 20, 124, kBtnW, kBtnH, WS_GROUP);
        push(IDCANCEL, L"取消", 340 - kBtnW - 12, 124, kBtnW, kBtnH);
        set_default_button(IDOK);
        HWND c = item(IDC_RM_COMBO);
        for (const auto& s : names_) ::SendMessageW(c, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(s.c_str()));
        if (!names_.empty())
            ::SendMessageW(c, CB_SETCURSEL, std::min(init_.macro_index, names_.size() - 1), 0);
        set_text(IDC_RM_TIMES, std::to_wstring(std::max(init_.times, 1)));
        set_eof(init_.until_end_of_file);
        enable(IDOK, !names_.empty());
        return names_.empty() ? item(IDCANCEL) : c;
    }
    bool on_command(int id, int code, HWND) override {
        if ((id == IDC_RM_TIMES_RADIO || id == IDC_RM_EOF) && code == BN_CLICKED) {
            set_eof(id == IDC_RM_EOF);
            return true;
        }
        return false;
    }
    bool on_ok() override {
        if (names_.empty()) return false;
        RunMacroChoice r;
        const LRESULT sel = ::SendMessageW(item(IDC_RM_COMBO), CB_GETCURSEL, 0, 0);
        r.macro_index = sel < 0 ? 0 : static_cast<std::size_t>(sel);
        r.until_end_of_file = checked(IDC_RM_EOF);
        std::uint64_t t = 1;
        if (!r.until_end_of_file) {
            if (!parse_u64(text_of(IDC_RM_TIMES), t) || t == 0 || t > 1000000000ULL) {
                ::MessageBeep(MB_ICONWARNING);
                HWND e = item(IDC_RM_TIMES);
                ::SetFocus(e);
                ::SendMessageW(e, EM_SETSEL, 0, -1);
                return false;
            }
        }
        r.times = static_cast<int>(t);
        result = r;
        end(IDOK);
        return true;
    }

private:
    void set_eof(bool eof) {
        set_checked(IDC_RM_TIMES_RADIO, !eof);
        set_checked(IDC_RM_EOF, eof);
        enable(IDC_RM_TIMES, !eof);
    }
    const std::vector<std::wstring>& names_;
    RunMacroChoice init_;
};

// ===========================================================================
// About
// ===========================================================================
enum : int { IDC_AB_ICON = 320, IDC_AB_NAME, IDC_AB_VERSION, IDC_AB_BUILD, IDC_AB_LICENSE, IDC_AB_URL };

class AboutDialog final : public DialogBase {
public:
    using DialogBase::run_modal;
    AboutDialog(const AboutInfo& info, bool dark) : info_(info) { set_dark_flag(dark); }

protected:
    HWND on_init() override {
        set_client_size(440, 330);
        HWND ic = add(L"STATIC", L"", SS_ICON | SS_CENTERIMAGE, 16, 16, 48, 48, IDC_AB_ICON);
        HICON icon = info_.icon ? info_.icon : ::LoadIconW(nullptr, IDI_APPLICATION);
        ::SendMessageW(ic, STM_SETICON, reinterpret_cast<WPARAM>(icon), 0);
        label(info_.app_name, 80, 14, 344, 28, IDC_AB_NAME, SS_NOPREFIX);
        label(info_.version, 80, 44, 344, 18, IDC_AB_VERSION, SS_NOPREFIX);
        label(info_.build_info, 80, 64, 344, 36, IDC_AB_BUILD, SS_NOPREFIX);
        HWND lic = add(L"EDIT", L"", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL | WS_TABSTOP, 16, 106, 408,
                       150, IDC_AB_LICENSE, WS_EX_CLIENTEDGE);
        // Normalise line endings for the multi-line edit control.
        std::wstring lt;
        lt.reserve(info_.license_text.size());
        for (std::size_t i = 0; i < info_.license_text.size(); ++i) {
            const wchar_t c = info_.license_text[i];
            if (c == L'\n' && (i == 0 || info_.license_text[i - 1] != L'\r')) lt += L'\r';
            lt += c;
        }
        ::SetWindowTextW(lic, lt.c_str());
        if (!info_.url.empty()) label(info_.url, 16, 266, 300, 20, IDC_AB_URL, SS_NOTIFY | SS_NOPREFIX);
        push(IDOK, L"確定", 440 - kBtnW - 16, 292, kBtnW, kBtnH);
        set_default_button(IDOK);
        make_fonts();
        return item(IDOK);
    }
    void on_dpi_changed() override { make_fonts(); }
    bool on_ok() override {
        end(IDOK);
        return true;
    }
    bool on_command(int id, int code, HWND) override {
        if (id == IDC_AB_URL && (code == STN_CLICKED || code == STN_DBLCLK)) {
            open_url();
            return true;
        }
        return false;
    }
    bool on_message(UINT msg, WPARAM wp, LPARAM lp, LRESULT& res) override {
        if (msg == WM_SETCURSOR && reinterpret_cast<HWND>(wp) == item(IDC_AB_URL) && item(IDC_AB_URL)) {
            ::SetCursor(::LoadCursorW(nullptr, IDC_HAND));
            res = TRUE;
            return true;
        }
        if (msg == WM_CTLCOLORSTATIC && reinterpret_cast<HWND>(lp) == item(IDC_AB_URL) && item(IDC_AB_URL)) {
            HDC dc = reinterpret_cast<HDC>(wp);
            ::SetTextColor(dc, dark() ? RGB(110, 170, 255) : RGB(0, 102, 204));
            ::SetBkColor(dc, bg_color());
            res = reinterpret_cast<LRESULT>(dark() ? bg_brush() : ::GetSysColorBrush(COLOR_BTNFACE));
            return true;
        }
        if (msg == WM_CTLCOLORSTATIC && dark() && reinterpret_cast<HWND>(lp) == item(IDC_AB_LICENSE)) {
            // Read-only edits send WM_CTLCOLORSTATIC; give them the control background.
            HDC dc = reinterpret_cast<HDC>(wp);
            ::SetTextColor(dc, text_color());
            ::SetBkColor(dc, ctl_bg_color());
            ctl_brush_.set(ctl_bg_color());
            res = reinterpret_cast<LRESULT>(ctl_brush_.get());
            return true;
        }
        return false;
    }

private:
    void make_fonts() {
        title_font_.create(dpi_, 14, FW_BOLD, false);
        link_font_.create(dpi_, 9, FW_NORMAL, true);
        ::SendMessageW(item(IDC_AB_NAME), WM_SETFONT, reinterpret_cast<WPARAM>(title_font_.get()), TRUE);
        if (HWND u = item(IDC_AB_URL)) ::SendMessageW(u, WM_SETFONT, reinterpret_cast<WPARAM>(link_font_.get()), TRUE);
    }
    void open_url() {
        if (!info_.url.empty())
            ::ShellExecuteW(hwnd_, L"open", info_.url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    const AboutInfo& info_;
    // Declared after nothing that uses them on destruction: the dialog window (and its
    // controls) is already gone when show_about returns, so deleting the fonts is safe.
    ExtraFont title_font_;
    ExtraFont link_font_;
    detail::GdiBrush ctl_brush_;
};

// ===========================================================================
// List-view helpers (Summary, Shortcut mapper)
// ===========================================================================
HWND make_list(DialogBase&, HWND lv) {
    ::SendMessageW(lv, LVM_SETEXTENDEDLISTVIEWSTYLE, 0,
                   LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_LABELTIP);
    return lv;
}

void add_column(HWND lv, int index, const wchar_t* text, int width_px) {
    LVCOLUMNW c{};
    c.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
    c.pszText = const_cast<wchar_t*>(text);
    c.cx = width_px;
    c.iSubItem = index;
    ::SendMessageW(lv, LVM_INSERTCOLUMNW, static_cast<WPARAM>(index), reinterpret_cast<LPARAM>(&c));
}

// ===========================================================================
// Summary
// ===========================================================================
enum : int { IDC_SU_LIST = 340, IDC_SU_COPY };

class SummaryDialog final : public DialogBase {
public:
    using DialogBase::run_modal;
    SummaryDialog(const std::vector<SummaryRow>& rows, bool dark) : rows_(rows) { set_dark_flag(dark); }

protected:
    HWND on_init() override {
        set_client_size(440, 330);
        HWND lv = make_list(*this, add(WC_LISTVIEWW, L"",
                                       LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER | WS_TABSTOP,
                                       12, 12, 416, 270, IDC_SU_LIST, WS_EX_CLIENTEDGE));
        add_column(lv, 0, L"項目", S(150));
        add_column(lv, 1, L"值", S(240));
        for (std::size_t i = 0; i < rows_.size(); ++i) {
            LVITEMW it{};
            it.mask = LVIF_TEXT;
            it.iItem = static_cast<int>(i);
            it.pszText = const_cast<wchar_t*>(rows_[i].label.c_str());
            const auto idx = ::SendMessageW(lv, LVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&it));
            LVITEMW sub{};
            sub.iSubItem = 1;
            sub.pszText = const_cast<wchar_t*>(rows_[i].value.c_str());
            ::SendMessageW(lv, LVM_SETITEMTEXTW, static_cast<WPARAM>(idx), reinterpret_cast<LPARAM>(&sub));
        }
        ::SendMessageW(lv, LVM_SETCOLUMNWIDTH, 1, LVSCW_AUTOSIZE_USEHEADER);
        push(IDC_SU_COPY, L"複製(&C)", 440 - 2 * kBtnW - 22, 292, kBtnW, kBtnH);
        push(IDOK, L"確定", 440 - kBtnW - 12, 292, kBtnW, kBtnH);
        set_default_button(IDOK);
        return item(IDOK);
    }
    void on_dpi_changed() override {
        HWND lv = item(IDC_SU_LIST);
        ::SendMessageW(lv, LVM_SETCOLUMNWIDTH, 0, S(150));
        ::SendMessageW(lv, LVM_SETCOLUMNWIDTH, 1, LVSCW_AUTOSIZE_USEHEADER);
    }
    bool on_ok() override {
        end(IDOK);
        return true;
    }
    bool on_command(int id, int code, HWND) override {
        if (id == IDC_SU_COPY && code == BN_CLICKED) {
            std::wstring s;
            for (const auto& r : rows_) s += r.label + L": " + r.value + L"\r\n";
            if (!copy_to_clipboard(hwnd_, s)) ::MessageBeep(MB_ICONWARNING);
            return true;
        }
        return false;
    }

private:
    const std::vector<SummaryRow>& rows_;
};

// ===========================================================================
// Shortcut mapper
// ===========================================================================
enum : int { IDC_SM_FILTER_L = 360, IDC_SM_FILTER, IDC_SM_LIST, IDC_SM_COUNT };

class ShortcutMapper final : public DialogBase {
public:
    using DialogBase::run_modal;
    ShortcutMapper(const std::vector<ShortcutRow>& rows, bool dark) : rows_(rows) {
        set_dark_flag(dark);
        lower_.reserve(rows.size());
        for (const auto& r : rows) lower_.push_back(to_lower(r.category + L"\x1f" + r.command + L"\x1f" + r.shortcut));
    }

protected:
    HWND on_init() override {
        set_client_size(620, 460);
        label(L"篩選(&F):", 12, 16, 70, 18, IDC_SM_FILTER_L);
        edit(IDC_SM_FILTER, 84, 12, 524, 24);
        HWND lv = make_list(*this, add(WC_LISTVIEWW, L"",
                                       LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_OWNERDATA | WS_TABSTOP, 12,
                                       44, 596, 366, IDC_SM_LIST, WS_EX_CLIENTEDGE));
        add_column(lv, 0, L"類別", S(130));
        add_column(lv, 1, L"名稱", S(300));
        add_column(lv, 2, L"快捷鍵", S(140));
        label(L"", 12, 426, 300, 18, IDC_SM_COUNT, SS_NOPREFIX);
        push(IDOK, L"關閉", 620 - kBtnW - 12, 420, kBtnW, kBtnH);
        set_default_button(IDOK);
        refilter();
        return item(IDC_SM_FILTER);
    }
    void on_dpi_changed() override {
        HWND lv = item(IDC_SM_LIST);
        ::SendMessageW(lv, LVM_SETCOLUMNWIDTH, 0, S(130));
        ::SendMessageW(lv, LVM_SETCOLUMNWIDTH, 1, S(300));
        ::SendMessageW(lv, LVM_SETCOLUMNWIDTH, 2, S(140));
    }
    bool on_ok() override {
        end(IDOK);
        return true;
    }
    bool on_command(int id, int code, HWND) override {
        if (id == IDC_SM_FILTER && code == EN_CHANGE) {
            refilter();
            return true;
        }
        return false;
    }
    bool on_notify(NMHDR* nm, LRESULT&) override {
        if (nm->idFrom != IDC_SM_LIST) return false;
        if (nm->code == LVN_GETDISPINFOW) {
            auto* di = reinterpret_cast<NMLVDISPINFOW*>(nm);
            if ((di->item.mask & LVIF_TEXT) && di->item.iItem >= 0 &&
                static_cast<std::size_t>(di->item.iItem) < view_.size()) {
                const ShortcutRow& r = rows_[view_[static_cast<std::size_t>(di->item.iItem)]];
                const std::wstring& s = di->item.iSubItem == 0 ? r.category
                                        : di->item.iSubItem == 1 ? r.command
                                                                 : r.shortcut;
                di->item.pszText = const_cast<wchar_t*>(s.c_str());
            }
            return true;
        }
        if (nm->code == LVN_COLUMNCLICK) {
            const int col = reinterpret_cast<NMLISTVIEW*>(nm)->iSubItem;
            if (col == sort_col_)
                sort_asc_ = !sort_asc_;
            else {
                sort_col_ = col;
                sort_asc_ = true;
            }
            apply_sort();
            return true;
        }
        return false;
    }

private:
    const std::wstring& key(std::size_t i) const {
        const ShortcutRow& r = rows_[i];
        return sort_col_ == 0 ? r.category : sort_col_ == 1 ? r.command : r.shortcut;
    }
    void refilter() {
        const std::wstring f = to_lower(detail::trim(text_of(IDC_SM_FILTER)));
        view_.clear();
        for (std::size_t i = 0; i < rows_.size(); ++i)
            if (f.empty() || lower_[i].find(f) != std::wstring::npos) view_.push_back(i);
        apply_sort();
        set_text(IDC_SM_COUNT, std::to_wstring(view_.size()) + L" / " + std::to_wstring(rows_.size()));
    }
    void apply_sort() {
        if (sort_col_ >= 0) {
            std::stable_sort(view_.begin(), view_.end(), [this](std::size_t a, std::size_t b) {
                const int c = ::CompareStringEx(LOCALE_NAME_USER_DEFAULT, NORM_IGNORECASE | SORT_DIGITSASNUMBERS,
                                                key(a).c_str(), -1, key(b).c_str(), -1, nullptr, nullptr, 0);
                return sort_asc_ ? c == CSTR_LESS_THAN : c == CSTR_GREATER_THAN;
            });
        }
        HWND lv = item(IDC_SM_LIST);
        ::SendMessageW(lv, LVM_SETITEMCOUNT, view_.size(), LVSICF_NOSCROLL);
        ::InvalidateRect(lv, nullptr, TRUE);
        // Sort arrow in the header.
        HWND hdr = reinterpret_cast<HWND>(::SendMessageW(lv, LVM_GETHEADER, 0, 0));
        for (int i = 0; i < 3; ++i) {
            HDITEMW hi{};
            hi.mask = HDI_FORMAT;
            ::SendMessageW(hdr, HDM_GETITEMW, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(&hi));
            hi.fmt &= ~(HDF_SORTUP | HDF_SORTDOWN);
            if (i == sort_col_) hi.fmt |= sort_asc_ ? HDF_SORTUP : HDF_SORTDOWN;
            ::SendMessageW(hdr, HDM_SETITEMW, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(&hi));
        }
    }
    const std::vector<ShortcutRow>& rows_;
    std::vector<std::wstring> lower_;
    std::vector<std::size_t> view_;
    int sort_col_ = -1;
    bool sort_asc_ = true;
};

// ---------------------------------------------------------------------------
// Run variables
// ---------------------------------------------------------------------------
std::wstring dir_part(const std::wstring& p) {
    const auto k = p.find_last_of(L"\\/");
    return k == std::wstring::npos ? std::wstring{} : p.substr(0, k);
}
std::wstring file_part(const std::wstring& p) {
    const auto k = p.find_last_of(L"\\/");
    return k == std::wstring::npos ? p : p.substr(k + 1);
}

}  // namespace

// ===========================================================================
// Public API
// ===========================================================================
std::optional<GoToResult> show_goto(HWND owner, const GoToRequest& req, bool dark) {
    ensure_common_controls();
    GoToDialog d(req, dark);
    if (d.run_modal(owner, L"移至...") != IDOK) return std::nullopt;
    return d.result;
}

std::optional<std::wstring> show_input_box(HWND owner, const InputBoxOptions& opt, bool dark) {
    ensure_common_controls();
    InputBox d(opt, dark);
    if (d.run_modal(owner, opt.title.c_str()) != IDOK) return std::nullopt;
    return d.result;
}

std::optional<ColumnEditorResult> show_column_editor(HWND owner, const ColumnEditorResult& initial, bool dark) {
    ensure_common_controls();
    ColumnEditor d(initial, dark);
    if (d.run_modal(owner, L"直行編輯器") != IDOK) return std::nullopt;
    return d.result;
}

std::vector<std::wstring> format_column_numbers(const ColumnEditorResult& r, std::size_t line_count) {
    std::vector<std::wstring> out;
    out.reserve(line_count);
    if (!r.numeric) {
        out.assign(line_count, r.text);
        return out;
    }
    const unsigned base = r.format == ColumnNumberFormat::Hex     ? 16U
                          : r.format == ColumnNumberFormat::Octal  ? 8U
                          : r.format == ColumnNumberFormat::Binary ? 2U
                                                                   : 10U;
    const wchar_t* digits = r.hex_uppercase ? L"0123456789ABCDEF" : L"0123456789abcdef";
    const std::uint64_t repeat = static_cast<std::uint64_t>(std::max(r.repeat, 1));
    struct Num {
        bool neg;
        std::wstring mag;
    };
    std::vector<Num> nums;
    nums.reserve(line_count);
    std::size_t width = 0;
    for (std::size_t i = 0; i < line_count; ++i) {
        // Two's-complement wrap-around on overflow (well defined in unsigned arithmetic).
        const std::uint64_t step = static_cast<std::uint64_t>(i) / repeat;
        const std::uint64_t uv =
            static_cast<std::uint64_t>(r.initial) + step * static_cast<std::uint64_t>(r.increment);
        const auto v = static_cast<std::int64_t>(uv);
        const bool neg = v < 0;
        std::uint64_t m = neg ? (0 - uv) : uv;
        std::wstring s;
        do {
            s.insert(s.begin(), digits[m % base]);
            m /= base;
        } while (m);
        width = std::max(width, s.size() + (neg ? 1U : 0U));
        nums.push_back({neg, std::move(s)});
    }
    for (auto& n : nums) {
        const std::size_t len = n.mag.size() + (n.neg ? 1U : 0U);
        std::wstring s;
        if (r.pad == ColumnPad::Zeros && len < width)
            s = (n.neg ? L"-" : L"") + std::wstring(width - len, L'0') + n.mag;
        else if (r.pad == ColumnPad::Spaces && len < width)
            s = std::wstring(width - len, L' ') + (n.neg ? L"-" : L"") + n.mag;
        else
            s = (n.neg ? L"-" : L"") + n.mag;
        out.push_back(std::move(s));
    }
    return out;
}

std::wstring expand_run_variables(const std::wstring& command, const RunVariables& vars) {
    std::wstring out;
    out.reserve(command.size());
    std::size_t i = 0;
    while (i < command.size()) {
        if (command.compare(i, 2, L"$(") == 0) {
            const auto close = command.find(L')', i + 2);
            if (close != std::wstring::npos) {
                const std::wstring name = command.substr(i + 2, close - i - 2);
                const std::wstring up = to_upper(name);
                const std::wstring& p = vars.full_current_path;
                std::optional<std::wstring> val;
                if (up == L"FULL_CURRENT_PATH")
                    val = p;
                else if (up == L"CURRENT_DIRECTORY")
                    val = dir_part(p);
                else if (up == L"FILE_NAME")
                    val = file_part(p);
                else if (up == L"NAME_PART" || up == L"EXT_PART") {
                    const std::wstring fn = file_part(p);
                    const auto dot = fn.find_last_of(L'.');
                    if (up == L"NAME_PART")
                        val = dot == std::wstring::npos ? fn : fn.substr(0, dot);
                    else
                        val = dot == std::wstring::npos ? std::wstring{} : fn.substr(dot + 1);
                } else if (up == L"CURRENT_WORD")
                    val = vars.current_word;
                else if (up == L"CURRENT_LINE")
                    val = std::to_wstring(vars.current_line);
                else if (up == L"CURRENT_COLUMN")
                    val = std::to_wstring(vars.current_column);
                else if (up == L"NOTEDIT_DIRECTORY")
                    val = vars.notedit_directory;
                else if (up.size() > 4 && up.compare(0, 4, L"SYS.") == 0) {
                    const std::wstring env = name.substr(4);
                    const DWORD n = ::GetEnvironmentVariableW(env.c_str(), nullptr, 0);
                    if (n > 0) {
                        std::wstring v(n, L'\0');
                        const DWORD got = ::GetEnvironmentVariableW(env.c_str(), v.data(), n);
                        v.resize(got < n ? got : 0);
                        val = std::move(v);
                    } else {
                        val = std::wstring{};  // undefined environment variable -> empty (as Notepad++)
                    }
                }
                if (val) {
                    out += *val;
                    i = close + 1;
                    continue;
                }
            }
        }
        out += command[i++];
    }
    return out;
}

bool show_run_dialog(HWND owner, std::wstring& command, std::vector<std::wstring>& history, bool dark) {
    ensure_common_controls();
    RunDialog d(command, history, dark);
    return d.run_modal(owner, L"執行...") == IDOK;
}

std::optional<RunMacroChoice> show_run_macro_dialog(HWND owner, const std::vector<std::wstring>& macro_names,
                                                    const RunMacroChoice& initial, bool dark) {
    ensure_common_controls();
    RunMacroDialog d(macro_names, initial, dark);
    if (d.run_modal(owner, L"執行巨集多次") != IDOK) return std::nullopt;
    return d.result;
}

void show_about(HWND owner, const AboutInfo& info, bool dark) {
    ensure_common_controls();
    AboutDialog d(info, dark);
    const std::wstring title = L"關於 " + info.app_name;
    d.run_modal(owner, title.c_str());
}

void show_summary(HWND owner, const std::vector<SummaryRow>& rows, bool dark) {
    ensure_common_controls();
    SummaryDialog d(rows, dark);
    d.run_modal(owner, L"摘要");
}

void show_shortcut_mapper(HWND owner, const std::vector<ShortcutRow>& rows, bool dark) {
    ensure_common_controls();
    ShortcutMapper d(rows, dark);
    d.run_modal(owner, L"快捷鍵對應");
}

}  // namespace notedit::win32::dialogs

#endif
