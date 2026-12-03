// Windows dialog (Notepad++ "視窗…"): report list of open documents with sortable
// columns and multi-select; 啟動 / 儲存 / 關閉視窗 / 排序分頁 / 確定 go to host callbacks.
#ifdef _WIN32

#include <windows.h>
#include <commctrl.h>

#include <algorithm>
#include <array>

#include "notedit/win32_dialogs.hpp"
#include "win32_dialogs_base.hpp"

namespace notedit::win32::dialogs {

namespace {

enum Ids : int {
    IDC_LIST = 100,
    IDC_ACTIVATE,
    IDC_SAVE,
    IDC_CLOSEWIN,
    IDC_SORTTABS,
};

constexpr int kClientW = 660;
constexpr int kClientH = 380;
constexpr int kListW = 520;
constexpr int kBtnX = kListW + 22;
constexpr int kBtnW = kClientW - kBtnX - 12;

std::wstring format_size(std::uint64_t n) {
    std::wstring d = std::to_wstring(n);
    for (std::ptrdiff_t i = static_cast<std::ptrdiff_t>(d.size()) - 3; i > 0; i -= 3)
        d.insert(static_cast<std::size_t>(i), 1, L',');
    return d;
}

int cmp_text(const std::wstring& a, const std::wstring& b) {
    const int r = ::CompareStringOrdinal(a.c_str(), static_cast<int>(a.size()), b.c_str(), static_cast<int>(b.size()),
                                         TRUE);
    return r - CSTR_EQUAL;
}

class WindowsDlg final : public detail::DialogBase {
public:
    explicit WindowsDlg(const WindowsDialogHost& h) : host_(h) {}
    void run(HWND owner, bool dark) {
        set_dark_flag(dark);
        run_modal(owner, L"視窗");
    }

private:
    const WindowsDialogHost& host_;
    std::vector<WindowEntry> rows_;  // in displayed order
    int sort_col_ = -1;
    bool sort_asc_ = true;
    HWND list_ = nullptr;

    HWND on_init() override {
        INITCOMMONCONTROLSEX icc{static_cast<DWORD>(sizeof(INITCOMMONCONTROLSEX)), ICC_LISTVIEW_CLASSES};
        ::InitCommonControlsEx(&icc);
        set_client_size(kClientW, kClientH);

        list_ = add(WC_LISTVIEWW, L"",
                    LVS_REPORT | LVS_SHOWSELALWAYS | WS_TABSTOP | WS_GROUP, 12, 12, kListW, kClientH - 24, IDC_LIST,
                    WS_EX_CLIENTEDGE);
        ::SendMessageW(list_, LVM_SETEXTENDEDLISTVIEWSTYLE, 0,
                       LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_HEADERDRAGDROP);
        const std::array<std::pair<const wchar_t*, int>, 4> cols = {{
            {L"名稱", 140},
            {L"路徑", 196},
            {L"類型", 114},
            {L"大小", 66},
        }};
        for (std::size_t i = 0; i < cols.size(); ++i) {
            LVCOLUMNW c{};
            c.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
            c.fmt = i == 3 ? LVCFMT_RIGHT : LVCFMT_LEFT;
            c.cx = S(cols[i].second);
            c.pszText = const_cast<wchar_t*>(cols[i].first);
            ::SendMessageW(list_, LVM_INSERTCOLUMNW, i, reinterpret_cast<LPARAM>(&c));
        }

        int y = 12;
        push(IDC_ACTIVATE, L"啟動(&A)", kBtnX, y, kBtnW, 28);
        y += 36;
        push(IDC_SAVE, L"儲存(&S)", kBtnX, y, kBtnW, 28);
        y += 36;
        push(IDC_CLOSEWIN, L"關閉視窗(&C)", kBtnX, y, kBtnW, 28);
        y += 36;
        push(IDC_SORTTABS, L"排序分頁(&T)", kBtnX, y, kBtnW, 28);
        push(IDOK, L"確定", kBtnX, kClientH - 40, kBtnW, 28);
        set_default_button(IDOK);

        refresh({});
        update_buttons();
        return list_;
    }

    void on_theme_changed() override {
        if (HWND hdr = reinterpret_cast<HWND>(::SendMessageW(list_, LVM_GETHEADER, 0, 0)))
            detail::set_window_theme(hdr, dark() ? L"DarkMode_ItemsView" : nullptr);
        ::RemoveWindowSubclass(list_, &WindowsDlg::list_proc, 1);
        if (dark()) ::SetWindowSubclass(list_, &WindowsDlg::list_proc, 1, reinterpret_cast<DWORD_PTR>(this));
    }

    // Dark mode: the header's NM_CUSTOMDRAW goes to the list view, so recolour header text there.
    static LRESULT CALLBACK list_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR ref) {
        auto* self = reinterpret_cast<WindowsDlg*>(ref);
        if (msg == WM_NOTIFY) {
            auto* nm = reinterpret_cast<NMHDR*>(lp);
            if (nm->code == NM_CUSTOMDRAW &&
                nm->hwndFrom == reinterpret_cast<HWND>(::SendMessageW(h, LVM_GETHEADER, 0, 0))) {
                auto* cd = reinterpret_cast<NMCUSTOMDRAW*>(lp);
                if (cd->dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
                if (cd->dwDrawStage == CDDS_ITEMPREPAINT) {
                    ::SetTextColor(cd->hdc, self->text_color());
                    return CDRF_DODEFAULT;
                }
            }
        } else if (msg == WM_NCDESTROY) {
            ::RemoveWindowSubclass(h, &WindowsDlg::list_proc, 1);
        }
        return ::DefSubclassProc(h, msg, wp, lp);
    }

    void on_dpi_changed() override {
        // column widths keep their proportions
        const std::array<int, 4> w = {140, 196, 114, 66};
        for (std::size_t i = 0; i < w.size(); ++i) ::SendMessageW(list_, LVM_SETCOLUMNWIDTH, i, S(w[i]));
    }

    // ----- list ----------------------------------------------------------------
    std::vector<std::uintptr_t> selected_ids() const {
        std::vector<std::uintptr_t> ids;
        int i = -1;
        while ((i = static_cast<int>(::SendMessageW(list_, LVM_GETNEXTITEM, static_cast<WPARAM>(i), LVNI_SELECTED))) >= 0)
            if (static_cast<std::size_t>(i) < rows_.size()) ids.push_back(rows_[static_cast<std::size_t>(i)].id);
        return ids;
    }

    void set_item_state(int i, UINT state, UINT mask) {
        LVITEMW it{};
        it.stateMask = mask;
        it.state = state;
        ::SendMessageW(list_, LVM_SETITEMSTATE, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(&it));
    }

    void select_only(int i) {
        set_item_state(-1, 0, LVIS_SELECTED | LVIS_FOCUSED);
        set_item_state(i, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        ::SendMessageW(list_, LVM_ENSUREVISIBLE, static_cast<WPARAM>(i), FALSE);
    }

    void sort_rows() {
        if (sort_col_ < 0) return;
        const int col = sort_col_;
        const bool asc = sort_asc_;
        std::stable_sort(rows_.begin(), rows_.end(), [col, asc](const WindowEntry& a, const WindowEntry& b) {
            int r = 0;
            switch (col) {
            case 0: r = cmp_text(a.name, b.name); break;
            case 1: r = cmp_text(a.path, b.path); break;
            case 2: r = cmp_text(a.type, b.type); break;
            default: r = a.size < b.size ? -1 : (a.size > b.size ? 1 : 0); break;
            }
            return asc ? r < 0 : r > 0;
        });
    }

    void update_sort_arrows() {
        HWND hdr = reinterpret_cast<HWND>(::SendMessageW(list_, LVM_GETHEADER, 0, 0));
        if (!hdr) return;
        for (int i = 0; i < 4; ++i) {
            HDITEMW hi{};
            hi.mask = HDI_FORMAT;
            ::SendMessageW(hdr, HDM_GETITEMW, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(&hi));
            hi.fmt &= ~(HDF_SORTUP | HDF_SORTDOWN);
            if (i == sort_col_) hi.fmt |= sort_asc_ ? HDF_SORTUP : HDF_SORTDOWN;
            ::SendMessageW(hdr, HDM_SETITEMW, static_cast<WPARAM>(i), reinterpret_cast<LPARAM>(&hi));
        }
    }

    void populate(const std::vector<std::uintptr_t>& keep_selected) {
        ::SendMessageW(list_, WM_SETREDRAW, FALSE, 0);
        ::SendMessageW(list_, LVM_DELETEALLITEMS, 0, 0);
        for (std::size_t r = 0; r < rows_.size(); ++r) {
            const auto& e = rows_[r];
            const std::wstring name = e.modified ? e.name + L" *" : e.name;
            LVITEMW it{};
            it.mask = LVIF_TEXT;
            it.iItem = static_cast<int>(r);
            it.pszText = const_cast<wchar_t*>(name.c_str());
            const int idx = static_cast<int>(::SendMessageW(list_, LVM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&it)));
            const std::wstring size = format_size(e.size);
            const std::array<const std::wstring*, 3> sub = {&e.path, &e.type, &size};
            for (int c = 0; c < 3; ++c) {
                LVITEMW s{};
                s.iSubItem = c + 1;
                s.pszText = const_cast<wchar_t*>(sub[static_cast<std::size_t>(c)]->c_str());
                ::SendMessageW(list_, LVM_SETITEMTEXTW, static_cast<WPARAM>(idx), reinterpret_cast<LPARAM>(&s));
            }
            if (std::find(keep_selected.begin(), keep_selected.end(), e.id) != keep_selected.end())
                set_item_state(idx, LVIS_SELECTED, LVIS_SELECTED);
        }
        ::SendMessageW(list_, WM_SETREDRAW, TRUE, 0);
        ::InvalidateRect(list_, nullptr, TRUE);
        update_sort_arrows();
    }

    void refresh(const std::vector<std::uintptr_t>& keep_selected) {
        rows_ = host_.list_documents ? host_.list_documents() : std::vector<WindowEntry>{};
        sort_rows();
        populate(keep_selected);
        if (::SendMessageW(list_, LVM_GETSELECTEDCOUNT, 0, 0) == 0 && !rows_.empty()) {
            // Like Notepad++: fall back to the active document's row (else the first row).
            const auto it = std::find_if(rows_.begin(), rows_.end(), [](const WindowEntry& e) { return e.is_active; });
            select_only(it == rows_.end() ? 0 : static_cast<int>(it - rows_.begin()));
        }
        update_buttons();
    }

    void update_buttons() {
        const auto n = ::SendMessageW(list_, LVM_GETSELECTEDCOUNT, 0, 0);
        enable(IDC_ACTIVATE, n == 1 && static_cast<bool>(host_.activate));
        enable(IDC_SAVE, n >= 1 && static_cast<bool>(host_.save));
        enable(IDC_CLOSEWIN, n >= 1 && static_cast<bool>(host_.close));
        enable(IDC_SORTTABS, !rows_.empty() && static_cast<bool>(host_.sort_tabs));
    }

    // ----- actions -------------------------------------------------------------
    void activate_and_close() {
        const auto ids = selected_ids();
        if (ids.size() != 1 || !host_.activate) return;
        end(IDOK);
        host_.activate(ids.front());
    }

    void sort_tabs_menu() {
        HMENU m = ::CreatePopupMenu();
        if (!m) return;
        const std::array<const wchar_t*, 8> items = {
            L"依名稱遞增排序(&N)", L"依名稱遞減排序", L"依路徑遞增排序(&P)", L"依路徑遞減排序",
            L"依類型遞增排序(&T)", L"依類型遞減排序", L"依大小遞增排序(&S)", L"依大小遞減排序",
        };
        for (std::size_t i = 0; i < items.size(); ++i) {
            if (i > 0 && i % 2 == 0) ::AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
            ::AppendMenuW(m, MF_STRING, i + 1, items[i]);
        }
        RECT rc{};
        ::GetWindowRect(item(IDC_SORTTABS), &rc);
        const int cmd = static_cast<int>(::TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN | TPM_NONOTIFY,
                                                         rc.left, rc.bottom, 0, hwnd_, nullptr));
        ::DestroyMenu(m);
        if (cmd <= 0) return;
        const int k = cmd - 1;
        const auto keep = selected_ids();
        host_.sort_tabs(static_cast<WindowsSortKey>(k / 2), k % 2 == 0);
        refresh(keep);
    }

    bool on_command(int id, int code, HWND) override {
        if (code != BN_CLICKED) return false;
        switch (id) {
        case IDC_ACTIVATE: activate_and_close(); return true;
        case IDC_SAVE: {
            const auto ids = selected_ids();
            if (!ids.empty() && host_.save) host_.save(ids);
            refresh(ids);
            return true;
        }
        case IDC_CLOSEWIN: {
            const auto ids = selected_ids();
            if (!ids.empty() && host_.close) host_.close(ids);
            refresh(ids);
            update_buttons();
            ::SetFocus(list_);
            return true;
        }
        case IDC_SORTTABS: sort_tabs_menu(); return true;
        default: return false;
        }
    }

    bool on_ok() override {
        // Like Notepad++: 確定 activates the single selected document.
        const auto ids = selected_ids();
        end(IDOK);
        if (ids.size() == 1 && host_.activate) host_.activate(ids.front());
        return true;
    }

    bool on_notify(NMHDR* nm, LRESULT& result) override {
        if (nm->hwndFrom != list_) return false;
        switch (nm->code) {
        case LVN_ITEMCHANGED: {
            const auto* v = reinterpret_cast<NMLISTVIEW*>(nm);
            if (v->uChanged & LVIF_STATE) update_buttons();
            return false;
        }
        case LVN_COLUMNCLICK: {
            const auto* v = reinterpret_cast<NMLISTVIEW*>(nm);
            if (v->iSubItem == sort_col_)
                sort_asc_ = !sort_asc_;
            else {
                sort_col_ = v->iSubItem;
                sort_asc_ = true;
            }
            const auto keep = selected_ids();
            sort_rows();
            populate(keep);
            update_buttons();
            result = 0;
            return true;
        }
        case NM_DBLCLK: {
            const auto* ia = reinterpret_cast<NMITEMACTIVATE*>(nm);
            if (ia->iItem >= 0) {
                select_only(ia->iItem);
                activate_and_close();
            }
            return true;
        }
        case LVN_KEYDOWN: {
            const auto* k = reinterpret_cast<NMLVKEYDOWN*>(nm);
            if (k->wVKey == VK_DELETE) {
                on_command(IDC_CLOSEWIN, BN_CLICKED, nullptr);
                return true;
            }
            if (k->wVKey == 'A' && (::GetKeyState(VK_CONTROL) & 0x8000)) {
                set_item_state(-1, LVIS_SELECTED, LVIS_SELECTED);
                return true;
            }
            return false;
        }
        default: return false;
        }
    }
};

}  // namespace

void show_windows_dialog(HWND owner, const WindowsDialogHost& host, bool dark) {
    WindowsDlg dlg(host);
    dlg.run(owner, dark);
}

}  // namespace notedit::win32::dialogs

#endif
