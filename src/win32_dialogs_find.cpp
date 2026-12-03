#ifdef _WIN32

#include <shobjidl.h>

#include <algorithm>

#include "notedit/win32_dialogs.hpp"
#include "win32_dialogs_base.hpp"

namespace notedit::win32::dialogs {

namespace {

enum Ids : int {
    IDC_TAB = 100,
    IDC_FIND_LABEL,
    IDC_FIND_COMBO,
    IDC_REPL_LABEL,
    IDC_REPL_COMBO,
    IDC_FILT_LABEL,
    IDC_FILT_COMBO,
    IDC_DIR_LABEL,
    IDC_DIR_COMBO,
    IDC_DIR_BROWSE,
    IDC_BACKWARD,
    IDC_WHOLE,
    IDC_CASE,
    IDC_WRAP,
    IDC_INSEL,
    IDC_BOOKMARK,
    IDC_PURGE,
    IDC_FOLLOW,
    IDC_RECURSE,
    IDC_HIDDEN,
    IDC_MODE_GROUP,
    IDC_MODE_NORMAL,
    IDC_MODE_EXT,
    IDC_MODE_REGEX,
    IDC_DOTNL,
    IDC_TRANS_GROUP,
    IDC_TRANS_CHECK,
    IDC_TRANS_SLIDER,
    IDC_STATUS,
    IDC_B_FINDNEXT,
    IDC_B_COUNT,
    IDC_B_FINDALLCUR,
    IDC_B_FINDALLOPEN,
    IDC_B_REPLACE,
    IDC_B_REPLACEALL,
    IDC_B_REPLACEALLOPEN,
    IDC_B_FINDINFILES,
    IDC_B_REPLACEINFILES,
    IDC_B_MARKALL,
    IDC_B_CLEARMARKS,
    IDC_B_COPYMARKED,
    IDC_B_CLOSE,
};

constexpr std::size_t kHistoryMax = 30;
constexpr int kClientW = 560;

void push_history(std::vector<std::wstring>& h, const std::wstring& s) {
    if (s.empty()) return;
    h.erase(std::remove(h.begin(), h.end(), s), h.end());
    h.insert(h.begin(), s);
    if (h.size() > kHistoryMax) h.resize(kHistoryMax);
}

struct ActionButton {
    int id;
    FindAction action;
};
constexpr ActionButton kActionButtons[] = {
    {IDC_B_FINDNEXT, FindAction::FindNext},
    {IDC_B_COUNT, FindAction::Count},
    {IDC_B_FINDALLCUR, FindAction::FindAllCurrent},
    {IDC_B_FINDALLOPEN, FindAction::FindAllOpenDocs},
    {IDC_B_REPLACE, FindAction::Replace},
    {IDC_B_REPLACEALL, FindAction::ReplaceAll},
    {IDC_B_REPLACEALLOPEN, FindAction::ReplaceAllOpenDocs},
    {IDC_B_FINDINFILES, FindAction::FindInFiles},
    {IDC_B_REPLACEINFILES, FindAction::ReplaceInFiles},
    {IDC_B_MARKALL, FindAction::MarkAll},
    {IDC_B_CLEARMARKS, FindAction::ClearMarks},
    {IDC_B_COPYMARKED, FindAction::CopyMarked},
};

constexpr int kVariableIds[] = {
    IDC_REPL_LABEL, IDC_REPL_COMBO, IDC_FILT_LABEL, IDC_FILT_COMBO, IDC_DIR_LABEL, IDC_DIR_COMBO, IDC_DIR_BROWSE,
    IDC_BACKWARD, IDC_WHOLE, IDC_CASE, IDC_WRAP, IDC_INSEL, IDC_BOOKMARK, IDC_PURGE, IDC_FOLLOW, IDC_RECURSE,
    IDC_HIDDEN, IDC_B_FINDNEXT, IDC_B_COUNT, IDC_B_FINDALLCUR, IDC_B_FINDALLOPEN, IDC_B_REPLACE, IDC_B_REPLACEALL,
    IDC_B_REPLACEALLOPEN, IDC_B_FINDINFILES, IDC_B_REPLACEINFILES, IDC_B_MARKALL, IDC_B_CLEARMARKS, IDC_B_COPYMARKED,
};

}  // namespace

struct FindReplaceDialog::Impl : detail::DialogBase {
    FindReplaceDialog* self = nullptr;
    FindTab cur = FindTab::Find;
    FindOptions opts;
    std::wstring find_text, repl_text, filters, directory;
    std::vector<std::wstring> h_find, h_repl, h_filt, h_dir;
    std::wstring status_text;
    StatusKind status_kind = StatusKind::Info;
    bool created = false;
    bool layered = false;

    // ---- public-facing operations -----------------------------------------------------------
    bool create(HWND owner) {
        if (hwnd_ && ::IsWindow(hwnd_)) return true;
        hwnd_ = nullptr;  // destroyed together with a previous owner
        created = create_modeless(owner, L"尋找");
        return created;
    }
    void set_dark(bool d) {
        set_dark_flag(d);
        if (hwnd_) apply_theme();
    }

    HWND on_init() override {
        set_client_size(kClientW, 300);
        const int tab_h = 26;
        HWND tab = add(WC_TABCONTROLW, L"", WS_TABSTOP | WS_CLIPSIBLINGS | TCS_OWNERDRAWFIXED | TCS_FIXEDWIDTH, 6, 6,
                       548, tab_h, IDC_TAB);
        const wchar_t* names[] = {L"尋找", L"取代", L"在檔案中尋找", L"標記"};
        for (int i = 0; i < 4; ++i) {
            TCITEMW ti{};
            ti.mask = TCIF_TEXT;
            ti.pszText = const_cast<wchar_t*>(names[i]);
            ::SendMessageW(tab, TCM_INSERTITEMW, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(&ti));
        }
        ::SendMessageW(tab, TCM_SETITEMSIZE, 0, MAKELPARAM(S(112), S(24)));

        label(L"尋找目標(&N):", 10, 42, 80, 18, IDC_FIND_LABEL);
        combo(IDC_FIND_COMBO, 92, 38, 318);
        label(L"取代為(&P):", 10, 70, 80, 18, IDC_REPL_LABEL);
        combo(IDC_REPL_COMBO, 92, 66, 318);
        label(L"篩選條件(&T):", 10, 98, 80, 18, IDC_FILT_LABEL);
        combo(IDC_FILT_COMBO, 92, 94, 318);
        label(L"目錄(&D):", 10, 126, 80, 18, IDC_DIR_LABEL);
        combo(IDC_DIR_COMBO, 92, 122, 282);
        push(IDC_DIR_BROWSE, L"…", 378, 121, 32, 24);

        check(IDC_BACKWARD, L"反向搜尋(&B)", 10, 72, 170);
        check(IDC_WHOLE, L"全字拼寫須符合(&W)", 10, 94, 170);
        check(IDC_CASE, L"大小寫須相符(&C)", 10, 116, 170);
        check(IDC_WRAP, L"循環搜尋(&R)", 10, 138, 170);
        check(IDC_INSEL, L"選取範圍內(&I)", 10, 160, 170);
        check(IDC_BOOKMARK, L"標記行 (書籤)(&M)", 10, 160, 170);
        check(IDC_PURGE, L"清除之前的標記(&K)", 10, 160, 170);
        check(IDC_FOLLOW, L"跟隨目前文件(&O)", 10, 160, 170);
        check(IDC_RECURSE, L"包含子資料夾(&U)", 10, 160, 170);
        check(IDC_HIDDEN, L"包含隱藏資料夾(&H)", 10, 160, 170);

        group(L"搜尋模式", 190, 64, 220, 112, IDC_MODE_GROUP);
        radio(IDC_MODE_NORMAL, L"一般(&G)", 200, 84, 204, 18, WS_GROUP | WS_TABSTOP);
        radio(IDC_MODE_EXT, L"延伸 (\\n, \\r, \\t, \\0, \\x...)(&X)", 200, 106, 204);
        radio(IDC_MODE_REGEX, L"正規表示式(&E)", 200, 128, 204);
        check(IDC_DOTNL, L". 符合換行(&.)", 218, 150, 150, 18, WS_GROUP);

        group(L"透明度", 6, 190, 548, 50, IDC_TRANS_GROUP);
        check(IDC_TRANS_CHECK, L"失去焦點時透明(&Z)", 16, 210, 170);
        HWND sl = add(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, 196, 206, 348, 28, IDC_TRANS_SLIDER);
        ::SendMessageW(sl, TBM_SETRANGE, TRUE, MAKELPARAM(30, 255));

        label(L"", 10, 250, 540, 18, IDC_STATUS, SS_NOPREFIX);

        push(IDC_B_FINDNEXT, L"找下一個(&F)", 420, 38, 130);
        push(IDC_B_COUNT, L"計數(&O)", 420, 38, 130);
        push(IDC_B_FINDALLCUR, L"在目前文件中尋找全部(&L)", 420, 38, 130, 40, BS_MULTILINE);
        push(IDC_B_FINDALLOPEN, L"在所有已開啟的文件中尋找全部(&V)", 420, 38, 130, 40, BS_MULTILINE);
        push(IDC_B_REPLACE, L"取代(&S)", 420, 38, 130);
        push(IDC_B_REPLACEALL, L"全部取代(&A)", 420, 38, 130);
        push(IDC_B_REPLACEALLOPEN, L"取代所有已開啟文件(&U)", 420, 38, 130, 40, BS_MULTILINE);
        push(IDC_B_FINDINFILES, L"全部尋找(&I)", 420, 38, 130);
        push(IDC_B_REPLACEINFILES, L"在檔案中取代(&R)", 420, 38, 130);
        push(IDC_B_MARKALL, L"全部標記(&A)", 420, 38, 130);
        push(IDC_B_CLEARMARKS, L"清除所有標記(&S)", 420, 38, 130);
        push(IDC_B_COPYMARKED, L"複製標記的文字(&Y)", 420, 38, 130);
        push(IDC_B_CLOSE, L"關閉", 420, 38, 130);

        push_state();
        layout();
        return item(IDC_FIND_COMBO);
    }

    // ---- state <-> controls -----------------------------------------------------------------
    void refill(int id, const std::vector<std::wstring>& h) {
        HWND c = item(id);
        const std::wstring keep = detail::window_text(c);
        ::SendMessageW(c, CB_RESETCONTENT, 0, 0);
        for (const auto& s : h) ::SendMessageW(c, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(s.c_str()));
        ::SetWindowTextW(c, keep.c_str());
    }

    void push_state() {
        ::SetWindowTextW(item(IDC_FIND_COMBO), find_text.c_str());
        ::SetWindowTextW(item(IDC_REPL_COMBO), repl_text.c_str());
        ::SetWindowTextW(item(IDC_FILT_COMBO), filters.c_str());
        ::SetWindowTextW(item(IDC_DIR_COMBO), directory.c_str());
        refill(IDC_FIND_COMBO, h_find);
        refill(IDC_REPL_COMBO, h_repl);
        refill(IDC_FILT_COMBO, h_filt);
        refill(IDC_DIR_COMBO, h_dir);
        set_checked(IDC_BACKWARD, opts.backward);
        set_checked(IDC_WHOLE, opts.whole_word);
        set_checked(IDC_CASE, opts.match_case);
        set_checked(IDC_WRAP, opts.wrap);
        set_checked(IDC_INSEL, opts.in_selection);
        set_checked(IDC_BOOKMARK, opts.bookmark_line);
        set_checked(IDC_PURGE, opts.purge_first);
        set_checked(IDC_FOLLOW, opts.follow_current_doc);
        set_checked(IDC_RECURSE, opts.recursive);
        set_checked(IDC_HIDDEN, opts.include_hidden);
        set_checked(IDC_MODE_NORMAL, opts.mode == SearchMode::Normal);
        set_checked(IDC_MODE_EXT, opts.mode == SearchMode::Extended);
        set_checked(IDC_MODE_REGEX, opts.mode == SearchMode::Regex);
        set_checked(IDC_DOTNL, opts.dot_matches_newline);
        set_checked(IDC_TRANS_CHECK, opts.transparent_on_blur);
        ::SendDlgItemMessageW(hwnd_, IDC_TRANS_SLIDER, TBM_SETPOS, TRUE, opts.transparency);
        update_enables();
        show_status();
    }

    void pull_state() {
        if (!hwnd_) return;
        find_text = text_of(IDC_FIND_COMBO);
        repl_text = text_of(IDC_REPL_COMBO);
        filters = text_of(IDC_FILT_COMBO);
        directory = text_of(IDC_DIR_COMBO);
        opts.backward = checked(IDC_BACKWARD);
        opts.whole_word = checked(IDC_WHOLE);
        opts.match_case = checked(IDC_CASE);
        opts.wrap = checked(IDC_WRAP);
        opts.in_selection = checked(IDC_INSEL);
        opts.bookmark_line = checked(IDC_BOOKMARK);
        opts.purge_first = checked(IDC_PURGE);
        opts.follow_current_doc = checked(IDC_FOLLOW);
        opts.recursive = checked(IDC_RECURSE);
        opts.include_hidden = checked(IDC_HIDDEN);
        opts.mode = checked(IDC_MODE_REGEX) ? SearchMode::Regex
                    : checked(IDC_MODE_EXT)  ? SearchMode::Extended
                                             : SearchMode::Normal;
        opts.dot_matches_newline = checked(IDC_DOTNL);
        opts.transparent_on_blur = checked(IDC_TRANS_CHECK);
        opts.transparency = static_cast<int>(::SendDlgItemMessageW(hwnd_, IDC_TRANS_SLIDER, TBM_GETPOS, 0, 0));
    }

    void update_enables() {
        enable(IDC_DOTNL, checked(IDC_MODE_REGEX));
        const bool follow = checked(IDC_FOLLOW);
        enable(IDC_DIR_COMBO, !follow);
        enable(IDC_DIR_BROWSE, !follow);
    }

    // ---- layout -----------------------------------------------------------------------------
    void layout() {
        for (int id : kVariableIds) show(id, false);
        const FindTab t = cur;
        const bool find = t == FindTab::Find, repl = t == FindTab::Replace, fif = t == FindTab::FindInFiles,
                   mark = t == FindTab::Mark;

        auto row = [&](int lbl, int cmb, int y) {
            place(item(lbl), 10, y + 4, 80, 18);
            place(item(cmb), 92, y, 318, 200);
            show(lbl, true);
            show(cmb, true);
        };
        row(IDC_FIND_LABEL, IDC_FIND_COMBO, 38);
        show(IDC_FIND_LABEL, true);
        show(IDC_FIND_COMBO, true);
        int y0 = 72;
        if (repl || fif) row(IDC_REPL_LABEL, IDC_REPL_COMBO, 66), y0 = 100;
        if (fif) {
            row(IDC_FILT_LABEL, IDC_FILT_COMBO, 94);
            row(IDC_DIR_LABEL, IDC_DIR_COMBO, 122);
            place(item(IDC_DIR_COMBO), 92, 122, 282, 200);
            place(item(IDC_DIR_BROWSE), 378, 121, 32, 24);
            show(IDC_DIR_BROWSE, true);
            y0 = 156;
        }

        std::vector<int> checks;
        if (find) checks = {IDC_BACKWARD, IDC_WHOLE, IDC_CASE, IDC_WRAP};
        if (repl) checks = {IDC_BACKWARD, IDC_WHOLE, IDC_CASE, IDC_WRAP, IDC_INSEL};
        if (fif) checks = {IDC_WHOLE, IDC_CASE, IDC_FOLLOW, IDC_RECURSE, IDC_HIDDEN};
        if (mark) checks = {IDC_BOOKMARK, IDC_PURGE, IDC_WHOLE, IDC_CASE, IDC_WRAP};
        int y = y0;
        for (int id : checks) {
            place(item(id), 10, y, 170, 18);
            show(id, true);
            y += 22;
        }
        const int checks_bottom = y;

        const int gy = y0 - 8;
        place(item(IDC_MODE_GROUP), 190, gy, 220, 112);
        place(item(IDC_MODE_NORMAL), 200, gy + 20, 204, 18);
        place(item(IDC_MODE_EXT), 200, gy + 42, 204, 18);
        place(item(IDC_MODE_REGEX), 200, gy + 64, 204, 18);
        place(item(IDC_DOTNL), 218, gy + 86, 186, 18);

        std::vector<int> buttons;
        if (find) buttons = {IDC_B_FINDNEXT, IDC_B_COUNT, IDC_B_FINDALLCUR, IDC_B_FINDALLOPEN, IDC_B_CLOSE};
        if (repl) buttons = {IDC_B_FINDNEXT, IDC_B_REPLACE, IDC_B_REPLACEALL, IDC_B_REPLACEALLOPEN, IDC_B_CLOSE};
        if (fif) buttons = {IDC_B_FINDINFILES, IDC_B_REPLACEINFILES, IDC_B_CLOSE};
        if (mark) buttons = {IDC_B_MARKALL, IDC_B_CLEARMARKS, IDC_B_COPYMARKED, IDC_B_CLOSE};
        int by = 38;
        for (int id : buttons) {
            const bool tall = id == IDC_B_FINDALLCUR || id == IDC_B_FINDALLOPEN || id == IDC_B_REPLACEALLOPEN;
            const int bh = tall ? 40 : 24;
            place(item(id), 420, by, 130, bh);
            show(id, true);
            by += bh + 6;
        }
        const int bottom = std::max({checks_bottom, gy + 112, by - 6}) + 10;
        place(item(IDC_TRANS_GROUP), 6, bottom, 548, 50);
        place(item(IDC_TRANS_CHECK), 16, bottom + 20, 170, 18);
        place(item(IDC_TRANS_SLIDER), 196, bottom + 16, 348, 28);
        place(item(IDC_STATUS), 10, bottom + 58, 540, 18);
        set_client_size(kClientW, bottom + 58 + 18 + 8);

        set_default_button(find || repl ? IDC_B_FINDNEXT : fif ? IDC_B_FINDINFILES : IDC_B_MARKALL);
        ::SetWindowTextW(hwnd_, find   ? L"尋找"
                                : repl ? L"取代"
                                : fif  ? L"在檔案中尋找"
                                       : L"標記");
        ::RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
    }

    void select_tab(FindTab t) {
        cur = t;
        if (!hwnd_) return;
        ::SendDlgItemMessageW(hwnd_, IDC_TAB, TCM_SETCURSEL, static_cast<WPARAM>(t), 0);
        update_enables();
        layout();
    }

    void show_status() {
        if (hwnd_) {
            ::SetWindowTextW(item(IDC_STATUS), status_text.c_str());
            ::InvalidateRect(item(IDC_STATUS), nullptr, TRUE);
        }
    }

    void apply_alpha(bool active) {
        if (!hwnd_) return;
        LONG_PTR ex = ::GetWindowLongPtrW(hwnd_, GWL_EXSTYLE);
        if (opts.transparent_on_blur && !active) {
            if (!(ex & WS_EX_LAYERED)) ::SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, ex | WS_EX_LAYERED);
            const int a = std::clamp(opts.transparency, 30, 255);
            ::SetLayeredWindowAttributes(hwnd_, 0, static_cast<BYTE>(a), LWA_ALPHA);
            layered = true;
        } else if (layered) {
            ::SetLayeredWindowAttributes(hwnd_, 0, 255, LWA_ALPHA);
            ::SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, ex & ~static_cast<LONG_PTR>(WS_EX_LAYERED));
            ::RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_FRAME);
            layered = false;
        }
    }

    // ---- requests ---------------------------------------------------------------------------
    FindRequest make_request(FindAction a) {
        pull_state();
        FindRequest r;
        r.action = a;
        r.find_what = find_text;
        r.replace_with = repl_text;
        r.backward = opts.backward;
        r.whole_word = opts.whole_word;
        r.match_case = opts.match_case;
        r.wrap = opts.wrap;
        r.mode = opts.mode;
        r.dot_matches_newline = opts.dot_matches_newline;
        r.in_selection = opts.in_selection;
        r.bookmark_line = opts.bookmark_line;
        r.purge_first = opts.purge_first;
        r.filters = filters;
        r.directory = directory;
        r.recursive = opts.recursive;
        r.include_hidden = opts.include_hidden;
        // Options of controls not shown on the current tab must not leak into the request.
        if (cur == FindTab::FindInFiles || cur == FindTab::Mark) {
            r.backward = false;
            r.in_selection = false;
        }
        if (cur == FindTab::Find || cur == FindTab::Mark) r.in_selection = false;
        if (cur != FindTab::Mark) {
            r.bookmark_line = false;
            r.purge_first = false;
        }
        if (cur == FindTab::FindInFiles) r.wrap = false;
        return r;
    }

    void emit(FindAction a) {
        FindRequest r = make_request(a);
        push_history(h_find, r.find_what);
        const bool uses_repl = a == FindAction::Replace || a == FindAction::ReplaceAll ||
                               a == FindAction::ReplaceAllOpenDocs || a == FindAction::ReplaceInFiles;
        if (uses_repl) push_history(h_repl, r.replace_with);
        if (a == FindAction::FindInFiles || a == FindAction::ReplaceInFiles) {
            push_history(h_filt, r.filters);
            push_history(h_dir, r.directory);
        }
        if (hwnd_) {
            refill(IDC_FIND_COMBO, h_find);
            refill(IDC_REPL_COMBO, h_repl);
            refill(IDC_FILT_COMBO, h_filt);
            refill(IDC_DIR_COMBO, h_dir);
        }
        if (self->callback_) self->callback_(r);
    }

    void browse() {
        const HRESULT co = ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        IFileOpenDialog* dlg = nullptr;
        if (SUCCEEDED(::CoCreateInstance(__uuidof(FileOpenDialog), nullptr, CLSCTX_INPROC_SERVER,
                                         __uuidof(IFileOpenDialog), reinterpret_cast<void**>(&dlg))) &&
            dlg) {
            DWORD fo = 0;
            dlg->GetOptions(&fo);
            dlg->SetOptions(fo | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
            if (SUCCEEDED(dlg->Show(hwnd_))) {
                IShellItem* si = nullptr;
                if (SUCCEEDED(dlg->GetResult(&si)) && si) {
                    PWSTR p = nullptr;
                    if (SUCCEEDED(si->GetDisplayName(SIGDN_FILESYSPATH, &p)) && p) {
                        ::SetWindowTextW(item(IDC_DIR_COMBO), p);
                        ::CoTaskMemFree(p);
                    }
                    si->Release();
                }
            }
            dlg->Release();
        }
        if (SUCCEEDED(co)) ::CoUninitialize();
    }

    // ---- DialogBase hooks -------------------------------------------------------------------
    bool on_command(int id, int code, HWND) override {
        if (id == IDC_B_CLOSE && code == BN_CLICKED) {
            ::ShowWindow(hwnd_, SW_HIDE);
            return true;
        }
        for (const auto& b : kActionButtons) {
            if (b.id == id && code == BN_CLICKED) {
                emit(b.action);
                return true;
            }
        }
        if (id == IDC_DIR_BROWSE && code == BN_CLICKED) {
            browse();
            return true;
        }
        if (code == BN_CLICKED &&
            (id == IDC_MODE_NORMAL || id == IDC_MODE_EXT || id == IDC_MODE_REGEX || id == IDC_FOLLOW)) {
            update_enables();
            return true;
        }
        return false;
    }

    bool on_notify(NMHDR* nm, LRESULT&) override {
        if (nm->idFrom == IDC_TAB && nm->code == TCN_SELCHANGE) {
            const int s = static_cast<int>(::SendMessageW(nm->hwndFrom, TCM_GETCURSEL, 0, 0));
            if (s >= 0 && s < 4) {
                pull_state();
                select_tab(static_cast<FindTab>(s));
            }
            return true;
        }
        return false;
    }

    bool on_message(UINT msg, WPARAM wp, LPARAM lp, LRESULT& res) override {
        switch (msg) {
        case WM_ACTIVATE:
            pull_state();
            apply_alpha(LOWORD(wp) != WA_INACTIVE);
            return false;
        case WM_SHOWWINDOW:
            if (!wp) apply_alpha(true);
            return false;
        case WM_DRAWITEM: {
            const auto* d = reinterpret_cast<const DRAWITEMSTRUCT*>(lp);
            if (d->CtlType != ODT_TAB) return false;
            const bool sel = (d->itemState & ODS_SELECTED) != 0;
            COLORREF bg = dark() ? (sel ? RGB(60, 60, 60) : RGB(36, 36, 36))
                                 : (sel ? ::GetSysColor(COLOR_WINDOW) : ::GetSysColor(COLOR_BTNFACE));
            detail::GdiBrush br;
            br.set(bg);
            ::FillRect(d->hDC, &d->rcItem, br.get());
            wchar_t buf[64]{};
            TCITEMW ti{};
            ti.mask = TCIF_TEXT;
            ti.pszText = buf;
            ti.cchTextMax = 63;
            ::SendMessageW(d->hwndItem, TCM_GETITEMW, d->itemID, reinterpret_cast<LPARAM>(&ti));
            HGDIOBJ old = ::SelectObject(d->hDC, font());
            ::SetBkMode(d->hDC, TRANSPARENT);
            ::SetTextColor(d->hDC, text_color());
            RECT rc = d->rcItem;
            ::DrawTextW(d->hDC, buf, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            ::SelectObject(d->hDC, old);
            res = TRUE;
            return true;
        }
        case WM_CTLCOLORSTATIC:
            if (reinterpret_cast<HWND>(lp) == item(IDC_STATUS)) {
                COLORREF c;
                switch (status_kind) {
                case StatusKind::Success: c = dark() ? RGB(110, 210, 130) : RGB(0, 128, 0); break;
                case StatusKind::NotFound: c = dark() ? RGB(255, 110, 110) : RGB(200, 0, 0); break;
                default: c = dark() ? RGB(120, 170, 255) : RGB(0, 0, 200); break;
                }
                HDC dc = reinterpret_cast<HDC>(wp);
                ::SetTextColor(dc, c);
                ::SetBkColor(dc, bg_color());
                res = reinterpret_cast<LRESULT>(dark() ? bg_brush() : ::GetSysColorBrush(COLOR_BTNFACE));
                return true;
            }
            return false;
        default:
            return false;
        }
    }

    void on_dpi_changed() override {
        if (hwnd_) ::SendMessageW(item(IDC_TAB), TCM_SETITEMSIZE, 0, MAKELPARAM(S(112), S(24)));
    }

    void on_theme_changed() override {
        if (hwnd_) ::InvalidateRect(item(IDC_TAB), nullptr, TRUE);
    }
};

// ---- FindReplaceDialog ------------------------------------------------------------------------

FindReplaceDialog::FindReplaceDialog() : impl_(new Impl) { impl_->self = this; }

FindReplaceDialog::~FindReplaceDialog() {
    if (hwnd_ && ::IsWindow(hwnd_)) ::DestroyWindow(hwnd_);
    delete impl_;
}

bool FindReplaceDialog::create(HWND owner) {
    if (hwnd_ && ::IsWindow(hwnd_)) return true;
    if (!impl_->create(owner)) return false;
    hwnd_ = impl_->hwnd();
    return hwnd_ != nullptr;
}

void FindReplaceDialog::show(FindTab tab, const std::wstring& initial_find_text) {
    if (!hwnd_ && !create(nullptr)) return;
    if (!initial_find_text.empty()) impl_->find_text = initial_find_text;
    if (!initial_find_text.empty()) ::SetWindowTextW(::GetDlgItem(hwnd_, IDC_FIND_COMBO), initial_find_text.c_str());
    impl_->select_tab(tab);
    ::ShowWindow(hwnd_, SW_SHOW);
    ::SetForegroundWindow(hwnd_);
    HWND c = ::GetDlgItem(hwnd_, IDC_FIND_COMBO);
    ::SetFocus(c);
    ::SendMessageW(c, CB_SETEDITSEL, 0, MAKELPARAM(0, -1));
}

void FindReplaceDialog::hide() {
    if (hwnd_) ::ShowWindow(hwnd_, SW_HIDE);
}
bool FindReplaceDialog::is_visible() const noexcept { return hwnd_ && ::IsWindowVisible(hwnd_); }
FindTab FindReplaceDialog::current_tab() const noexcept { return impl_->cur; }

bool FindReplaceDialog::pre_translate(MSG* msg) {
    if (!hwnd_ || !::IsWindow(hwnd_) || !msg) return false;
    const bool inside = msg->hwnd == hwnd_ || ::IsChild(hwnd_, msg->hwnd);
    if (msg->message == WM_KEYDOWN) {
        const bool shift = (::GetKeyState(VK_SHIFT) & 0x8000) != 0;
        const bool ctrl = (::GetKeyState(VK_CONTROL) & 0x8000) != 0;
        if (msg->wParam == VK_F3 && !ctrl) {
            impl_->pull_state();
            if (impl_->find_text.empty()) {
                show(FindTab::Find);
                return true;
            }
            FindRequest r = impl_->make_request(FindAction::FindNext);
            if (impl_->cur == FindTab::FindInFiles || impl_->cur == FindTab::Mark) r.wrap = impl_->opts.wrap;
            if (shift) r.backward = !r.backward;
            if (callback_) callback_(r);
            return true;
        }
        if (inside && ctrl && msg->wParam == VK_TAB) {
            const int n = (static_cast<int>(impl_->cur) + (shift ? 3 : 1)) % 4;
            impl_->pull_state();
            impl_->select_tab(static_cast<FindTab>(n));
            return true;
        }
    }
    if (inside && ::IsWindowVisible(hwnd_)) return ::IsDialogMessageW(hwnd_, msg) != 0;
    return false;
}

void FindReplaceDialog::set_status(const std::wstring& text, StatusKind kind) {
    impl_->status_text = text;
    impl_->status_kind = kind;
    impl_->show_status();
}

void FindReplaceDialog::set_dark(bool dark) {
    impl_->set_dark(dark);
}

void FindReplaceDialog::set_dpi_changed() {
    if (!hwnd_) return;
    const UINT d = detail::dpi_for(hwnd_);
    ::SendMessageW(hwnd_, WM_DPICHANGED, MAKEWPARAM(d, d), 0);
}

void FindReplaceDialog::set_directory(const std::wstring& dir) {
    impl_->directory = dir;
    if (hwnd_) ::SetWindowTextW(::GetDlgItem(hwnd_, IDC_DIR_COMBO), dir.c_str());
}
std::wstring FindReplaceDialog::directory() const {
    impl_->pull_state();
    return impl_->directory;
}
void FindReplaceDialog::set_filters(const std::wstring& f) {
    impl_->filters = f;
    if (hwnd_) ::SetWindowTextW(::GetDlgItem(hwnd_, IDC_FILT_COMBO), f.c_str());
}
std::wstring FindReplaceDialog::filters() const {
    impl_->pull_state();
    return impl_->filters;
}
void FindReplaceDialog::set_find_text(const std::wstring& t) {
    impl_->find_text = t;
    if (hwnd_) ::SetWindowTextW(::GetDlgItem(hwnd_, IDC_FIND_COMBO), t.c_str());
}
std::wstring FindReplaceDialog::find_text() const {
    impl_->pull_state();
    return impl_->find_text;
}
void FindReplaceDialog::set_replace_text(const std::wstring& t) {
    impl_->repl_text = t;
    if (hwnd_) ::SetWindowTextW(::GetDlgItem(hwnd_, IDC_REPL_COMBO), t.c_str());
}
std::wstring FindReplaceDialog::replace_text() const {
    impl_->pull_state();
    return impl_->repl_text;
}

void FindReplaceDialog::set_options(const FindOptions& o) {
    impl_->opts = o;
    impl_->opts.transparency = std::clamp(o.transparency, 30, 255);
    if (hwnd_) impl_->push_state();
}
FindOptions FindReplaceDialog::options() const {
    impl_->pull_state();
    return impl_->opts;
}

#define NOTEDIT_HIST_ACCESSORS(name, member, combo_id)                                  \
    void FindReplaceDialog::set_##name##_history(std::vector<std::wstring> h) {          \
        if (h.size() > kHistoryMax) h.resize(kHistoryMax);                               \
        impl_->member = std::move(h);                                                    \
        if (hwnd_) impl_->refill(combo_id, impl_->member);                               \
    }                                                                                    \
    std::vector<std::wstring> FindReplaceDialog::name##_history() const { return impl_->member; }

NOTEDIT_HIST_ACCESSORS(find, h_find, IDC_FIND_COMBO)
NOTEDIT_HIST_ACCESSORS(replace, h_repl, IDC_REPL_COMBO)
NOTEDIT_HIST_ACCESSORS(filter, h_filt, IDC_FILT_COMBO)
NOTEDIT_HIST_ACCESSORS(directory, h_dir, IDC_DIR_COMBO)
#undef NOTEDIT_HIST_ACCESSORS

}  // namespace notedit::win32::dialogs

#endif
