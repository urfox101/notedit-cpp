// Internal helpers shared by the win32_dialogs_*.cpp files. Not a public header.
#pragma once
#ifdef _WIN32

#include <windows.h>
#include <commctrl.h>

#include <string>
#include <string_view>
#include <vector>

namespace notedit::win32::dialogs::detail {

class GdiFont {
public:
    GdiFont() = default;
    GdiFont(const GdiFont&) = delete;
    GdiFont& operator=(const GdiFont&) = delete;
    ~GdiFont() { reset(); }
    void reset() {
        if (h_) ::DeleteObject(h_);
        h_ = nullptr;
    }
    void create(int dpi, int points = 9, int weight = FW_NORMAL);
    HFONT get() const noexcept { return h_; }

private:
    HFONT h_ = nullptr;
};

class GdiBrush {
public:
    GdiBrush() = default;
    GdiBrush(const GdiBrush&) = delete;
    GdiBrush& operator=(const GdiBrush&) = delete;
    ~GdiBrush() { reset(); }
    void set(COLORREF c) {
        reset();
        h_ = ::CreateSolidBrush(c);
    }
    void reset() {
        if (h_) ::DeleteObject(h_);
        h_ = nullptr;
    }
    HBRUSH get() const noexcept { return h_; }

private:
    HBRUSH h_ = nullptr;
};

UINT dpi_for(HWND w);
void set_window_theme(HWND h, const wchar_t* sub_app);  // uxtheme resolved dynamically; nullptr restores
void set_dark_titlebar(HWND h, bool dark);
std::wstring window_text(HWND h);
std::wstring trim(const std::wstring& s);

// Base for every dialog: in-memory DLGTEMPLATE, controls created with CreateWindowExW in
// 96-dpi design units, DPI scaling, dark palette, theme application, centring.
class DialogBase {
public:
    DialogBase() = default;
    DialogBase(const DialogBase&) = delete;
    DialogBase& operator=(const DialogBase&) = delete;
    virtual ~DialogBase() = default;

    HWND hwnd() const noexcept { return hwnd_; }

protected:
    // --- hooks ---
    // Create controls here (client size must be set with set_client_size). Return the
    // control that should get the initial focus (or nullptr = first tab stop).
    virtual HWND on_init() = 0;
    // Return true when handled.
    virtual bool on_command(int id, int code, HWND ctl);
    virtual bool on_ok() { return false; }  // IDOK default action; return true when dialog ended
    virtual bool on_notify(NMHDR* nm, LRESULT& result);
    virtual bool on_message(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result);
    virtual void on_dpi_changed() {}
    virtual void on_theme_changed() {}

    // --- running ---
    INT_PTR run_modal(HWND owner, const wchar_t* title);
    bool create_modeless(HWND owner, const wchar_t* title);

    // --- controls (design units) ---
    HWND add(const wchar_t* cls, const std::wstring& text, DWORD style, int x, int y, int w, int h, int id = 0,
             DWORD ex = 0);
    HWND label(const std::wstring& text, int x, int y, int w, int h, int id = -1, DWORD extra = 0);
    HWND check(int id, const std::wstring& text, int x, int y, int w, int h = 18, DWORD extra = 0);
    HWND radio(int id, const std::wstring& text, int x, int y, int w, int h = 18, DWORD extra = 0);
    HWND push(int id, const std::wstring& text, int x, int y, int w, int h = 24, DWORD extra = 0);
    HWND edit(int id, int x, int y, int w, int h = 22, DWORD extra = 0);
    HWND combo(int id, int x, int y, int w, int drop_h = 200, DWORD extra = 0);
    HWND group(const std::wstring& text, int x, int y, int w, int h, int id = 0);
    void place(HWND c, int x, int y, int w, int h);  // update design rect + apply
    void relayout();                                  // re-apply all design rects at current dpi
    void set_client_size(int w, int h);               // design units
    void center_on_owner();

    int S(int v) const noexcept { return MulDiv(v, static_cast<int>(dpi_), 96); }
    HWND item(int id) const { return ::GetDlgItem(hwnd_, id); }
    std::wstring text_of(int id) const { return window_text(item(id)); }
    void set_text(int id, const std::wstring& t) const { ::SetWindowTextW(item(id), t.c_str()); }
    bool checked(int id) const { return ::SendDlgItemMessageW(hwnd_, id, BM_GETCHECK, 0, 0) == BST_CHECKED; }
    void set_checked(int id, bool v) const {
        ::SendDlgItemMessageW(hwnd_, id, BM_SETCHECK, v ? BST_CHECKED : BST_UNCHECKED, 0);
    }
    void enable(int id, bool v) const { ::EnableWindow(item(id), v ? TRUE : FALSE); }
    void show(int id, bool v) const { ::ShowWindow(item(id), v ? SW_SHOWNA : SW_HIDE); }
    void set_default_button(int id);
    void end(INT_PTR code) { ::EndDialog(hwnd_, code); }

    // --- theme ---
    void set_dark_flag(bool d);
    bool dark() const noexcept { return dark_; }
    void apply_theme();  // title bar + every child + repaint
    COLORREF bg_color() const noexcept;
    COLORREF text_color() const noexcept;
    COLORREF ctl_bg_color() const noexcept;
    HBRUSH bg_brush() const noexcept { return bg_.get(); }
    HFONT font() const noexcept { return font_.get(); }
    void fill_palette();

    HWND hwnd_ = nullptr;
    HWND owner_ = nullptr;
    UINT dpi_ = 96;
    bool dark_ = false;
    bool modal_ = false;
    int client_w_ = 300;
    int client_h_ = 200;

private:
    struct Item {
        HWND hw;
        int x, y, w, h;
    };
    static INT_PTR CALLBACK dlg_proc(HWND, UINT, WPARAM, LPARAM);
    INT_PTR handle(UINT msg, WPARAM wp, LPARAM lp);
    void apply_child_theme(HWND c);
    void remember_item(HWND c, int x, int y, int w, int h);

    std::vector<Item> items_;
    GdiFont font_;
    GdiBrush bg_;
    GdiBrush ctl_bg_;
    const wchar_t* pending_title_ = nullptr;
};

}  // namespace notedit::win32::dialogs::detail

#endif
