#ifdef _WIN32

#include "notedit/win32_svg_icons.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objidl.h>

#include <algorithm>
namespace Gdiplus {
using std::max;
using std::min;
} // namespace Gdiplus

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#endif
#include <gdiplus.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include <cmath>
#include <cstring>
#include <mutex>
#include <string_view>
#include <vector>

namespace notedit::win32 {

namespace {

std::mutex g_gdiplus_mutex;
std::size_t g_gdiplus_refcount = 0;
ULONG_PTR g_gdiplus_token = 0;

bool acquire_gdiplus() noexcept {
    std::lock_guard<std::mutex> lock(g_gdiplus_mutex);
    if (g_gdiplus_refcount == 0) {
        Gdiplus::GdiplusStartupInput input;
        ULONG_PTR token = 0;
        if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok) {
            return false;
        }
        g_gdiplus_token = token;
    }
    ++g_gdiplus_refcount;
    return true;
}

void release_gdiplus() noexcept {
    std::lock_guard<std::mutex> lock(g_gdiplus_mutex);
    if (g_gdiplus_refcount > 0) {
        --g_gdiplus_refcount;
        if (g_gdiplus_refcount == 0 && g_gdiplus_token != 0) {
            Gdiplus::GdiplusShutdown(g_gdiplus_token);
            g_gdiplus_token = 0;
        }
    }
}

constexpr Gdiplus::REAL to_real(double v) noexcept {
    return static_cast<Gdiplus::REAL>(v);
}

BYTE to_alpha_byte(double unit_alpha) noexcept {
    const double clamped = std::clamp(unit_alpha, 0.0, 1.0);
    return static_cast<BYTE>(std::clamp(std::lround(clamped * 255.0), 0L, 255L));
}

Gdiplus::Color resolve_gdiplus_color(svg::SvgColor orig, std::optional<COLORREF> tint,
                                     double opacity_factor, std::uint8_t global_alpha) noexcept {
    std::uint8_t r = orig.r;
    std::uint8_t g = orig.g;
    std::uint8_t b = orig.b;
    if (tint.has_value()) {
        const COLORREF c = *tint;
        r = static_cast<std::uint8_t>(c & 0xFFu);
        g = static_cast<std::uint8_t>((c >> 8) & 0xFFu);
        b = static_cast<std::uint8_t>((c >> 16) & 0xFFu);
    }
    const double eff_alpha =
        (static_cast<double>(orig.a) / 255.0) * opacity_factor * (static_cast<double>(global_alpha) / 255.0);
    return Gdiplus::Color(to_alpha_byte(eff_alpha), r, g, b);
}

Gdiplus::LineCap to_gdiplus_linecap(svg::SvgLineCap cap) noexcept {
    switch (cap) {
    case svg::SvgLineCap::Round:
        return Gdiplus::LineCapRound;
    case svg::SvgLineCap::Square:
        return Gdiplus::LineCapSquare;
    case svg::SvgLineCap::Butt:
    default:
        return Gdiplus::LineCapFlat;
    }
}

Gdiplus::DashCap to_gdiplus_dashcap(svg::SvgLineCap cap) noexcept {
    return (cap == svg::SvgLineCap::Round) ? Gdiplus::DashCapRound : Gdiplus::DashCapFlat;
}

Gdiplus::LineJoin to_gdiplus_linejoin(svg::SvgLineJoin join) noexcept {
    switch (join) {
    case svg::SvgLineJoin::Round:
        return Gdiplus::LineJoinRound;
    case svg::SvgLineJoin::Bevel:
        return Gdiplus::LineJoinBevel;
    case svg::SvgLineJoin::Miter:
    default:
        return Gdiplus::LineJoinMiterClipped;
    }
}

void add_rounded_rect_to_path(Gdiplus::GraphicsPath& path, const svg::SvgRectShape& rect) {
    if (rect.width <= 0.0 || rect.height <= 0.0) {
        return;
    }
    const double rx = std::min(std::max(0.0, rect.rx), rect.width * 0.5);
    const double ry = std::min(std::max(0.0, rect.ry), rect.height * 0.5);
    if (rx <= 1e-6 || ry <= 1e-6) {
        path.AddRectangle(Gdiplus::RectF(to_real(rect.x), to_real(rect.y), to_real(rect.width),
                                         to_real(rect.height)));
        return;
    }
    const Gdiplus::REAL dx = to_real(rx * 2.0);
    const Gdiplus::REAL dy = to_real(ry * 2.0);
    const Gdiplus::REAL x = to_real(rect.x);
    const Gdiplus::REAL y = to_real(rect.y);
    const Gdiplus::REAL r = to_real(rect.x + rect.width);
    const Gdiplus::REAL b = to_real(rect.y + rect.height);

    path.StartFigure();
    path.AddArc(x, y, dx, dy, 180.0f, 90.0f);
    path.AddArc(r - dx, y, dx, dy, 270.0f, 90.0f);
    path.AddArc(r - dx, b - dy, dx, dy, 0.0f, 90.0f);
    path.AddArc(x, b - dy, dx, dy, 90.0f, 90.0f);
    path.CloseFigure();
}

void draw_dot_fallback(Gdiplus::Graphics& graphics, double x, double y, const svg::SvgStyle& style,
                       const Gdiplus::Color& stroke_color) {
    if (style.stroke_width <= 0.0 || stroke_color.GetA() == 0) {
        return;
    }
    if (style.stroke_linecap == svg::SvgLineCap::Round) {
        Gdiplus::SolidBrush brush(stroke_color);
        const double r = style.stroke_width * 0.5;
        graphics.FillEllipse(&brush, to_real(x - r), to_real(y - r), to_real(style.stroke_width),
                             to_real(style.stroke_width));
    } else if (style.stroke_linecap == svg::SvgLineCap::Square) {
        Gdiplus::SolidBrush brush(stroke_color);
        const double r = style.stroke_width * 0.5;
        graphics.FillRectangle(&brush, to_real(x - r), to_real(y - r), to_real(style.stroke_width),
                               to_real(style.stroke_width));
    }
}

void render_svg_to_graphics(Gdiplus::Graphics& graphics, const svg::SvgDocument& doc, double dst_x,
                            double dst_y, double dst_w, double dst_h,
                            std::optional<COLORREF> tint, std::uint8_t alpha) {
    if (dst_w <= 0.0 || dst_h <= 0.0 || alpha == 0) {
        return;
    }

    const double vb_w = (doc.view_box.width > 0.0) ? doc.view_box.width : 24.0;
    const double vb_h = (doc.view_box.height > 0.0) ? doc.view_box.height : 24.0;
    const double scale = std::min(dst_w / vb_w, dst_h / vb_h);
    const double offset_x = dst_x + (dst_w - vb_w * scale) * 0.5 - doc.view_box.x * scale;
    const double offset_y = dst_y + (dst_h - vb_h * scale) * 0.5 - doc.view_box.y * scale;

    const Gdiplus::GraphicsState saved = graphics.Save();
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
    graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
    graphics.SetCompositingQuality(Gdiplus::CompositingQualityHighQuality);

    const Gdiplus::Matrix base_matrix(to_real(scale), 0.0f, 0.0f, to_real(scale), to_real(offset_x),
                                      to_real(offset_y));

    for (const auto& elem : doc.elements) {
        Gdiplus::Matrix elem_matrix(to_real(scale), 0.0f, 0.0f, to_real(scale), to_real(offset_x),
                                    to_real(offset_y));
        if (!elem.transform.is_identity()) {
            const Gdiplus::Matrix local(to_real(elem.transform.a), to_real(elem.transform.b),
                                        to_real(elem.transform.c), to_real(elem.transform.d),
                                        to_real(elem.transform.e), to_real(elem.transform.f));
            elem_matrix.Multiply(&local, Gdiplus::MatrixOrderPrepend);
        }
        graphics.SetTransform(&elem_matrix);

        const Gdiplus::FillMode fill_mode = (elem.style.fill_rule == svg::SvgFillRule::EvenOdd)
                                                ? Gdiplus::FillModeAlternate
                                                : Gdiplus::FillModeWinding;
        Gdiplus::GraphicsPath path(fill_mode);
        std::vector<std::pair<double, double>> zero_len_dots;

        std::visit(
            [&](const auto& shape) {
                using T = std::decay_t<decltype(shape)>;
                if constexpr (std::is_same_v<T, svg::SvgPathShape>) {
                    double cur_x = 0.0;
                    double cur_y = 0.0;
                    double start_x = 0.0;
                    double start_y = 0.0;
                    bool has_subpath = false;
                    bool subpath_has_len = false;

                    auto flush_dot_if_needed = [&]() {
                        if (has_subpath && !subpath_has_len) {
                            zero_len_dots.emplace_back(start_x, start_y);
                        }
                    };

                    for (const auto& cmd : shape.commands) {
                        switch (cmd.type) {
                        case svg::SvgPathCmd::Type::MoveTo:
                            flush_dot_if_needed();
                            path.StartFigure();
                            cur_x = cmd.x;
                            cur_y = cmd.y;
                            start_x = cmd.x;
                            start_y = cmd.y;
                            has_subpath = true;
                            subpath_has_len = false;
                            break;
                        case svg::SvgPathCmd::Type::LineTo:
                            if (std::hypot(cmd.x - cur_x, cmd.y - cur_y) > 1e-5) {
                                subpath_has_len = true;
                                path.AddLine(to_real(cur_x), to_real(cur_y), to_real(cmd.x),
                                             to_real(cmd.y));
                            }
                            cur_x = cmd.x;
                            cur_y = cmd.y;
                            break;
                        case svg::SvgPathCmd::Type::CubicTo:
                            subpath_has_len = true;
                            path.AddBezier(to_real(cur_x), to_real(cur_y), to_real(cmd.x1),
                                           to_real(cmd.y1), to_real(cmd.x2), to_real(cmd.y2),
                                           to_real(cmd.x), to_real(cmd.y));
                            cur_x = cmd.x;
                            cur_y = cmd.y;
                            break;
                        case svg::SvgPathCmd::Type::Close:
                            if (subpath_has_len) {
                                path.CloseFigure();
                            } else if (has_subpath) {
                                zero_len_dots.emplace_back(start_x, start_y);
                            }
                            cur_x = start_x;
                            cur_y = start_y;
                            has_subpath = false;
                            subpath_has_len = false;
                            break;
                        }
                    }
                    flush_dot_if_needed();
                } else if constexpr (std::is_same_v<T, svg::SvgRectShape>) {
                    add_rounded_rect_to_path(path, shape);
                } else if constexpr (std::is_same_v<T, svg::SvgCircleShape>) {
                    if (shape.r > 0.0) {
                        const Gdiplus::REAL d = to_real(shape.r * 2.0);
                        path.AddEllipse(to_real(shape.cx - shape.r), to_real(shape.cy - shape.r), d,
                                        d);
                    }
                } else if constexpr (std::is_same_v<T, svg::SvgEllipseShape>) {
                    if (shape.rx > 0.0 && shape.ry > 0.0) {
                        path.AddEllipse(to_real(shape.cx - shape.rx), to_real(shape.cy - shape.ry),
                                        to_real(shape.rx * 2.0), to_real(shape.ry * 2.0));
                    }
                } else if constexpr (std::is_same_v<T, svg::SvgLineShape>) {
                    if (std::hypot(shape.x2 - shape.x1, shape.y2 - shape.y1) > 1e-5) {
                        path.AddLine(to_real(shape.x1), to_real(shape.y1), to_real(shape.x2),
                                     to_real(shape.y2));
                    } else {
                        zero_len_dots.emplace_back(shape.x1, shape.y1);
                    }
                } else if constexpr (std::is_same_v<T, svg::SvgPolyShape>) {
                    if (shape.points.size() >= 2) {
                        std::vector<Gdiplus::PointF> pts;
                        pts.reserve(shape.points.size());
                        for (const auto& [px, py] : shape.points) {
                            pts.emplace_back(to_real(px), to_real(py));
                        }
                        path.AddLines(pts.data(), static_cast<INT>(pts.size()));
                        if (shape.closed) {
                            path.CloseFigure();
                        }
                    }
                }
            },
            elem.shape);

        if (elem.style.fill.is_color()) {
            const Gdiplus::Color fc = resolve_gdiplus_color(
                elem.style.fill.color, tint, elem.style.opacity * elem.style.fill_opacity, alpha);
            if (fc.GetA() > 0 && path.GetPointCount() > 0) {
                Gdiplus::SolidBrush brush(fc);
                graphics.FillPath(&brush, &path);
            }
        }

        if (elem.style.stroke.is_color() && elem.style.stroke_width > 0.0) {
            const Gdiplus::Color sc = resolve_gdiplus_color(
                elem.style.stroke.color, tint, elem.style.opacity * elem.style.stroke_opacity,
                alpha);
            if (sc.GetA() > 0) {
                if (path.GetPointCount() > 0) {
                    Gdiplus::Pen pen(sc, to_real(elem.style.stroke_width));
                    const Gdiplus::LineCap cap = to_gdiplus_linecap(elem.style.stroke_linecap);
                    pen.SetLineCap(cap, cap, to_gdiplus_dashcap(elem.style.stroke_linecap));
                    pen.SetLineJoin(to_gdiplus_linejoin(elem.style.stroke_linejoin));
                    pen.SetMiterLimit(to_real(elem.style.stroke_miterlimit));
                    graphics.DrawPath(&pen, &path);
                }
                for (const auto& [dx, dy] : zero_len_dots) {
                    draw_dot_fallback(graphics, dx, dy, elem.style, sc);
                }
            }
        }
    }

    graphics.SetTransform(&base_matrix);
    graphics.Restore(saved);
}

} // namespace

SvgIconRegistry::SvgIconRegistry() noexcept {
    owns_gdiplus_ref_ = acquire_gdiplus();
    load_from_resources(nullptr);
}

SvgIconRegistry::~SvgIconRegistry() noexcept {
    clear_cache();
    if (owns_gdiplus_ref_) {
        release_gdiplus();
        owns_gdiplus_ref_ = false;
    }
}

SvgIconRegistry::SvgIconRegistry(SvgIconRegistry&& other) noexcept
    : docs_(std::move(other.docs_)),
      bitmap_cache_(std::move(other.bitmap_cache_)),
      icon_cache_(std::move(other.icon_cache_)),
      owns_gdiplus_ref_(other.owns_gdiplus_ref_) {
    other.owns_gdiplus_ref_ = false;
}

SvgIconRegistry& SvgIconRegistry::operator=(SvgIconRegistry&& other) noexcept {
    if (this != &other) {
        clear_cache();
        if (owns_gdiplus_ref_) {
            release_gdiplus();
        }
        docs_ = std::move(other.docs_);
        bitmap_cache_ = std::move(other.bitmap_cache_);
        icon_cache_ = std::move(other.icon_cache_);
        owns_gdiplus_ref_ = other.owns_gdiplus_ref_;
        other.owns_gdiplus_ref_ = false;
    }
    return *this;
}

bool SvgIconRegistry::load_from_resources(HMODULE module) {
    clear_cache();
    HMODULE mod = (module != nullptr) ? module : ::GetModuleHandleW(nullptr);
    bool all_ok = true;

    for (const auto& spec : icons::icon_catalog()) {
        const auto idx = static_cast<std::size_t>(spec.id);
        HRSRC res = ::FindResourceW(mod, MAKEINTRESOURCEW(spec.resource_id), RT_RCDATA);
        if (res == nullptr) {
            all_ok = false;
            continue;
        }
        const DWORD sz = ::SizeofResource(mod, res);
        HGLOBAL hglobal = ::LoadResource(mod, res);
        if (hglobal == nullptr || sz == 0) {
            all_ok = false;
            continue;
        }
        const void* data = ::LockResource(hglobal);
        if (data == nullptr) {
            all_ok = false;
            continue;
        }
        const std::string_view svg_sv(static_cast<const char*>(data), static_cast<std::size_t>(sz));
        auto parsed = svg::parse_svg(svg_sv);
        if (parsed.ok && !parsed.document.elements.empty()) {
            docs_[idx] = std::move(parsed.document);
        } else {
            all_ok = false;
        }
    }

    return all_ok;
}

bool SvgIconRegistry::load_override_pack(const icons::IconPack& pack) {
    clear_cache();
    bool all_ok = true;
    for (std::size_t i = 0; i < icons::kIconCount; ++i) {
        auto parsed = svg::parse_svg(pack.svgs[i]);
        if (parsed.ok && !parsed.document.elements.empty()) {
            docs_[i] = std::move(parsed.document);
        } else {
            docs_[i].reset();
            all_ok = false;
        }
    }
    return all_ok;
}

const svg::SvgDocument* SvgIconRegistry::get_document(icons::IconId id) const noexcept {
    const auto idx = static_cast<std::size_t>(id);
    if (idx >= icons::kIconCount || !docs_[idx].has_value()) {
        return nullptr;
    }
    return &(*docs_[idx]);
}

bool SvgIconRegistry::draw(HDC hdc, icons::IconId id, RECT rc, std::optional<COLORREF> tint,
                           std::uint8_t alpha) const {
    if (!owns_gdiplus_ref_ || hdc == nullptr) {
        return false;
    }
    const svg::SvgDocument* doc = get_document(id);
    if (doc == nullptr) {
        return false;
    }
    const int w = rc.right - rc.left;
    const int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) {
        return false;
    }

    Gdiplus::Graphics graphics(hdc);
    if (graphics.GetLastStatus() != Gdiplus::Ok) {
        return false;
    }
    render_svg_to_graphics(graphics, *doc, static_cast<double>(rc.left),
                           static_cast<double>(rc.top), static_cast<double>(w),
                           static_cast<double>(h), tint, alpha);
    return graphics.GetLastStatus() == Gdiplus::Ok;
}

UniqueBitmap SvgIconRegistry::render_bitmap(icons::IconId id, int px,
                                            std::optional<COLORREF> tint) const {
    if (!owns_gdiplus_ref_ || px <= 0) {
        return UniqueBitmap{};
    }
    const svg::SvgDocument* doc = get_document(id);
    if (doc == nullptr) {
        return UniqueBitmap{};
    }

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = px;
    bmi.bmiHeader.biHeight = -px; // top-down DIB
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    UniqueBitmap dib(::CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0));
    if (!dib || bits == nullptr) {
        return UniqueBitmap{};
    }

    const std::size_t byte_count = static_cast<std::size_t>(px) * static_cast<std::size_t>(px) * 4ULL;
    std::memset(bits, 0, byte_count);

    {
        Gdiplus::Bitmap gdip_bmp(px, px, px * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(bits));
        if (gdip_bmp.GetLastStatus() != Gdiplus::Ok) {
            return UniqueBitmap{};
        }
        Gdiplus::Graphics graphics(&gdip_bmp);
        if (graphics.GetLastStatus() != Gdiplus::Ok) {
            return UniqueBitmap{};
        }
        graphics.Clear(Gdiplus::Color(0, 0, 0, 0));
        render_svg_to_graphics(graphics, *doc, 0.0, 0.0, static_cast<double>(px),
                               static_cast<double>(px), tint, 255);
        graphics.Flush(Gdiplus::FlushIntentionSync);
    }

    return dib;
}

UniqueIcon SvgIconRegistry::render_icon(icons::IconId id, int px,
                                        std::optional<COLORREF> tint) const {
    if (!owns_gdiplus_ref_ || px <= 0) {
        return UniqueIcon{};
    }
    const svg::SvgDocument* doc = get_document(id);
    if (doc == nullptr) {
        return UniqueIcon{};
    }

    Gdiplus::Bitmap gdip_bmp(px, px, PixelFormat32bppARGB);
    if (gdip_bmp.GetLastStatus() != Gdiplus::Ok) {
        return UniqueIcon{};
    }
    {
        Gdiplus::Graphics graphics(&gdip_bmp);
        if (graphics.GetLastStatus() != Gdiplus::Ok) {
            return UniqueIcon{};
        }
        graphics.Clear(Gdiplus::Color(0, 0, 0, 0));
        render_svg_to_graphics(graphics, *doc, 0.0, 0.0, static_cast<double>(px),
                               static_cast<double>(px), tint, 255);
        graphics.Flush(Gdiplus::FlushIntentionSync);
    }

    HICON hicon = nullptr;
    if (gdip_bmp.GetHICON(&hicon) != Gdiplus::Ok || hicon == nullptr) {
        return UniqueIcon{};
    }
    return UniqueIcon(hicon);
}

std::optional<std::uint64_t> SvgIconRegistry::make_cache_key(icons::IconId id, int px,
                                                             std::optional<COLORREF> tint) noexcept {
    const auto idx = static_cast<std::uint64_t>(id);
    if (idx >= icons::kIconCount || px <= 0 || px > 4096) {
        return std::nullopt;
    }
    const std::uint64_t size_bits = static_cast<std::uint64_t>(px) & 0xFFFFULL;
    const std::uint64_t has_tint = tint.has_value() ? 1ULL : 0ULL;
    const std::uint64_t rgb_bits =
        tint.has_value() ? (static_cast<std::uint64_t>(*tint) & 0xFFFFFFULL) : 0ULL;
    return (idx << 48) | (size_bits << 32) | (has_tint << 24) | rgb_bits;
}

HBITMAP SvgIconRegistry::cached_bitmap(icons::IconId id, int px, std::optional<COLORREF> tint) {
    const auto key = make_cache_key(id, px, tint);
    if (!key.has_value()) {
        return nullptr;
    }
    if (const auto it = bitmap_cache_.find(*key); it != bitmap_cache_.end()) {
        return it->second.get();
    }
    UniqueBitmap bmp = render_bitmap(id, px, tint);
    if (!bmp) {
        return nullptr;
    }
    HBITMAP raw = bmp.get();
    bitmap_cache_.emplace(*key, std::move(bmp));
    return raw;
}

HICON SvgIconRegistry::cached_icon(icons::IconId id, int px, std::optional<COLORREF> tint) {
    const auto key = make_cache_key(id, px, tint);
    if (!key.has_value()) {
        return nullptr;
    }
    if (const auto it = icon_cache_.find(*key); it != icon_cache_.end()) {
        return it->second.get();
    }
    UniqueIcon icon = render_icon(id, px, tint);
    if (!icon) {
        return nullptr;
    }
    HICON raw = icon.get();
    icon_cache_.emplace(*key, std::move(icon));
    return raw;
}

void SvgIconRegistry::clear_cache() noexcept {
    bitmap_cache_.clear();
    icon_cache_.clear();
}

} // namespace notedit::win32

#endif
