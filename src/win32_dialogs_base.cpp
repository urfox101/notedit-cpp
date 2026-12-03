#ifdef _WIN32

#include "win32_dialogs_base.hpp"

#include <dwmapi.h>

#include <algorithm>

namespace notedit::win32::dialogs::detail {

namespace {

template <typename Fn>
Fn load_proc(const wchar_t* dll, const char* name) {
    HMODULE m = ::GetModuleHandleW(dll);
    if (!m) m = ::LoadLibraryW(dll);
    if (!m) return nullptr;
    return reinterpret_cast<Fn>(reinterpret_cast<void*>(::GetProcAddress(m, name)));
}

}  // namespace

void GdiFont::create(int dpi, int points, int weight) {
    reset();
    h_ = ::CreateFontW(-MulDiv(points, dpi, 72), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS,
                       L"Microsoft JhengHei UI");
}

UINT dpi_for(HWND w) {
    using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
    using GetDpiForSystemFn = UINT(WINAPI*)();
    if (w) {
        static const auto fn = load_proc<GetDpiForWindowFn>(L"user32.dll", "GetDpiForWindow");
        if (fn) {
            const UINT d = fn(w);
            if (d) return d;
        }
    }
    static const auto sys = load_proc<GetDpiForSystemFn>(L"user32.dll", "GetDpiForSystem");
    if (sys) {
        const UINT d = sys();
        if (d) return d;
    }
    return 96;
}

void set_window_theme(HWND h, const wchar_t* sub_app) {
    using Fn = HRESULT(WINAPI*)(HWND, LPCWSTR, LPCWSTR);
    static const auto fn = load_proc<Fn>(L"uxtheme.dll", "SetWindowTheme");
    if (!fn || !h) return;
    if (sub_app && !*sub_app)
        fn(h, L"", L"");
    else
        fn(h, sub_app, nullptr);
}

void set_dark_titlebar(HWND h, bool dark) {
    const BOOL v = dark ? TRUE : FALSE;
    if (FAILED(::DwmSetWindowAttribute(h, 20, &v, sizeof(v)))) ::DwmSetWindowAttribute(h, 19, &v, sizeof(v));
}

std::wstring window_text(HWND h) {
    const int n = ::GetWindowTextLengthW(h);
    if (n <= 0) return {};
    std::wstring s(static_cast<std::size_t>(n) + 1, L'\0');
    const int got = ::GetWindowTextW(h, s.data(), n + 1);
    s.resize(static_cast<std::size_t>(std::max(got, 0)));
    return s;
}

std::wstring trim(const std::wstring& s) {
    const auto b = s.find_first_not_of(L" \t\r\n");
    if (b == std::wstring::npos) return {};
    const auto e = s.find_last_not_of(L" \t\r\n");
    return s.substr(b, e - b + 1);
}

// ---------------------------------------------------------------------------

bool DialogBase::on_command(int, int, HWND) { return false; }
bool DialogBase::on_notify(NMHDR*, LRESULT&) { return false; }
bool DialogBase::on_message(UINT, WPARAM, LPARAM, LRESULT&) { return false; }

void DialogBase::fill_palette() {
    if (dark_) {
        bg_.set(RGB(32, 32, 32));
        ctl_bg_.set(RGB(45, 45, 45));
    } else {
        bg_.reset();
        ctl_bg_.reset();
    }
}
COLORREF DialogBase::bg_color() const noexcept { return dark_ ? RGB(32, 32, 32) : ::GetSysColor(COLOR_BTNFACE); }
COLORREF DialogBase::text_color() const noexcept { return dark_ ? RGB(230, 230, 230) : ::GetSysColor(COLOR_WINDOWTEXT); }
COLORREF DialogBase::ctl_bg_color() const noexcept { return dark_ ? RGB(45, 45, 45) : ::GetSysColor(COLOR_WINDOW); }

namespace {
struct TemplateBuf {
    alignas(4) unsigned char bytes[32]{};
};
}  // namespace

INT_PTR DialogBase::run_modal(HWND owner, const wchar_t* title) {
    modal_ = true;
    owner_ = owner;
    pending_title_ = title;
    TemplateBuf tb;
    auto* t = reinterpret_cast<DLGTEMPLATE*>(tb.bytes);
    t->style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME | WS_VISIBLE;
    t->cx = 100;
    t->cy = 100;
    const INT_PTR r = ::DialogBoxIndirectParamW(::GetModuleHandleW(nullptr), t, owner, &DialogBase::dlg_proc,
                                                reinterpret_cast<LPARAM>(this));
    hwnd_ = nullptr;
    return r;
}

bool DialogBase::create_modeless(HWND owner, const wchar_t* title) {
    modal_ = false;
    owner_ = owner;
    pending_title_ = title;
    TemplateBuf tb;
    auto* t = reinterpret_cast<DLGTEMPLATE*>(tb.bytes);
    t->style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME;
    t->cx = 100;
    t->cy = 100;
    return ::CreateDialogIndirectParamW(::GetModuleHandleW(nullptr), t, owner, &DialogBase::dlg_proc,
                                        reinterpret_cast<LPARAM>(this)) != nullptr;
}

INT_PTR CALLBACK DialogBase::dlg_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    DialogBase* self;
    if (msg == WM_INITDIALOG) {
        self = reinterpret_cast<DialogBase*>(lp);
        ::SetWindowLongPtrW(h, DWLP_USER, reinterpret_cast<LONG_PTR>(self));
        self->hwnd_ = h;
    } else {
        self = reinterpret_cast<DialogBase*>(::GetWindowLongPtrW(h, DWLP_USER));
    }
    if (!self) return FALSE;
    return self->handle(msg, wp, lp);
}

INT_PTR DialogBase::handle(UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INITDIALOG) {
        dpi_ = dpi_for(owner_ ? owner_ : hwnd_);
        font_.create(static_cast<int>(dpi_));
        fill_palette();
        if (pending_title_) ::SetWindowTextW(hwnd_, pending_title_);
        set_dark_titlebar(hwnd_, dark_);
        HWND focus = on_init();
        apply_theme();
        center_on_owner();
        if (focus) {
            ::SetFocus(focus);
            return FALSE;
        }
        return TRUE;
    }

    LRESULT res = 0;
    if (on_message(msg, wp, lp, res)) {
        if (msg >= WM_CTLCOLORMSGBOX && msg <= WM_CTLCOLORSTATIC) return static_cast<INT_PTR>(res);
        ::SetWindowLongPtrW(hwnd_, DWLP_MSGRESULT, res);
        return TRUE;
    }

    switch (msg) {
    case WM_COMMAND: {
        const int id = LOWORD(wp);
        const int code = HIWORD(wp);
        if (on_command(id, code, reinterpret_cast<HWND>(lp))) return TRUE;
        if (id == IDCANCEL) {
            if (modal_)
                ::EndDialog(hwnd_, IDCANCEL);
            else
                ::ShowWindow(hwnd_, SW_HIDE);
            return TRUE;
        }
        if (id == IDOK && code == BN_CLICKED) {
            on_ok();
            return TRUE;
        }
        return FALSE;
    }
    case WM_CLOSE:
        if (modal_)
            ::EndDialog(hwnd_, IDCANCEL);
        else
            ::ShowWindow(hwnd_, SW_HIDE);
        return TRUE;
    case WM_NOTIFY: {
        LRESULT r = 0;
        if (on_notify(reinterpret_cast<NMHDR*>(lp), r)) {
            ::SetWindowLongPtrW(hwnd_, DWLP_MSGRESULT, r);
            return TRUE;
        }
        return FALSE;
    }
    case WM_DPICHANGED: {
        dpi_ = HIWORD(wp);
        font_.create(static_cast<int>(dpi_));
        for (const auto& it : items_) ::SendMessageW(it.hw, WM_SETFONT, reinterpret_cast<WPARAM>(font_.get()), TRUE);
        relayout();
        if (const auto* r = reinterpret_cast<const RECT*>(lp))
            ::SetWindowPos(hwnd_, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                           SWP_NOZORDER | SWP_NOACTIVATE);
        on_dpi_changed();
        return TRUE;
    }
    case WM_CTLCOLORDLG:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
        if (!dark_) return FALSE;
        ::SetTextColor(reinterpret_cast<HDC>(wp), text_color());
        ::SetBkColor(reinterpret_cast<HDC>(wp), bg_color());
        return reinterpret_cast<INT_PTR>(bg_.get());
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
        if (!dark_) return FALSE;
        ::SetTextColor(reinterpret_cast<HDC>(wp), text_color());
        ::SetBkColor(reinterpret_cast<HDC>(wp), ctl_bg_color());
        return reinterpret_cast<INT_PTR>(ctl_bg_.get());
    default:
        return FALSE;
    }
}

void DialogBase::remember_item(HWND c, int x, int y, int w, int h) { items_.push_back({c, x, y, w, h}); }

HWND DialogBase::add(const wchar_t* cls, const std::wstring& text, DWORD style, int x, int y, int w, int h, int id,
                     DWORD ex) {
    HWND c = ::CreateWindowExW(ex, cls, text.c_str(), WS_CHILD | WS_VISIBLE | style, S(x), S(y), S(w), S(h), hwnd_,
                               reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), ::GetModuleHandleW(nullptr), nullptr);
    if (c) {
        ::SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(font_.get()), FALSE);
        remember_item(c, x, y, w, h);
    }
    return c;
}

HWND DialogBase::label(const std::wstring& text, int x, int y, int w, int h, int id, DWORD extra) {
    return add(L"STATIC", text, SS_LEFT | extra, x, y, w, h, id);
}
HWND DialogBase::check(int id, const std::wstring& text, int x, int y, int w, int h, DWORD extra) {
    return add(L"BUTTON", text, BS_AUTOCHECKBOX | WS_TABSTOP | extra, x, y, w, h, id);
}
HWND DialogBase::radio(int id, const std::wstring& text, int x, int y, int w, int h, DWORD extra) {
    return add(L"BUTTON", text, BS_AUTORADIOBUTTON | extra, x, y, w, h, id);
}
HWND DialogBase::push(int id, const std::wstring& text, int x, int y, int w, int h, DWORD extra) {
    return add(L"BUTTON", text, BS_PUSHBUTTON | WS_TABSTOP | extra, x, y, w, h, id);
}
HWND DialogBase::edit(int id, int x, int y, int w, int h, DWORD extra) {
    return add(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP | extra, x, y, w, h, id, WS_EX_CLIENTEDGE);
}
HWND DialogBase::combo(int id, int x, int y, int w, int drop_h, DWORD extra) {
    return add(L"COMBOBOX", L"", CBS_DROPDOWN | CBS_AUTOHSCROLL | WS_VSCROLL | WS_TABSTOP | extra, x, y, w, drop_h, id);
}
HWND DialogBase::group(const std::wstring& text, int x, int y, int w, int h, int id) {
    return add(L"BUTTON", text, BS_GROUPBOX | WS_GROUP, x, y, w, h, id);
}

void DialogBase::place(HWND c, int x, int y, int w, int h) {
    for (auto& it : items_) {
        if (it.hw == c) {
            it = {c, x, y, w, h};
            break;
        }
    }
    ::SetWindowPos(c, nullptr, S(x), S(y), S(w), S(h), SWP_NOZORDER | SWP_NOACTIVATE);
}

void DialogBase::relayout() {
    for (const auto& it : items_)
        ::SetWindowPos(it.hw, nullptr, S(it.x), S(it.y), S(it.w), S(it.h), SWP_NOZORDER | SWP_NOACTIVATE);
    set_client_size(client_w_, client_h_);
}

void DialogBase::set_client_size(int w, int h) {
    client_w_ = w;
    client_h_ = h;
    RECT rc{0, 0, S(w), S(h)};
    using Fn = BOOL(WINAPI*)(LPRECT, DWORD, BOOL, DWORD, UINT);
    static const auto adj = load_proc<Fn>(L"user32.dll", "AdjustWindowRectExForDpi");
    const DWORD style = static_cast<DWORD>(::GetWindowLongPtrW(hwnd_, GWL_STYLE));
    const DWORD ex = static_cast<DWORD>(::GetWindowLongPtrW(hwnd_, GWL_EXSTYLE));
    if (adj)
        adj(&rc, style, FALSE, ex, dpi_);
    else
        ::AdjustWindowRectEx(&rc, style, FALSE, ex);
    ::SetWindowPos(hwnd_, nullptr, 0, 0, rc.right - rc.left, rc.bottom - rc.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void DialogBase::center_on_owner() {
    RECT me{};
    ::GetWindowRect(hwnd_, &me);
    HMONITOR mon;
    RECT ref{};
    if (owner_ && ::IsWindowVisible(owner_) && !::IsIconic(owner_)) {
        ::GetWindowRect(owner_, &ref);
        mon = ::MonitorFromWindow(owner_, MONITOR_DEFAULTTONEAREST);
    } else {
        mon = ::MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
        ::GetMonitorInfoW(mon, &mi);
        ref = mi.rcWork;
    }
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    ::GetMonitorInfoW(mon, &mi);
    const int w = me.right - me.left;
    const int h = me.bottom - me.top;
    int x = ref.left + ((ref.right - ref.left) - w) / 2;
    int y = ref.top + ((ref.bottom - ref.top) - h) / 2;
    x = std::clamp(x, static_cast<int>(mi.rcWork.left), std::max(static_cast<int>(mi.rcWork.left), static_cast<int>(mi.rcWork.right) - w));
    y = std::clamp(y, static_cast<int>(mi.rcWork.top), std::max(static_cast<int>(mi.rcWork.top), static_cast<int>(mi.rcWork.bottom) - h));
    ::SetWindowPos(hwnd_, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void DialogBase::set_default_button(int id) {
    const LRESULT old = ::SendMessageW(hwnd_, DM_GETDEFID, 0, 0);
    if (HIWORD(old) == DC_HASDEFID) {
        if (HWND o = item(static_cast<int>(LOWORD(old)))) ::SendMessageW(o, BM_SETSTYLE, BS_PUSHBUTTON, TRUE);
    }
    ::SendMessageW(hwnd_, DM_SETDEFID, static_cast<WPARAM>(id), 0);
    if (HWND n = item(id)) ::SendMessageW(n, BM_SETSTYLE, BS_DEFPUSHBUTTON, TRUE);
}

void DialogBase::apply_child_theme(HWND c) {
    wchar_t cls[64]{};
    ::GetClassNameW(c, cls, 64);
    const std::wstring k = cls;
    const wchar_t* theme = nullptr;
    bool known = true;
    if (k == L"Button") {
        const LONG t = ::GetWindowLongW(c, GWL_STYLE) & BS_TYPEMASK;
        if (t == BS_PUSHBUTTON || t == BS_DEFPUSHBUTTON)
            theme = dark_ ? L"DarkMode_Explorer" : nullptr;
        else
            theme = dark_ ? L"" : nullptr;
    } else if (k == L"Edit" || k == L"ComboBox" || k == L"ListBox") {
        theme = dark_ ? L"DarkMode_CFD" : nullptr;
    } else if (k == L"SysListView32") {
        theme = dark_ ? L"DarkMode_ItemsView" : nullptr;
        ::SendMessageW(c, LVM_SETBKCOLOR, 0, static_cast<LPARAM>(ctl_bg_color()));
        ::SendMessageW(c, LVM_SETTEXTBKCOLOR, 0, static_cast<LPARAM>(ctl_bg_color()));
        ::SendMessageW(c, LVM_SETTEXTCOLOR, 0, static_cast<LPARAM>(text_color()));
    } else if (k == L"msctls_trackbar32" || k == L"msctls_updown32" || k == L"ScrollBar") {
        theme = dark_ ? L"DarkMode_Explorer" : nullptr;
    } else {
        known = false;
    }
    if (known) set_window_theme(c, theme);
}

void DialogBase::set_dark_flag(bool d) {
    dark_ = d;
    fill_palette();
}

void DialogBase::apply_theme() {
    if (!hwnd_) return;
    set_dark_titlebar(hwnd_, dark_);
    set_window_theme(hwnd_, dark_ ? L"DarkMode_Explorer" : nullptr);
    ::EnumChildWindows(
        hwnd_,
        [](HWND c, LPARAM lp) -> BOOL {
            reinterpret_cast<DialogBase*>(lp)->apply_child_theme(c);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(this));
    on_theme_changed();
    ::RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
}

}  // namespace notedit::win32::dialogs::detail

#endif
