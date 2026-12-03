// Preferences dialog (Notepad++ "偏好設定" layout): category list on the left, the
// selected page on the right, 關閉 at the bottom. Every change is written to the model
// immediately and reported through PreferencesHost::on_apply for live preview.
#ifdef _WIN32

#include <windows.h>
#include <commdlg.h>
#include <dwmapi.h>

#include <algorithm>
#include <array>
#include <cwchar>

#include "notedit/win32_dialogs.hpp"
#include "win32_dialogs_base.hpp"

namespace notedit::win32::dialogs {

namespace {

enum Ids : int {
    IDC_CAT = 100,
    IDC_THEME,
    IDC_LANG,
    IDC_FONT_LABEL,
    IDC_FONT_BTN,
    IDC_SHELL_INSTALL,
    IDC_SHELL_REMOVE,
    IDC_EOL0 = 110,  // .. +2
    IDC_ENC0 = 120,  // .. +4
    IDC_IND0 = 130,  // .. +2
    IDC_DYN = 200,   // check boxes / number edits
};

constexpr int kClientW = 640;
constexpr int kClientH = 440;
constexpr int kPageX = 168;
constexpr int kPageW = kClientW - kPageX - 12;

constexpr std::array<const wchar_t*, 12> kCategories = {
    L"一般",       L"編輯",     L"深色模式", L"邊界/框線",          L"新文件預設", L"縮排",
    L"醒目提示",   L"自動完成", L"備份",     L"最近開啟的檔案歷程", L"檔案關聯",   L"其他",
};

using M = PreferencesModel;

struct BoolBind {
    int id;
    bool M::*field;
};
struct IntBind {
    int id;
    int M::*field;
    int lo;
    int hi;
};

class PrefsDlg final : public detail::DialogBase {
public:
    PrefsDlg(PreferencesModel& m, const PreferencesHost& h) : m_(m), host_(h) {}
    bool run(HWND owner, bool dark) {
        set_dark_flag(dark);
        run_modal(owner, L"偏好設定");
        return changed_;
    }

private:
    PreferencesModel& m_;
    const PreferencesHost& host_;
    bool changed_ = false;
    bool loading_ = true;
    int next_id_ = IDC_DYN;
    std::size_t cur_page_ = 0;
    std::array<std::vector<HWND>, kCategories.size()> pages_{};
    std::vector<BoolBind> bools_;
    std::vector<IntBind> ints_;
    std::vector<HWND> ac_deps_;

    void update_enabled() {
        for (HWND h : ac_deps_) ::EnableWindow(h, m_.autocomplete ? TRUE : FALSE);
    }

    // ----- building helpers -------------------------------------------------
    HWND reg(HWND h) {
        if (h) pages_[cur_page_].push_back(h);
        return h;
    }
    void page(std::size_t i) { cur_page_ = i; }
    HWND title(const wchar_t* text, int& y) {
        HWND h = reg(label(text, kPageX, y, kPageW, 20));
        y += 26;
        return h;
    }
    void add_check(const wchar_t* text, bool M::*f, int x, int& y, int w = kPageW) {
        const int id = next_id_++;
        reg(check(id, text, x, y, w, 20, WS_GROUP));
        set_checked(id, m_.*f);
        bools_.push_back({id, f});
        y += 26;
    }
    void add_int(const wchar_t* text, int M::*f, int lo, int hi, int x, int& y, int label_w,
                 const wchar_t* suffix = nullptr) {
        reg(label(text, x, y + 3, label_w, 20));
        const int id = next_id_++;
        HWND e = reg(edit(id, x + label_w + 4, y, 56, 22, ES_NUMBER | WS_GROUP));
        HWND ud = reg(add(UPDOWN_CLASSW, L"", UDS_SETBUDDYINT | UDS_ARROWKEYS | UDS_NOTHOUSANDS, x + label_w + 60, y,
                          18, 22));
        ::SendMessageW(ud, UDM_SETBUDDY, reinterpret_cast<WPARAM>(e), 0);
        ::SendMessageW(ud, UDM_SETRANGE32, static_cast<WPARAM>(lo), static_cast<LPARAM>(hi));
        ::SendMessageW(ud, UDM_SETPOS32, 0, static_cast<LPARAM>(std::clamp(m_.*f, lo, hi)));
        ::SendMessageW(e, EM_SETLIMITTEXT, 6, 0);
        if (suffix) reg(label(suffix, x + label_w + 84, y + 3, kPageW - (x - kPageX) - label_w - 84, 20));
        ints_.push_back({id, f, lo, hi});
        y += 30;
    }
    void add_radios(int base_id, std::initializer_list<const wchar_t*> texts, int selected, int x, int& y,
                    int w = 260) {
        int i = 0;
        for (const wchar_t* t : texts) {
            reg(radio(base_id + i, t, x, y, w, 20, i == 0 ? (WS_GROUP | WS_TABSTOP) : 0));
            set_checked(base_id + i, i == selected);
            ++i;
            y += 24;
        }
    }
    HWND add_list_combo(int id, const std::vector<std::wstring>& items, const std::wstring& current, int x, int y,
                        int w) {
        HWND c = reg(add(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP | WS_GROUP, x, y, w, 240, id));
        int sel = items.empty() ? -1 : 0;
        for (std::size_t i = 0; i < items.size(); ++i) {
            ::SendMessageW(c, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(items[i].c_str()));
            if (items[i] == current) sel = static_cast<int>(i);
        }
        ::SendMessageW(c, CB_SETCURSEL, static_cast<WPARAM>(sel), 0);
        return c;
    }
    void update_font_label() {
        set_text(IDC_FONT_LABEL, m_.font_name + L", " + std::to_wstring(m_.font_points) + L" pt");
    }

    // ----- pages -----------------------------------------------------------
    HWND on_init() override {
        INITCOMMONCONTROLSEX icc{static_cast<DWORD>(sizeof(INITCOMMONCONTROLSEX)), ICC_UPDOWN_CLASS | ICC_STANDARD_CLASSES};
        ::InitCommonControlsEx(&icc);
        set_client_size(kClientW, kClientH);

        HWND cat = add(L"LISTBOX", L"", LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | WS_VSCROLL | WS_TABSTOP | WS_GROUP, 12, 12,
                       kPageX - 24, kClientH - 60, IDC_CAT, WS_EX_CLIENTEDGE);
        for (const wchar_t* c : kCategories) ::SendMessageW(cat, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(c));

        const int x = kPageX;
        const int xi = kPageX + 12;  // indented (inside group boxes)
        int y = 0;

        page(0);  // 一般
        y = 12;
        title(L"工具列與狀態列", y);
        add_check(L"顯示工具列(&T)", &M::show_toolbar, xi, y);
        add_check(L"大圖示(&L)", &M::large_icons, xi, y);
        add_check(L"顯示狀態列(&S)", &M::show_statusbar, xi, y);
        y += 8;
        title(L"分頁列", y);
        add_check(L"在每個分頁上顯示關閉按鈕(&B)", &M::tab_close_button, xi, y);
        add_check(L"在分頁上按兩下滑鼠左鍵以關閉文件(&D)", &M::tab_double_click_close, xi, y);

        page(1);  // 編輯
        y = 12;
        title(L"游標設定", y);
        add_int(L"寬度(&W):", &M::caret_width, 1, 3, xi, y, 150, L"像素 (1 - 3)");
        add_int(L"閃爍間隔(&I):", &M::caret_blink_ms, 0, 5000, xi, y, 150, L"毫秒 (0 = 不閃爍)");
        y += 6;
        add_check(L"醒目提示目前所在行(&H)", &M::highlight_current_line, x, y);
        add_check(L"啟用多重編輯 (Ctrl + 滑鼠點選/選取)(&M)", &M::multi_edit, x, y);
        add_check(L"啟用捲動超過最後一行(&E)", &M::scroll_beyond_last_line, x, y);
        y += 6;
        add_int(L"額外行距(&P):", &M::line_spacing, 0, 8, x, y, 162, L"像素 (0 - 8)");

        page(2);  // 深色模式
        y = 12;
        add_check(L"啟用深色模式(&D)", &M::dark_mode, x, y);
        y += 6;
        reg(label(L"佈景主題(&T):", x, y + 3, 120, 20));
        add_list_combo(IDC_THEME, host_.theme_names, m_.theme, x + 124, y, 240);

        page(3);  // 邊界/框線
        y = 12;
        title(L"邊界", y);
        add_check(L"顯示行號(&L)", &M::show_line_numbers, xi, y);
        add_check(L"顯示書籤(&B)", &M::show_bookmark_margin, xi, y);
        add_check(L"顯示摺疊邊界(&F)", &M::show_fold_margin, xi, y);
        y += 8;
        title(L"垂直邊緣設定", y);
        add_int(L"垂直邊緣欄位(&V):", &M::vertical_edge_column, 0, 999, xi, y, 150, L"(0 = 關閉)");

        page(4);  // 新文件預設
        y = 12;
        reg(group(L"換行格式", x, y, 200, 104));
        {
            int yy = y + 22;
            add_radios(IDC_EOL0, {L"&Windows (CR LF)", L"&Unix (LF)", L"&Macintosh (CR)"},
                       static_cast<int>(m_.new_doc_eol), xi, yy, 180);
        }
        reg(group(L"編碼", x + 212, y, kPageW - 212, 152));
        {
            int yy = y + 22;
            add_radios(IDC_ENC0, {L"UTF-&8", L"UTF-8 &BOM", L"UTF-16 &LE BOM", L"UTF-16 B&E BOM", L"&ANSI"},
                       static_cast<int>(m_.new_doc_encoding), x + 224, yy, kPageW - 236);
        }
        y += 168;
        reg(label(L"預設語言(&G):", x, y + 3, 120, 20));
        add_list_combo(IDC_LANG, host_.languages, m_.new_doc_language, x + 124, y, 240);

        page(5);  // 縮排
        y = 12;
        title(L"縮排設定", y);
        add_int(L"縮排大小(&S):", &M::tab_width, 1, 16, xi, y, 150);
        add_check(L"以空白取代(&R)", &M::tab_to_spaces, xi, y);
        y += 8;
        reg(group(L"自動縮排", x, y, 260, 100));
        {
            int yy = y + 22;
            add_radios(IDC_IND0, {L"無(&N)", L"基本(&B)", L"進階(&A) (C 類語言與 Python)"},
                       static_cast<int>(m_.auto_indent), xi, yy, 240);
        }

        page(6);  // 醒目提示
        y = 12;
        add_check(L"啟用智慧醒目提示(&S)", &M::smart_highlight, x, y);
        add_check(L"醒目提示對應的括號(&B)", &M::match_brace_highlight, x, y);

        page(7);  // 自動完成
        y = 12;
        add_check(L"啟用自動完成(&E)", &M::autocomplete, x, y);
        add_int(L"從第幾個字元開始(&F):", &M::autocomplete_from_char, 1, 9, xi, y, 150);
        ac_deps_.assign(pages_[7].end() - 3, pages_[7].end());  // label, edit, up-down
        y += 8;
        reg(group(L"自動插入", x, y, 260, 150));
        {
            int yy = y + 22;
            add_check(L"( )", &M::auto_close_paren, xi, yy, 230);
            add_check(L"[ ]", &M::auto_close_bracket, xi, yy, 230);
            add_check(L"{ }", &M::auto_close_brace, xi, yy, 230);
            add_check(L"\" \"", &M::auto_close_dquote, xi, yy, 230);
            add_check(L"' '", &M::auto_close_squote, xi, yy, 230);
        }

        page(8);  // 備份
        y = 12;
        add_check(L"記住目前的工作階段，供下次啟動時使用(&R)", &M::remember_session, x, y);
        y += 6;
        add_int(L"自動備份間隔(&B):", &M::backup_interval_seconds, 0, 3600, x, y, 162, L"秒 (0 = 關閉)");

        page(9);  // 最近開啟的檔案歷程
        y = 12;
        add_int(L"最多項目數(&M):", &M::recent_files_max, 0, 30, x, y, 162, L"(0 - 30)");

        page(10);  // 檔案關聯
        y = 12;
        reg(label(L"在 Windows 檔案總管的右鍵選單加入「以 NotEdit 編輯」項目。\n"
                  L"安裝或移除後，檔案總管可能需要重新開啟才會更新。",
                  x, y, kPageW, 44));
        y += 54;
        reg(push(IDC_SHELL_INSTALL, L"安裝右鍵選單(&I)", x, y, 160, 26, WS_GROUP));
        reg(push(IDC_SHELL_REMOVE, L"移除右鍵選單(&U)", x + 172, y, 160, 26));
        enable(IDC_SHELL_INSTALL, static_cast<bool>(host_.on_shell_integration));
        enable(IDC_SHELL_REMOVE, static_cast<bool>(host_.on_shell_integration));

        page(11);  // 其他
        y = 12;
        add_check(L"自動偵測檔案狀態 (外部修改時通知)(&D)", &M::auto_detect_file_status, x, y);
        add_check(L"單一執行個體 (在已開啟的視窗中開啟檔案)(&S)", &M::single_instance, x, y);
        y += 8;
        title(L"編輯器字型", y);
        reg(label(L"", xi, y + 4, 240, 20, IDC_FONT_LABEL, SS_SUNKEN | SS_CENTERIMAGE));
        reg(push(IDC_FONT_BTN, L"選擇字型(&F)…", xi + 250, y, 120, 26, WS_GROUP));
        update_font_label();

        push(IDOK, L"關閉", kClientW - 112, kClientH - 38, 100, 28, WS_GROUP);
        set_default_button(IDOK);

        const int start =
            std::clamp(host_.initial_page, 0, static_cast<int>(kCategories.size()) - 1);
        ::SendMessageW(cat, LB_SETCURSEL, static_cast<WPARAM>(start), 0);
        show_page(static_cast<std::size_t>(start));
        update_enabled();
        loading_ = false;
        return cat;
    }

    void show_page(std::size_t p) {
        for (std::size_t i = 0; i < pages_.size(); ++i)
            for (HWND h : pages_[i]) ::ShowWindow(h, i == p ? SW_SHOWNA : SW_HIDE);
    }

    // ----- change handling ---------------------------------------------------
    void commit() {
        changed_ = true;
        if (host_.on_apply) {
            host_.on_apply(m_);
            sync_from_model();  // the host may adjust fields (e.g. theme on a light/dark toggle)
        }
    }

    void select_combo(int id, const std::wstring& value) {
        const LRESULT i = ::SendMessageW(item(id), CB_FINDSTRINGEXACT, static_cast<WPARAM>(-1),
                                         reinterpret_cast<LPARAM>(value.c_str()));
        if (i != CB_ERR) ::SendMessageW(item(id), CB_SETCURSEL, static_cast<WPARAM>(i), 0);
    }

    // Refresh controls from the model without re-triggering on_apply. Number edits are
    // left alone (the user may be typing in one).
    void sync_from_model() {
        const bool was_loading = loading_;
        loading_ = true;
        for (const auto& b : bools_)
            if (checked(b.id) != m_.*(b.field)) set_checked(b.id, m_.*(b.field));
        for (int i = 0; i < 3; ++i) set_checked(IDC_EOL0 + i, static_cast<int>(m_.new_doc_eol) == i);
        for (int i = 0; i < 5; ++i) set_checked(IDC_ENC0 + i, static_cast<int>(m_.new_doc_encoding) == i);
        for (int i = 0; i < 3; ++i) set_checked(IDC_IND0 + i, static_cast<int>(m_.auto_indent) == i);
        select_combo(IDC_THEME, m_.theme);
        if (!m_.new_doc_language.empty()) select_combo(IDC_LANG, m_.new_doc_language);
        update_font_label();
        update_enabled();
        if (m_.dark_mode != dark()) retheme(m_.dark_mode);
        loading_ = was_loading;
    }

    void retheme(bool d) {
        set_dark_flag(d);
        apply_theme();  // sets DWMWA_USE_IMMERSIVE_DARK_MODE
        // DWM does not repaint the caption of a visible window by itself: force a
        // frame change and a 1-px size nudge so the title bar picks up the new colour.
        constexpr UINT kFlags = SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER;
        ::SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0, kFlags | SWP_NOSIZE | SWP_FRAMECHANGED);
        RECT rc{};
        ::GetWindowRect(hwnd_, &rc);
        const int w = rc.right - rc.left;
        const int h = rc.bottom - rc.top;
        ::SetWindowPos(hwnd_, nullptr, 0, 0, w + 1, h, kFlags);
        ::SetWindowPos(hwnd_, nullptr, 0, 0, w, h, kFlags);
        ::RedrawWindow(hwnd_, nullptr, nullptr, RDW_FRAME | RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
        // Windows 11: setting the caption colour makes DWM redraw the caption at once
        // (DWMWA_CAPTION_COLOR = 35, DWMWA_COLOR_DEFAULT = 0xFFFFFFFF; fails harmlessly on Windows 10).
        const COLORREF caption = d ? RGB(32, 32, 32) : 0xFFFFFFFFu;
        ::DwmSetWindowAttribute(hwnd_, 35, &caption, sizeof(caption));
        ::SendMessageW(hwnd_, WM_NCACTIVATE, FALSE, 0);
        ::SendMessageW(hwnd_, WM_NCACTIVATE, TRUE, 0);
        // Last resort that always works: re-show the frame (brief flicker, focus kept).
        HWND focus = ::GetFocus();
        ::ShowWindow(hwnd_, SW_HIDE);
        ::ShowWindow(hwnd_, SW_SHOW);
        if (focus) ::SetFocus(focus);
    }

    template <typename T>
    void set_field(T M::*f, const T& v) {
        if (m_.*f == v) return;
        m_.*f = v;
        commit();
    }

    std::wstring combo_text(int id) const {
        HWND c = item(id);
        const LRESULT sel = ::SendMessageW(c, CB_GETCURSEL, 0, 0);
        if (sel == CB_ERR) return {};
        const LRESULT n = ::SendMessageW(c, CB_GETLBTEXTLEN, static_cast<WPARAM>(sel), 0);
        if (n == CB_ERR) return {};
        std::wstring s(static_cast<std::size_t>(n) + 1, L'\0');
        ::SendMessageW(c, CB_GETLBTEXT, static_cast<WPARAM>(sel), reinterpret_cast<LPARAM>(s.data()));
        s.resize(std::wcslen(s.c_str()));
        return s;
    }

    void choose_font() {
        LOGFONTW lf{};
        lf.lfHeight = -MulDiv(m_.font_points, static_cast<int>(dpi_), 72);
        lf.lfCharSet = DEFAULT_CHARSET;
        wcsncpy_s(lf.lfFaceName, m_.font_name.c_str(), _TRUNCATE);
        CHOOSEFONTW cf{};
        cf.lStructSize = sizeof(cf);
        cf.hwndOwner = hwnd_;
        cf.lpLogFont = &lf;
        cf.Flags = CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT | CF_NOVERTFONTS | CF_FORCEFONTEXIST;
        if (!::ChooseFontW(&cf)) return;
        const int pts = std::max(1, (cf.iPointSize + 5) / 10);
        const std::wstring face = lf.lfFaceName;
        if (face == m_.font_name && pts == m_.font_points) return;
        m_.font_name = face;
        m_.font_points = pts;
        update_font_label();
        commit();
    }

    bool on_command(int id, int code, HWND) override {
        if (loading_) return false;
        if (id == IDC_CAT && code == LBN_SELCHANGE) {
            const LRESULT s = ::SendMessageW(item(IDC_CAT), LB_GETCURSEL, 0, 0);
            if (s >= 0) show_page(static_cast<std::size_t>(s));
            return true;
        }
        for (const auto& b : bools_) {
            if (b.id == id && code == BN_CLICKED) {
                set_field(b.field, checked(id));
                update_enabled();
                if (m_.dark_mode != dark()) retheme(m_.dark_mode);
                return true;
            }
        }
        for (const auto& n : ints_) {
            if (n.id != id) continue;
            if (code == EN_CHANGE) {
                const std::wstring t = text_of(id);
                if (t.empty()) return true;
                const long v = std::wcstol(t.c_str(), nullptr, 10);
                if (v >= n.lo && v <= n.hi) set_field(n.field, static_cast<int>(v));
            } else if (code == EN_KILLFOCUS) {
                loading_ = true;
                set_text(id, std::to_wstring(std::clamp(m_.*(n.field), n.lo, n.hi)));
                loading_ = false;
            }
            return true;
        }
        if (code == BN_CLICKED) {
            if (id >= IDC_EOL0 && id <= IDC_EOL0 + 2) {
                set_field(&M::new_doc_eol, static_cast<NewDocEol>(id - IDC_EOL0));
                return true;
            }
            if (id >= IDC_ENC0 && id <= IDC_ENC0 + 4) {
                set_field(&M::new_doc_encoding, static_cast<NewDocEncoding>(id - IDC_ENC0));
                return true;
            }
            if (id >= IDC_IND0 && id <= IDC_IND0 + 2) {
                set_field(&M::auto_indent, static_cast<AutoIndent>(id - IDC_IND0));
                return true;
            }
            if (id == IDC_FONT_BTN) {
                choose_font();
                return true;
            }
            if (id == IDC_SHELL_INSTALL || id == IDC_SHELL_REMOVE) {
                if (host_.on_shell_integration) host_.on_shell_integration(id == IDC_SHELL_INSTALL);
                return true;
            }
        }
        if (code == CBN_SELCHANGE && id == IDC_THEME) {
            set_field(&M::theme, combo_text(IDC_THEME));
            return true;
        }
        if (code == CBN_SELCHANGE && id == IDC_LANG) {
            set_field(&M::new_doc_language, combo_text(IDC_LANG));
            return true;
        }
        return false;
    }

    bool on_ok() override {
        end(IDOK);
        return true;
    }
};

}  // namespace

bool show_preferences(HWND owner, PreferencesModel& model, const PreferencesHost& host, bool dark) {
    PrefsDlg dlg(model, host);
    return dlg.run(owner, dark);
}

}  // namespace notedit::win32::dialogs

#endif
