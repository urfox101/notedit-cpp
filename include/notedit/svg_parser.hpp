#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace notedit::svg {

struct SvgViewBox {
    double x{0.0};
    double y{0.0};
    double width{24.0};
    double height{24.0};

    bool operator==(const SvgViewBox&) const noexcept = default;
};

struct SvgColor {
    std::uint8_t r{0};
    std::uint8_t g{0};
    std::uint8_t b{0};
    std::uint8_t a{255};

    bool operator==(const SvgColor&) const noexcept = default;
};

struct SvgPaint {
    enum class Kind {
        None,
        Color,
    };

    Kind kind{Kind::None};
    SvgColor color{};

    static constexpr SvgPaint none() noexcept { return SvgPaint{Kind::None, {}}; }
    static constexpr SvgPaint solid(SvgColor c) noexcept { return SvgPaint{Kind::Color, c}; }

    bool is_none() const noexcept { return kind == Kind::None; }
    bool is_color() const noexcept { return kind == Kind::Color; }

    bool operator==(const SvgPaint&) const noexcept = default;
};

enum class SvgLineCap {
    Butt,
    Round,
    Square,
};

enum class SvgLineJoin {
    Miter,
    Round,
    Bevel,
};

enum class SvgFillRule {
    NonZero,
    EvenOdd,
};

struct SvgStyle {
    SvgPaint fill{SvgPaint::solid(SvgColor{0, 0, 0, 255})};
    SvgPaint stroke{SvgPaint::none()};
    double opacity{1.0};
    double fill_opacity{1.0};
    double stroke_opacity{1.0};
    double stroke_width{1.0};
    double stroke_miterlimit{4.0};
    SvgLineCap stroke_linecap{SvgLineCap::Butt};
    SvgLineJoin stroke_linejoin{SvgLineJoin::Miter};
    SvgFillRule fill_rule{SvgFillRule::NonZero};
};

/// 2D affine matrix matching SVG matrix(a, b, c, d, e, f):
///   x' = a*x + c*y + e
///   y' = b*x + d*y + f
struct SvgTransform {
    double a{1.0};
    double b{0.0};
    double c{0.0};
    double d{1.0};
    double e{0.0};
    double f{0.0};

    static constexpr SvgTransform identity() noexcept { return SvgTransform{}; }

    /// Returns (*this) * rhs (applying rhs first, then *this).
    SvgTransform multiplied(const SvgTransform& rhs) const noexcept;

    /// Transforms a 2D point (x, y).
    std::pair<double, double> apply(double x, double y) const noexcept;

    bool is_identity() const noexcept;
    bool operator==(const SvgTransform&) const noexcept = default;
};

struct SvgPathCmd {
    enum class Type {
        MoveTo,
        LineTo,
        CubicTo,
        Close,
    };

    Type type{Type::MoveTo};
    double x1{0.0};
    double y1{0.0};
    double x2{0.0};
    double y2{0.0};
    double x{0.0};
    double y{0.0};
};

struct SvgPathShape {
    std::vector<SvgPathCmd> commands{};
};

struct SvgRectShape {
    double x{0.0};
    double y{0.0};
    double width{0.0};
    double height{0.0};
    double rx{0.0};
    double ry{0.0};
};

struct SvgCircleShape {
    double cx{0.0};
    double cy{0.0};
    double r{0.0};
};

struct SvgEllipseShape {
    double cx{0.0};
    double cy{0.0};
    double rx{0.0};
    double ry{0.0};
};

struct SvgLineShape {
    double x1{0.0};
    double y1{0.0};
    double x2{0.0};
    double y2{0.0};
};

struct SvgPolyShape {
    std::vector<std::pair<double, double>> points{};
    bool closed{false};
};

using SvgShapeVariant = std::variant<SvgPathShape, SvgRectShape, SvgCircleShape, SvgEllipseShape,
                                     SvgLineShape, SvgPolyShape>;

struct SvgElement {
    std::string id{};
    SvgStyle style{};
    SvgTransform transform{};
    SvgShapeVariant shape{};
};

struct SvgDocument {
    SvgViewBox view_box{};
    double width{0.0};
    double height{0.0};
    bool has_view_box{false};
    std::vector<SvgElement> elements{};
};

struct SvgParseResult {
    bool ok{false};
    SvgDocument document{};
    std::string error{};
};

/// Parses an SVG document (supported primitives: path, rect, circle, ellipse, line, polyline,
/// polygon, and nested <g> style/transform inheritance).
SvgParseResult parse_svg(std::string_view svg_text);

/// Parses an SVG paint value: "none", "transparent", "#RGB", "#RGBA", "#RRGGBB", or "#RRGGBBAA".
std::optional<SvgPaint> parse_svg_color(std::string_view value);

/// Parses an SVG path `d` attribute into MoveTo, LineTo, CubicTo, and Close commands.
/// Quadratic Beziers (Q/q/T/t) and elliptical arcs (A/a) are converted to CubicTo commands.
std::optional<std::vector<SvgPathCmd>> parse_svg_path_data(std::string_view d);

/// Parses an SVG `transform` attribute (matrix, translate, scale, rotate, skewX, skewY).
std::optional<SvgTransform> parse_svg_transform(std::string_view value);

} // namespace notedit::svg
