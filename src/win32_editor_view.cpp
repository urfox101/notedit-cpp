#ifdef _WIN32

#include "notedit/win32_editor_view.hpp"

#include <algorithm>
#include <functional>
#include <string_view>

namespace notedit::editor {

namespace {

constexpr highlight::Rgb rgb(std::uint8_t r, std::uint8_t g, std::uint8_t b) noexcept {
    return highlight::Rgb{r, g, b};
}

EditorChromeColors npp_light() {
    EditorChromeColors c{};
    c.palette = notepadpp_light_tokens();
    c.bold_keywords = true;
    c.bold_operators = true;
    c.is_dark = false;
    c.caret = RGB(0x00, 0x00, 0x00);
    c.current_line = RGB(0xE8, 0xE8, 0xFF);
    c.selection = RGB(0xC0, 0xC0, 0xC0);
    c.gutter_bg = RGB(0xE4, 0xE4, 0xE4);
    c.gutter_fg = RGB(0x80, 0x80, 0x80);
    c.gutter_active_fg = RGB(0x40, 0x40, 0x40);
    c.symbol_margin_bg = RGB(0xEE, 0xEE, 0xEE);
    c.fold_margin_bg = RGB(0xF3, 0xF3, 0xF3);
    c.fold_margin_bg2 = RGB(0xFF, 0xFF, 0xFF);
    c.fold_marker_fg = RGB(0x80, 0x80, 0x80);
    c.fold_marker_bg = RGB(0xFF, 0xFF, 0xFF);
    c.fold_marker_active = RGB(0xFF, 0x00, 0x00);
    c.fold_rule = RGB(0x80, 0x80, 0x80);
    c.border = RGB(0xA0, 0xA0, 0xA0);
    c.bookmark_fill = RGB(0x3C, 0x8C, 0xE6);
    c.bookmark_edge = RGB(0x1E, 0x50, 0xA0);
    c.hidden_marker = RGB(0x22, 0xA0, 0x22);
    c.smart_hl = RGB(0x9C, 0xF0, 0x9C);
    c.brace_fg = RGB(0xFF, 0x00, 0x00);
    c.brace_bad_fg = RGB(0x80, 0x00, 0x80);
    c.indent_guide = RGB(0xC0, 0xC0, 0xC0);
    c.indent_guide_active = RGB(0x40, 0x40, 0xFF);
    c.edge_line = RGB(0x80, 0xFF, 0xFF);
    c.whitespace_fg = RGB(0xFF, 0xB5, 0x6A);
    c.eol_box_bg = RGB(0x60, 0x60, 0x60);
    c.eol_box_fg = RGB(0xFF, 0xFF, 0xFF);
    c.diff_add = RGB(0xD4, 0xF8, 0xD4);
    c.diff_del = RGB(0xFF, 0xD7, 0xD7);
    c.diff_chg = RGB(0xFF, 0xF3, 0xC4);
    c.hex_active = RGB(0xC0, 0xC0, 0xC0);
    c.hex_companion = RGB(0xE8, 0xE8, 0xFF);
    c.spell = RGB(0xD1, 0x24, 0x2F);
    c.mark_styles = {RGB(0x80, 0xFF, 0xFF), RGB(0xFF, 0xC0, 0x80), RGB(0xFF, 0xFF, 0x80),
                     RGB(0xD0, 0xA0, 0xFF), RGB(0x80, 0xD0, 0x80)};
    return c;
}

EditorChromeColors npp_dark() {
    EditorChromeColors c{};
    c.palette = notepadpp_dark_tokens();
    c.bold_keywords = true;
    c.bold_operators = true;
    c.is_dark = true;
    c.caret = RGB(0xE0, 0xE0, 0xE0);
    c.current_line = RGB(0x2E, 0x2E, 0x40);
    c.selection = RGB(0x58, 0x58, 0x58);
    c.gutter_bg = RGB(0x2B, 0x2B, 0x2B);
    c.gutter_fg = RGB(0x8A, 0x8A, 0x8A);
    c.gutter_active_fg = RGB(0xE0, 0xE0, 0xE0);
    c.symbol_margin_bg = RGB(0x26, 0x26, 0x26);
    c.fold_margin_bg = RGB(0x24, 0x24, 0x24);
    c.fold_margin_bg2 = RGB(0x2A, 0x2A, 0x2A);
    c.fold_marker_fg = RGB(0x90, 0x90, 0x90);
    c.fold_marker_bg = RGB(0x1E, 0x1E, 0x1E);
    c.fold_marker_active = RGB(0xFF, 0x60, 0x60);
    c.fold_rule = RGB(0x90, 0x90, 0x90);
    c.border = RGB(0x3C, 0x3C, 0x3C);
    c.bookmark_fill = RGB(0x4C, 0x9C, 0xF6);
    c.bookmark_edge = RGB(0x2A, 0x60, 0xB0);
    c.hidden_marker = RGB(0x40, 0xC0, 0x40);
    c.smart_hl = RGB(0x2E, 0x6A, 0x2E);
    c.brace_fg = RGB(0xFF, 0x50, 0x50);
    c.brace_bad_fg = RGB(0xD0, 0x70, 0xFF);
    c.indent_guide = RGB(0x50, 0x50, 0x50);
    c.indent_guide_active = RGB(0x80, 0x80, 0xFF);
    c.edge_line = RGB(0x30, 0x60, 0x60);
    c.whitespace_fg = RGB(0x80, 0x68, 0x50);
    c.eol_box_bg = RGB(0x50, 0x50, 0x50);
    c.eol_box_fg = RGB(0xE0, 0xE0, 0xE0);
    c.diff_add = RGB(0x1F, 0x4A, 0x2A);
    c.diff_del = RGB(0x5A, 0x2A, 0x2A);
    c.diff_chg = RGB(0x4A, 0x45, 0x20);
    c.hex_active = RGB(0x58, 0x58, 0x58);
    c.hex_companion = RGB(0x2E, 0x2E, 0x40);
    c.spell = RGB(0xF8, 0x51, 0x49);
    c.mark_styles = {RGB(0x1E, 0x6E, 0x6E), RGB(0x80, 0x50, 0x20), RGB(0x6E, 0x6E, 0x1E),
                     RGB(0x5A, 0x3C, 0x80), RGB(0x2A, 0x5A, 0x2A)};
    return c;
}

/// Today's (v0.8.0) light chrome, kept for the GitHub Light theme.
EditorChromeColors github_light() {
    EditorChromeColors c = npp_light();
    c.palette = highlight::github_light_palette();
    c.bold_keywords = false;
    c.bold_operators = false;
    c.caret = RGB(0x24, 0x29, 0x2F);
    c.current_line = RGB(0xEE, 0xF4, 0xFC);
    c.selection = RGB(0xB6, 0xD7, 0xFF);
    c.gutter_bg = RGB(0xF6, 0xF8, 0xFA);
    c.gutter_fg = RGB(0x6E, 0x77, 0x81);
    c.gutter_active_fg = RGB(0x24, 0x29, 0x2F);
    c.symbol_margin_bg = RGB(0xF6, 0xF8, 0xFA);
    c.fold_margin_bg = RGB(0xF6, 0xF8, 0xFA);
    c.fold_margin_bg2 = RGB(0xF6, 0xF8, 0xFA);
    c.fold_marker_fg = RGB(0x8C, 0x95, 0x9F);
    c.border = RGB(0xD0, 0xD7, 0xDE);
    c.bookmark_fill = RGB(0x2F, 0x81, 0xF7);
    c.bookmark_edge = RGB(0x2F, 0x81, 0xF7);
    c.smart_hl = RGB(0xB4, 0xF0, 0xB4);
    c.brace_fg = RGB(0xCF, 0x22, 0x2E);
    c.indent_guide = RGB(0xD8, 0xDE, 0xE4);
    c.hex_active = RGB(0xB6, 0xD7, 0xFF);
    c.hex_companion = RGB(0xE2, 0xEC, 0xF8);
    return c;
}

EditorChromeColors one_dark() {
    EditorChromeColors c = npp_dark();
    c.palette = highlight::one_dark_palette();
    c.bold_keywords = false;
    c.bold_operators = false;
    c.caret = RGB(0xE6, 0xED, 0xF3);
    c.current_line = RGB(0x2A, 0x2D, 0x2E);
    c.selection = RGB(0x26, 0x4F, 0x78);
    c.gutter_bg = RGB(0x1E, 0x1E, 0x1E);
    c.gutter_fg = RGB(0x85, 0x85, 0x85);
    c.gutter_active_fg = RGB(0xE6, 0xED, 0xF3);
    c.symbol_margin_bg = RGB(0x1E, 0x1E, 0x1E);
    c.fold_margin_bg = RGB(0x1E, 0x1E, 0x1E);
    c.fold_margin_bg2 = RGB(0x1E, 0x1E, 0x1E);
    c.border = RGB(0x3C, 0x3C, 0x3C);
    c.bookmark_fill = RGB(0x2F, 0x81, 0xF7);
    c.bookmark_edge = RGB(0x2F, 0x81, 0xF7);
    c.smart_hl = RGB(0x3A, 0x5A, 0x3A);
    c.hex_active = RGB(0x26, 0x4F, 0x78);
    c.hex_companion = RGB(0x3A, 0x4A, 0x3A);
    return c;
}

const std::vector<EditorTheme>& table() {
    static const std::vector<EditorTheme> t{
        EditorTheme{L"Notepad++ 預設", 1, npp_light()},
        EditorTheme{L"Notepad++ 深色", 1, npp_dark()},
        EditorTheme{L"GitHub Light", 3, github_light()},
        EditorTheme{L"One Dark", 3, one_dark()},
    };
    return t;
}

}  // namespace

// ===== Notepad++-like token colours (single table; replace with
// highlight::notepadpp_default_palette() once available) =====
highlight::Palette notepadpp_light_tokens() noexcept {
    highlight::Palette p{};
    p.background = rgb(0xFF, 0xFF, 0xFF);
    p.plain = rgb(0x00, 0x00, 0x00);
    p.keyword = rgb(0x00, 0x00, 0xFF);       // blue, bold
    p.type = rgb(0x80, 0x00, 0xFF);          // purple
    p.string_lit = rgb(0x80, 0x80, 0x80);    // grey
    p.comment = rgb(0x00, 0x80, 0x00);       // green
    p.number = rgb(0xFF, 0x80, 0x00);        // orange
    p.preprocessor = rgb(0x80, 0x40, 0x00);  // brown
    p.op = rgb(0x00, 0x00, 0x80);            // dark blue, bold
    return p;
}

highlight::Palette notepadpp_dark_tokens() noexcept {
    highlight::Palette p{};
    p.background = rgb(0x1E, 0x1E, 0x1E);
    p.plain = rgb(0xDC, 0xDC, 0xDC);
    p.keyword = rgb(0x56, 0x9C, 0xD6);
    p.type = rgb(0xC5, 0x86, 0xC0);
    p.string_lit = rgb(0xA8, 0xA8, 0xA8);
    p.comment = rgb(0x6A, 0xA9, 0x55);
    p.number = rgb(0xF0, 0xA0, 0x50);
    p.preprocessor = rgb(0xC8, 0x96, 0x64);
    p.op = rgb(0x9C, 0xDC, 0xFE);
    return p;
}

int theme_count() noexcept { return static_cast<int>(table().size()); }

const EditorTheme& theme_at(int index) noexcept {
    const auto& t = table();
    if (index < 0 || index >= static_cast<int>(t.size())) {
        index = 0;
    }
    return t[static_cast<std::size_t>(index)];
}

const EditorChromeColors& resolve_theme(int index, bool dark_mode) noexcept {
    const EditorTheme& th = theme_at(index);
    if (dark_mode && !th.colors.is_dark) {
        return theme_at(th.dark_variant).colors;
    }
    return th.colors;
}

DocKey make_doc_key(const TextBuffer& buf) noexcept {
    DocKey k{};
    k.bytes = buf.byte_length();
    k.lines = buf.line_count();
    const std::string& s = buf.text();
    if (s.size() <= (std::size_t{1} << 20)) {
        k.hash = std::hash<std::string_view>{}(std::string_view{s});
    } else {
        // Very large documents: sample 64 KiB windows so per-paint cost stays bounded.
        std::size_t h = 0;
        const std::size_t step = s.size() / 32;
        for (std::size_t i = 0; i < 32; ++i) {
            const std::string_view w = std::string_view{s}.substr(i * step, 2048);
            h = h * 1000003U ^ std::hash<std::string_view>{}(w);
        }
        k.hash = h;
    }
    return k;
}

std::string_view leading_ws(std::string_view line) noexcept {
    std::size_t i = 0;
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) {
        ++i;
    }
    return line.substr(0, i);
}

// ===================== DocumentMapView =====================

namespace {
constexpr const wchar_t* kDocMapClass = L"NotEditDocumentMap";

COLORREF to_cref(highlight::Rgb c) noexcept { return RGB(c.r, c.g, c.b); }

COLORREF token_color(const EditorChromeColors& c, highlight::TokenKind k) noexcept {
    const auto& p = c.palette;
    switch (k) {
    case highlight::TokenKind::Keyword:
        return to_cref(p.keyword);
    case highlight::TokenKind::Type:
        return to_cref(p.type);
    case highlight::TokenKind::String:
        return to_cref(p.string_lit);
    case highlight::TokenKind::Comment:
        return to_cref(p.comment);
    case highlight::TokenKind::Number:
        return to_cref(p.number);
    case highlight::TokenKind::Preprocessor:
        return to_cref(p.preprocessor);
    case highlight::TokenKind::Operator:
        return to_cref(p.op);
    default:
        return to_cref(p.plain);
    }
}
}  // namespace

DocumentMapView::~DocumentMapView() {
    if (hwnd_ != nullptr && ::IsWindow(hwnd_) != FALSE) {
        ::SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
        ::DestroyWindow(hwnd_);
    }
}

bool DocumentMapView::create(HWND parent, HINSTANCE hinst) {
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &DocumentMapView::wnd_proc;
        wc.hInstance = hinst;
        wc.hCursor = ::LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
        wc.lpszClassName = kDocMapClass;
        registered = ::RegisterClassExW(&wc) != 0;
    }
    if (colors_.palette.background.r == 0 && colors_.palette.background.g == 0 &&
        colors_.palette.background.b == 0 && colors_.selection == 0) {
        colors_ = theme_at(0).colors;
    }
    hwnd_ = ::CreateWindowExW(0, kDocMapClass, L"文件地圖", WS_CHILD | WS_VISIBLE, 0, 0, 0, 0,
                              parent, nullptr, hinst, this);
    return hwnd_ != nullptr;
}

void DocumentMapView::refresh() const noexcept {
    if (hwnd_ != nullptr) {
        ::InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

int DocumentMapView::row_h() const noexcept {
    const int dpi = hwnd_ != nullptr ? static_cast<int>(::GetDpiForWindow(hwnd_)) : 96;
    return std::max(2, ::MulDiv(3, dpi, 96));
}

std::size_t DocumentMapView::map_first_line(int height) const {
    if (!src_.line_count || !src_.first_visible_line || !src_.visible_line_count) {
        return 0;
    }
    const std::size_t total = src_.line_count();
    const std::size_t map_rows = static_cast<std::size_t>(std::max(1, height / row_h()));
    if (total <= map_rows) {
        return 0;
    }
    const std::size_t first = src_.first_visible_line();
    const std::size_t vis = src_.visible_line_count();
    const std::size_t scroll_range = total > vis ? total - vis : 1;
    const double frac = std::min(1.0, static_cast<double>(first) / static_cast<double>(scroll_range));
    return static_cast<std::size_t>(frac * static_cast<double>(total - map_rows));
}

void DocumentMapView::scroll_from_y(int y) {
    if (!src_.scroll_to || !src_.line_count || !src_.visible_line_count) {
        return;
    }
    RECT rc{};
    ::GetClientRect(hwnd_, &rc);
    const std::size_t total = src_.line_count();
    const std::size_t vis = src_.visible_line_count();
    const std::size_t line =
        map_first_line(rc.bottom) + static_cast<std::size_t>(std::max(0, y) / row_h());
    std::size_t top = line > vis / 2 ? line - vis / 2 : 0;
    if (total > vis) {
        top = std::min(top, total - vis);
    } else {
        top = 0;
    }
    src_.scroll_to(top);
    refresh();
}

void DocumentMapView::paint(HDC hdc, const RECT& rc) const {
    const int w = rc.right - rc.left;
    const int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) {
        return;
    }
    HDC mem = ::CreateCompatibleDC(hdc);
    HBITMAP bmp = ::CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ old_bmp = ::SelectObject(mem, bmp);
    HBRUSH bg = ::CreateSolidBrush(to_cref(colors_.palette.background));
    ::FillRect(mem, &rc, bg);
    ::DeleteObject(bg);

    if (src_.line_count && src_.line_text) {
        const int rh = row_h();
        const std::size_t total = src_.line_count();
        const std::size_t first = map_first_line(h);
        const int cell = std::max(1, rh / 2);
        for (int r = 0; r * rh < h; ++r) {
            const std::size_t line = first + static_cast<std::size_t>(r);
            if (line >= total) {
                break;
            }
            const std::string text = src_.line_text(line);
            std::vector<highlight::Token> toks;
            if (src_.line_tokens) {
                toks = src_.line_tokens(line, text);
            }
            std::size_t ti = 0;
            int col = 0;
            for (std::size_t b = 0; b < text.size(); ++b) {
                const auto c = static_cast<unsigned char>(text[b]);
                if (c == '\t') {
                    col = (col / 4 + 1) * 4;
                    continue;
                }
                if ((c & 0xC0U) == 0x80U) {
                    continue;  // UTF-8 continuation byte
                }
                const int x = 2 + col * cell;
                ++col;
                if (c == ' ' || x >= w) {
                    continue;
                }
                while (ti < toks.size() && toks[ti].start + toks[ti].length <= b) {
                    ++ti;
                }
                const highlight::TokenKind kind =
                    (ti < toks.size() && toks[ti].start <= b) ? toks[ti].kind
                                                              : highlight::TokenKind::Plain;
                const RECT cr{x, r * rh, x + cell, r * rh + rh - 1};
                ::SetDCBrushColor(mem, token_color(colors_, kind));
                ::FillRect(mem, &cr, static_cast<HBRUSH>(::GetStockObject(DC_BRUSH)));
            }
        }
        if (src_.first_visible_line && src_.visible_line_count) {
            const std::size_t fv = src_.first_visible_line();
            const std::size_t vis = src_.visible_line_count();
            const int y0 = static_cast<int>((static_cast<std::ptrdiff_t>(fv) -
                                             static_cast<std::ptrdiff_t>(first)) *
                                            rh);
            const int y1 = y0 + static_cast<int>(vis) * rh;
            const RECT vr{0, std::max(0, y0), w, std::min(h, y1)};
            HBRUSH fb = ::CreateSolidBrush(colors_.selection);
            RECT t = vr;
            for (int i = 0; i < 2; ++i) {
                ::FrameRect(mem, &t, fb);
                ::InflateRect(&t, -1, -1);
            }
            ::DeleteObject(fb);
        }
    }

    ::BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    ::SelectObject(mem, old_bmp);
    ::DeleteObject(bmp);
    ::DeleteDC(mem);
}

LRESULT CALLBACK DocumentMapView::wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    DocumentMapView* self = nullptr;
    if (msg == WM_NCCREATE) {
        const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lp);
        self = static_cast<DocumentMapView*>(cs->lpCreateParams);
        ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<DocumentMapView*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self != nullptr) {
        switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = ::BeginPaint(hwnd, &ps);
            RECT rc{};
            ::GetClientRect(hwnd, &rc);
            self->paint(hdc, rc);
            ::EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_LBUTTONDOWN:
            self->dragging_ = true;
            ::SetCapture(hwnd);
            self->scroll_from_y(static_cast<int>(static_cast<short>(HIWORD(lp))));
            return 0;
        case WM_MOUSEMOVE:
            if (self->dragging_) {
                self->scroll_from_y(static_cast<int>(static_cast<short>(HIWORD(lp))));
            }
            return 0;
        case WM_LBUTTONUP:
            if (self->dragging_) {
                self->dragging_ = false;
                ::ReleaseCapture();
            }
            return 0;
        case WM_NCDESTROY:
            self->hwnd_ = nullptr;
            break;
        default:
            break;
        }
    }
    return ::DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace notedit::editor

#endif  // _WIN32
