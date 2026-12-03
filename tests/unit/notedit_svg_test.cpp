#include "notedit/icon_pack.hpp"
#include "notedit/resource_ids.hpp"
#include "notedit/svg_parser.hpp"
#ifdef _WIN32
#include "notedit/win32_svg_icons.hpp"
#endif

#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <set>
#include <string>
#include <vector>

namespace {

using namespace notedit::svg;
using namespace notedit::icons;

class TempSvgDirFixture : public ::testing::Test {
  protected:
    void SetUp() override {
        const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
        dir_ = std::filesystem::temp_directory_path() /
               ("notedit_svg_test_" + std::string(info->test_suite_name()) + "_" + info->name());
        std::error_code ec;
        std::filesystem::remove_all(dir_, ec);
        std::filesystem::create_directories(dir_, ec);
    }

    void TearDown() override {
        std::error_code ec;
        std::filesystem::remove_all(dir_, ec);
    }

    std::filesystem::path dir_;
};

std::string make_sample_svg(int w, int h, std::string_view body) {
    return "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 " + std::to_string(w) + " " +
           std::to_string(h) + "\">" + std::string(body) + "</svg>";
}

TEST(SvgParserTest, ParsesColorsAndRejectsInvalid) {
    const auto none_p = parse_svg_color(" none ");
    ASSERT_TRUE(none_p.has_value());
    EXPECT_TRUE(none_p->is_none());

    const auto short_hex = parse_svg_color("#1aF");
    ASSERT_TRUE(short_hex.has_value());
    EXPECT_TRUE(short_hex->is_color());
    EXPECT_EQ(short_hex->color, (SvgColor{0x11, 0xAA, 0xFF, 255}));

    const auto full_hex = parse_svg_color("#334155");
    ASSERT_TRUE(full_hex.has_value());
    EXPECT_EQ(full_hex->color, (SvgColor{0x33, 0x41, 0x55, 255}));

    const auto alpha_hex = parse_svg_color("#2563EB80");
    ASSERT_TRUE(alpha_hex.has_value());
    EXPECT_EQ(alpha_hex->color, (SvgColor{0x25, 0x63, 0xEB, 0x80}));

    EXPECT_FALSE(parse_svg_color("").has_value());
    EXPECT_FALSE(parse_svg_color("#12").has_value());
    EXPECT_FALSE(parse_svg_color("#GGGGGG").has_value());
    EXPECT_FALSE(parse_svg_color("currentColor").has_value());
    EXPECT_FALSE(parse_svg_color("red").has_value());
}

TEST(SvgParserTest, ParsesTransformsAndComposesLeftToRight) {
    const auto empty_t = parse_svg_transform("   ");
    ASSERT_TRUE(empty_t.has_value());
    EXPECT_TRUE(empty_t->is_identity());

    const auto chained = parse_svg_transform("translate(10, 20) scale(2)");
    ASSERT_TRUE(chained.has_value());
    const auto [x1, y1] = chained->apply(3.0, 4.0);
    EXPECT_NEAR(x1, 16.0, 1e-9);
    EXPECT_NEAR(y1, 28.0, 1e-9);

    const auto rot = parse_svg_transform("rotate(90, 10, 10)");
    ASSERT_TRUE(rot.has_value());
    const auto [rx, ry] = rot->apply(15.0, 10.0);
    EXPECT_NEAR(rx, 10.0, 1e-9);
    EXPECT_NEAR(ry, 15.0, 1e-9);

    const auto mat = parse_svg_transform("matrix(1 0 0 1 -4 6)");
    ASSERT_TRUE(mat.has_value());
    const auto [mx, my] = mat->apply(5.0, 5.0);
    EXPECT_NEAR(mx, 1.0, 1e-9);
    EXPECT_NEAR(my, 11.0, 1e-9);

    EXPECT_FALSE(parse_svg_transform("translate()").has_value());
    EXPECT_FALSE(parse_svg_transform("bogus(1, 2)").has_value());
    EXPECT_FALSE(parse_svg_transform("scale(2").has_value());
}

TEST(SvgParserTest, ParsesAllPathCommandsIncludingRelativeQuadraticAndArcs) {
    // Move, implicit LineTo, relative h/v, packed numbers, Close
    const auto basic = parse_svg_path_data("M2-3 10 4h5v-2l-3 1Z");
    ASSERT_TRUE(basic.has_value());
    ASSERT_EQ(basic->size(), 6U);
    EXPECT_EQ((*basic)[0].type, SvgPathCmd::Type::MoveTo);
    EXPECT_NEAR((*basic)[0].x, 2.0, 1e-9);
    EXPECT_NEAR((*basic)[0].y, -3.0, 1e-9);
    EXPECT_EQ((*basic)[1].type, SvgPathCmd::Type::LineTo);
    EXPECT_NEAR((*basic)[1].x, 10.0, 1e-9);
    EXPECT_NEAR((*basic)[1].y, 4.0, 1e-9);
    EXPECT_NEAR((*basic)[2].x, 15.0, 1e-9);
    EXPECT_NEAR((*basic)[2].y, 4.0, 1e-9);
    EXPECT_NEAR((*basic)[3].x, 15.0, 1e-9);
    EXPECT_NEAR((*basic)[3].y, 2.0, 1e-9);
    EXPECT_NEAR((*basic)[4].x, 12.0, 1e-9);
    EXPECT_NEAR((*basic)[4].y, 3.0, 1e-9);
    EXPECT_EQ((*basic)[5].type, SvgPathCmd::Type::Close);
}

TEST(SvgParserTest, ConvertsQuadraticAndCubicSmoothAndArcsToCubic) {
    // Quadratic + smooth quadratic T: P0=(0,0), Q1=(3,6), P2=(6,0) -> T(12,0) reflects Q1=(9,-6)
    const auto quad = parse_svg_path_data("M0 0Q3 6 6 0T12 0");
    ASSERT_TRUE(quad.has_value());
    ASSERT_EQ(quad->size(), 3U);
    EXPECT_EQ((*quad)[1].type, SvgPathCmd::Type::CubicTo);
    EXPECT_NEAR((*quad)[1].x1, 2.0, 1e-9);
    EXPECT_NEAR((*quad)[1].y1, 4.0, 1e-9);
    EXPECT_NEAR((*quad)[1].x2, 4.0, 1e-9);
    EXPECT_NEAR((*quad)[1].y2, 4.0, 1e-9);
    EXPECT_NEAR((*quad)[1].x, 6.0, 1e-9);
    EXPECT_NEAR((*quad)[1].y, 0.0, 1e-9);

    EXPECT_EQ((*quad)[2].type, SvgPathCmd::Type::CubicTo);
    EXPECT_NEAR((*quad)[2].x1, 8.0, 1e-9);
    EXPECT_NEAR((*quad)[2].y1, -4.0, 1e-9);
    EXPECT_NEAR((*quad)[2].x2, 10.0, 1e-9);
    EXPECT_NEAR((*quad)[2].y2, -4.0, 1e-9);
    EXPECT_NEAR((*quad)[2].x, 12.0, 1e-9);
    EXPECT_NEAR((*quad)[2].y, 0.0, 1e-9);

    // Cubic + smooth cubic S
    const auto cubic = parse_svg_path_data("M0 0 C1 2 3 4 5 0 S9 -4 10 0");
    ASSERT_TRUE(cubic.has_value());
    ASSERT_EQ(cubic->size(), 3U);
    EXPECT_EQ((*cubic)[2].type, SvgPathCmd::Type::CubicTo);
    EXPECT_NEAR((*cubic)[2].x1, 7.0, 1e-9);
    EXPECT_NEAR((*cubic)[2].y1, -4.0, 1e-9);
    EXPECT_NEAR((*cubic)[2].x2, 9.0, 1e-9);
    EXPECT_NEAR((*cubic)[2].y2, -4.0, 1e-9);

    // Packed arc flags: A10 10 0 0120 10 (large_arc=0, sweep=1, x=20, y=10)
    const auto arc = parse_svg_path_data("M10 0 A10 10 0 0120 10");
    ASSERT_TRUE(arc.has_value());
    ASSERT_EQ(arc->size(), 2U);
    EXPECT_EQ((*arc)[1].type, SvgPathCmd::Type::CubicTo);
    EXPECT_NEAR((*arc)[1].x, 20.0, 1e-6);
    EXPECT_NEAR((*arc)[1].y, 10.0, 1e-6);

    // Semicircle splits into at least 2 cubic segments
    const auto semi = parse_svg_path_data("M0 10 a10 10 0 1 1 20 0");
    ASSERT_TRUE(semi.has_value());
    ASSERT_GE(semi->size(), 3U);
    EXPECT_NEAR(semi->back().x, 20.0, 1e-6);
    EXPECT_NEAR(semi->back().y, 10.0, 1e-6);

    // Invalid paths
    EXPECT_FALSE(parse_svg_path_data("L10 10").has_value());
    EXPECT_FALSE(parse_svg_path_data("M10").has_value());
    EXPECT_FALSE(parse_svg_path_data("M0 0 X10 10").has_value());
    EXPECT_FALSE(parse_svg_path_data("M0 0 A10 10 0 2 1 10 10").has_value());
}

TEST(SvgParserTest, ParsesAllPrimitivesAndGroupInheritance) {
    const std::string svg = R"svg(<?xml version="1.0" encoding="UTF-8"?>
<!-- test icon -->
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="#334155"
     stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round">
  <g opacity="0.5" transform="translate(2, 3)" fill="#2563EB" fill-opacity="0.14">
    <rect id="r1" x="1" y="2" width="10" height="8" rx="2"/>
    <g transform="scale(2)" stroke="#0EA5E9" opacity="0.5">
      <circle cx="3" cy="4" r="1.5"/>
    </g>
  </g>
  <ellipse cx="12" cy="12" rx="5" ry="3"/>
  <line x1="2" y1="2" x2="20" y2="20"/>
  <polyline points="2 18 6 14 10 18"/>
  <polygon points="12,2 20,10 12,18" fill-rule="evenodd"/>
  <path d="M4 12h16"/>
</svg>)svg";

    const auto res = parse_svg(svg);
    ASSERT_TRUE(res.ok) << res.error;
    EXPECT_TRUE(res.document.has_view_box);
    EXPECT_EQ(res.document.view_box, (SvgViewBox{0.0, 0.0, 24.0, 24.0}));
    ASSERT_EQ(res.document.elements.size(), 7U);

    // Element 0: <rect> inside outer <g>
    const auto& r1 = res.document.elements[0];
    EXPECT_EQ(r1.id, "r1");
    EXPECT_TRUE(std::holds_alternative<SvgRectShape>(r1.shape));
    const auto& rect = std::get<SvgRectShape>(r1.shape);
    EXPECT_DOUBLE_EQ(rect.rx, 2.0);
    EXPECT_DOUBLE_EQ(rect.ry, 2.0);
    EXPECT_NEAR(r1.style.opacity, 0.5, 1e-9);
    EXPECT_NEAR(r1.style.fill_opacity, 0.14, 1e-9);
    EXPECT_EQ(r1.style.stroke.color, (SvgColor{0x33, 0x41, 0x55, 255}));
    EXPECT_EQ(r1.style.fill.color, (SvgColor{0x25, 0x63, 0xEB, 255}));
    EXPECT_EQ(r1.style.stroke_linecap, SvgLineCap::Round);
    EXPECT_EQ(r1.style.stroke_linejoin, SvgLineJoin::Round);
    const auto [tx, ty] = r1.transform.apply(1.0, 2.0);
    EXPECT_NEAR(tx, 3.0, 1e-9);
    EXPECT_NEAR(ty, 5.0, 1e-9);

    // Element 1: <circle> inside nested <g> (opacity 0.5 * 0.5 = 0.25, transform translate(2,3)*scale(2))
    const auto& c1 = res.document.elements[1];
    EXPECT_TRUE(std::holds_alternative<SvgCircleShape>(c1.shape));
    EXPECT_NEAR(c1.style.opacity, 0.25, 1e-9);
    EXPECT_EQ(c1.style.stroke.color, (SvgColor{0x0E, 0xA5, 0xE9, 255}));
    const auto [cx, cy] = c1.transform.apply(3.0, 4.0);
    EXPECT_NEAR(cx, 8.0, 1e-9);
    EXPECT_NEAR(cy, 11.0, 1e-9);

    // Elements 2..6
    EXPECT_TRUE(std::holds_alternative<SvgEllipseShape>(res.document.elements[2].shape));
    EXPECT_TRUE(std::holds_alternative<SvgLineShape>(res.document.elements[3].shape));
    EXPECT_TRUE(std::holds_alternative<SvgPolyShape>(res.document.elements[4].shape));
    EXPECT_FALSE(std::get<SvgPolyShape>(res.document.elements[4].shape).closed);
    EXPECT_TRUE(std::holds_alternative<SvgPolyShape>(res.document.elements[5].shape));
    EXPECT_TRUE(std::get<SvgPolyShape>(res.document.elements[5].shape).closed);
    EXPECT_EQ(res.document.elements[5].style.fill_rule, SvgFillRule::EvenOdd);
    EXPECT_TRUE(std::holds_alternative<SvgPathShape>(res.document.elements[6].shape));
}

TEST(SvgParserTest, RejectsInvalidSvgInputs) {
    EXPECT_FALSE(parse_svg("").ok);
    EXPECT_FALSE(parse_svg("not xml at all").ok);
    EXPECT_FALSE(parse_svg("<div><rect width='10' height='10'/></div>").ok);
    EXPECT_FALSE(parse_svg("<svg viewBox='0 0 -10 24'><rect width='10' height='10'/></svg>").ok);
    EXPECT_FALSE(parse_svg("<svg viewBox='0 0 24 24'><g><rect width='10' height='10'/></svg>").ok);
    EXPECT_FALSE(parse_svg("<svg viewBox='0 0 24 24'><circle cx='12' cy='12' r='-1'/></svg>").ok);
    EXPECT_FALSE(parse_svg("<svg viewBox='0 0 24 24'><path d='L 0 0'/></svg>").ok);
    EXPECT_FALSE(
        parse_svg("<svg viewBox='0 0 24 24'><rect width='10' height='10' fill='bad'/></svg>").ok);
}

TEST(IconPackTest, CatalogMatchesResourceIdsAndValidatesRules) {
    const auto& cat = icon_catalog();
    EXPECT_EQ(cat.size(), 42U);
    EXPECT_EQ(kIconCount, 42U);

    std::set<std::string_view> keys;
    std::set<std::string_view> filenames;
    std::set<int> res_ids;
    for (std::size_t i = 0; i < cat.size(); ++i) {
        EXPECT_EQ(static_cast<std::size_t>(cat[i].id), i);
        EXPECT_EQ(cat[i].resource_id, IDR_SVG_APP + static_cast<int>(i));
        EXPECT_TRUE(keys.insert(cat[i].key).second);
        EXPECT_TRUE(filenames.insert(cat[i].filename).second);
        EXPECT_TRUE(res_ids.insert(cat[i].resource_id).second);
        EXPECT_EQ(icon_spec(cat[i].id).key, cat[i].key);
        const auto found = find_icon_by_key(cat[i].key);
        ASSERT_TRUE(found.has_value());
        EXPECT_EQ(found->resource_id, cat[i].resource_id);
    }
    EXPECT_EQ(icon_spec(IconId::App).resource_id, IDR_SVG_APP);
    EXPECT_EQ(icon_spec(IconId::ZoomOut).resource_id, IDR_SVG_ZOOM_OUT);
    EXPECT_EQ(icon_spec(IconId::MacroSave).resource_id, IDR_SVG_MACRO_SAVE);
    EXPECT_FALSE(find_icon_by_key("does_not_exist").has_value());

    const std::string valid_svg =
        make_sample_svg(24, 24, "<path d=\"M4 12h16\" stroke=\"#334155\" stroke-width=\"1.8\"/>");
    EXPECT_TRUE(validate_svg_document(valid_svg).ok);

    EXPECT_FALSE(validate_svg_document("").ok);
    EXPECT_FALSE(validate_svg_document("<svg viewBox=\"0 0 24 24\"></svg>").ok);
    EXPECT_FALSE(validate_svg_document(
                     "<svg viewBox=\"0 0 24 24\"><path d=\"M4 4h16\" stroke=\"currentColor\"/></svg>")
                     .ok);

    const std::string oversized(1024ULL * 1024ULL, ' ');
    EXPECT_FALSE(validate_svg_document(oversized).ok);

    const std::vector<std::string> forbidden_samples = {
        "<svg viewBox=\"0 0 24 24\"><style>.a{}</style><rect width=\"10\" height=\"10\"/></svg>",
        "<svg viewBox=\"0 0 24 24\"><defs></defs><rect width=\"10\" height=\"10\"/></svg>",
        "<svg viewBox=\"0 0 24 24\"><linearGradient id=\"g\"/><rect width=\"10\" height=\"10\"/></svg>",
        "<svg viewBox=\"0 0 24 24\"><radialGradient id=\"g\"/><rect width=\"10\" height=\"10\"/></svg>",
        "<svg viewBox=\"0 0 24 24\"><filter id=\"f\"/><rect width=\"10\" height=\"10\"/></svg>",
        "<svg viewBox=\"0 0 24 24\"><text x=\"0\" y=\"10\">A</text><rect width=\"10\" height=\"10\"/></svg>",
        "<svg viewBox=\"0 0 24 24\"><use href=\"#a\"/><rect width=\"10\" height=\"10\"/></svg>",
        "<svg viewBox=\"0 0 24 24\"><image width=\"4\" height=\"4\"/><rect width=\"10\" height=\"10\"/></svg>",
        "<svg viewBox=\"0 0 24 24\"><clipPath id=\"c\"/><rect width=\"10\" height=\"10\"/></svg>",
        "<svg viewBox=\"0 0 24 24\"><mask id=\"m\"/><rect width=\"10\" height=\"10\"/></svg>",
    };
    for (const auto& bad : forbidden_samples) {
        EXPECT_FALSE(validate_svg_document(bad).ok) << bad;
    }
}

#ifdef NOTEDIT_ASSETS_DIR
TEST_F(TempSvgDirFixture, LoadsValidatesAndRoundTripsRealDiskIconPack) {
    const std::filesystem::path icons_dir = std::filesystem::path(NOTEDIT_ASSETS_DIR) / "icons";
    ASSERT_TRUE(std::filesystem::is_directory(icons_dir)) << icons_dir;

    std::string err;
    const auto pack = load_icon_pack_from_dir(icons_dir, &err);
    ASSERT_TRUE(pack.has_value()) << err;
    EXPECT_EQ(pack->source_dir, icons_dir);

    for (const auto& spec : icon_catalog()) {
        const auto idx = static_cast<std::size_t>(spec.id);
        const auto vr = validate_svg_document(pack->svgs[idx]);
        EXPECT_TRUE(vr.ok) << spec.filename << ": " << vr.error;

        const auto parsed = parse_svg(pack->svgs[idx]);
        ASSERT_TRUE(parsed.ok) << spec.filename << ": " << parsed.error;
        EXPECT_GE(parsed.document.elements.size(), 1U) << spec.filename;
        if (spec.id == IconId::App) {
            EXPECT_EQ(parsed.document.view_box, (SvgViewBox{0.0, 0.0, 64.0, 64.0}))
                << spec.filename;
        } else {
            EXPECT_EQ(parsed.document.view_box, (SvgViewBox{0.0, 0.0, 24.0, 24.0}))
                << spec.filename;
        }
    }

    const std::filesystem::path manifest_path = icons_dir / "manifest.json";
    ASSERT_TRUE(std::filesystem::is_regular_file(manifest_path));
    std::ifstream mifs(manifest_path, std::ios::binary);
    ASSERT_TRUE(mifs.is_open());
    const std::string manifest_text((std::istreambuf_iterator<char>(mifs)),
                                    std::istreambuf_iterator<char>());
    for (const auto& spec : icon_catalog()) {
        EXPECT_NE(manifest_text.find(spec.filename), std::string::npos)
            << "manifest.json missing " << spec.filename;
    }

    const std::filesystem::path roundtrip_dir = dir_ / "exported_pack";
    std::string exp_err;
    ASSERT_TRUE(export_icon_pack(*pack, roundtrip_dir, &exp_err)) << exp_err;

    std::string reload_err;
    const auto reloaded = load_icon_pack_from_dir(roundtrip_dir, &reload_err);
    ASSERT_TRUE(reloaded.has_value()) << reload_err;
    EXPECT_EQ(reloaded->svgs, pack->svgs);
}
#endif

#ifdef _WIN32
TEST(Win32SvgIconsTest, RendersBitmapsIconsTintAndCacheWithGdiplus) {
    IconPack pack;
    pack.name = "synthetic-test";
    pack.version = "1.0.0";
    for (std::size_t i = 0; i < kIconCount; ++i) {
        if (i == static_cast<std::size_t>(IconId::App)) {
            pack.svgs[i] = make_sample_svg(
                64, 64,
                "<rect x=\"6\" y=\"6\" width=\"52\" height=\"52\" rx=\"12\" fill=\"#2563EB\"/>"
                "<path d=\"M20 22l-8 10 8 10\" fill=\"none\" stroke=\"#FFFFFF\" "
                "stroke-width=\"4\" stroke-linecap=\"round\"/>");
        } else {
            pack.svgs[i] = make_sample_svg(
                24, 24,
                "<rect x=\"4\" y=\"4\" width=\"16\" height=\"16\" rx=\"3\" fill=\"#2563EB\" "
                "fill-opacity=\"0.14\" stroke=\"#334155\" stroke-width=\"1.8\"/>");
        }
    }

    notedit::win32::SvgIconRegistry reg;
    ASSERT_TRUE(reg.load_override_pack(pack));
    ASSERT_NE(reg.get_document(IconId::App), nullptr);
    ASSERT_NE(reg.get_document(IconId::FileNew), nullptr);

    const auto bmp = reg.render_bitmap(IconId::FileNew, 32);
    ASSERT_TRUE(static_cast<bool>(bmp));
    BITMAP bm{};
    ASSERT_NE(::GetObjectW(bmp.get(), sizeof(bm), &bm), 0);
    EXPECT_EQ(bm.bmWidth, 32);
    EXPECT_EQ(bm.bmHeight, 32);

    const auto icon = reg.render_icon(IconId::App, 48);
    ASSERT_TRUE(static_cast<bool>(icon));
    ICONINFO ii{};
    ASSERT_TRUE(::GetIconInfo(icon.get(), &ii));
    if (ii.hbmColor != nullptr) {
        ::DeleteObject(ii.hbmColor);
    }
    if (ii.hbmMask != nullptr) {
        ::DeleteObject(ii.hbmMask);
    }

    HBITMAP c1 = reg.cached_bitmap(IconId::FileNew, 24, std::nullopt);
    HBITMAP c2 = reg.cached_bitmap(IconId::FileNew, 24, std::nullopt);
    HBITMAP c3 = reg.cached_bitmap(IconId::FileNew, 24, RGB(0xE6, 0xED, 0xF3));
    EXPECT_NE(c1, nullptr);
    EXPECT_EQ(c1, c2);
    EXPECT_NE(c3, nullptr);
    EXPECT_NE(c1, c3);

    HICON i1 = reg.cached_icon(IconId::App, 32);
    HICON i2 = reg.cached_icon(IconId::App, 32);
    EXPECT_NE(i1, nullptr);
    EXPECT_EQ(i1, i2);

    // Draw into an offscreen 24x24 DIB DC and verify non-background pixels appear
    HDC screen_dc = ::GetDC(nullptr);
    HDC mem_dc = ::CreateCompatibleDC(screen_dc);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = 24;
    bmi.bmiHeader.biHeight = -24;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP dib = ::CreateDIBSection(mem_dc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    ASSERT_NE(dib, nullptr);
    HGDIOBJ old = ::SelectObject(mem_dc, dib);
    std::memset(bits, 0, 24ULL * 24ULL * 4ULL);

    EXPECT_TRUE(reg.draw(mem_dc, IconId::FileNew, RECT{0, 0, 24, 24}, RGB(0xE6, 0xED, 0xF3), 255));

    const auto* pixels = static_cast<const std::uint32_t*>(bits);
    bool any_non_zero = false;
    for (int p = 0; p < 24 * 24; ++p) {
        if (pixels[p] != 0) {
            any_non_zero = true;
            break;
        }
    }
    EXPECT_TRUE(any_non_zero);

    ::SelectObject(mem_dc, old);
    ::DeleteObject(dib);
    ::DeleteDC(mem_dc);
    ::ReleaseDC(nullptr, screen_dc);

    reg.clear_cache();
}
#endif

} // namespace
