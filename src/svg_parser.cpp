#include "notedit/svg_parser.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <numbers>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace notedit::svg {

namespace {

constexpr int kMaxXmlDepth = 64;

constexpr bool is_xml_space(char ch) noexcept {
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

std::string_view trim_ascii(std::string_view sv) noexcept {
    while (!sv.empty() && is_xml_space(sv.front())) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && is_xml_space(sv.back())) {
        sv.remove_suffix(1);
    }
    return sv;
}

std::string ascii_lower(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (const char ch : sv) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }
    return out;
}

bool iequals_ascii(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

std::optional<int> hex_nibble(char ch) noexcept {
    if (ch >= '0' && ch <= '9') {
        return ch - '0';
    }
    if (ch >= 'a' && ch <= 'f') {
        return 10 + (ch - 'a');
    }
    if (ch >= 'A' && ch <= 'F') {
        return 10 + (ch - 'A');
    }
    return std::nullopt;
}

std::optional<std::uint8_t> hex_byte(char hi, char lo) noexcept {
    const auto h = hex_nibble(hi);
    const auto l = hex_nibble(lo);
    if (!h.has_value() || !l.has_value()) {
        return std::nullopt;
    }
    return static_cast<std::uint8_t>((*h << 4) | *l);
}

std::optional<double> parse_finite_double(std::string_view token) noexcept {
    if (token.empty()) {
        return std::nullopt;
    }
    double val = 0.0;
    const char* begin = token.data();
    const char* end = begin + token.size();
    const auto [ptr, ec] = std::from_chars(begin, end, val);
    if (ec != std::errc{} || ptr != end || !std::isfinite(val)) {
        return std::nullopt;
    }
    return val;
}

/// Scans one SVG number token starting at `pos` according to SVG number grammar:
///   [+-]? (digits ('.' digits*)? | '.' digits) ([eE] [+-]? digits)?
/// Advances `pos` on success.
std::optional<double> scan_svg_number(std::string_view src, std::size_t& pos) noexcept {
    const std::size_t start = pos;
    std::size_t i = pos;
    const std::size_t n = src.size();

    if (i < n && (src[i] == '+' || src[i] == '-')) {
        ++i;
    }

    bool has_digits = false;
    while (i < n && src[i] >= '0' && src[i] <= '9') {
        has_digits = true;
        ++i;
    }

    if (i < n && src[i] == '.') {
        ++i;
        while (i < n && src[i] >= '0' && src[i] <= '9') {
            has_digits = true;
            ++i;
        }
    }

    if (!has_digits) {
        return std::nullopt;
    }

    if (i < n && (src[i] == 'e' || src[i] == 'E')) {
        const std::size_t exp_start = i;
        ++i;
        if (i < n && (src[i] == '+' || src[i] == '-')) {
            ++i;
        }
        bool exp_digits = false;
        while (i < n && src[i] >= '0' && src[i] <= '9') {
            exp_digits = true;
            ++i;
        }
        if (!exp_digits) {
            i = exp_start;
        }
    }

    const auto parsed = parse_finite_double(src.substr(start, i - start));
    if (!parsed.has_value()) {
        return std::nullopt;
    }
    pos = i;
    return parsed;
}

void skip_ws(std::string_view src, std::size_t& pos) noexcept {
    while (pos < src.size() && is_xml_space(src[pos])) {
        ++pos;
    }
}

/// Skips optional comma-whitespace separator (`wsp+ comma? wsp* | comma wsp*`).
/// Sets `saw_comma = true` if a comma was consumed. Returns false on double comma.
bool skip_comma_wsp(std::string_view src, std::size_t& pos, bool& saw_comma) noexcept {
    saw_comma = false;
    skip_ws(src, pos);
    if (pos < src.size() && src[pos] == ',') {
        saw_comma = true;
        ++pos;
        skip_ws(src, pos);
        if (pos < src.size() && src[pos] == ',') {
            return false;
        }
    }
    return true;
}

bool can_start_number(std::string_view src, std::size_t pos) noexcept {
    if (pos >= src.size()) {
        return false;
    }
    const char ch = src[pos];
    if ((ch >= '0' && ch <= '9') || ch == '+' || ch == '-') {
        return true;
    }
    if (ch == '.') {
        return pos + 1 < src.size() && src[pos + 1] >= '0' && src[pos + 1] <= '9';
    }
    return false;
}

std::optional<double> parse_single_number(std::string_view value) noexcept {
    const std::string_view trimmed = trim_ascii(value);
    if (trimmed.empty()) {
        return std::nullopt;
    }
    std::size_t pos = 0;
    const auto num = scan_svg_number(trimmed, pos);
    if (!num.has_value() || pos != trimmed.size()) {
        return std::nullopt;
    }
    return num;
}

std::optional<double> parse_length_px(std::string_view value) noexcept {
    std::string_view trimmed = trim_ascii(value);
    if (trimmed.size() >= 2 && iequals_ascii(trimmed.substr(trimmed.size() - 2), "px")) {
        trimmed.remove_suffix(2);
        trimmed = trim_ascii(trimmed);
    }
    return parse_single_number(trimmed);
}

std::optional<std::vector<double>> parse_number_list(std::string_view value) {
    std::vector<double> nums;
    std::size_t pos = 0;
    skip_ws(value, pos);
    while (pos < value.size()) {
        const auto num = scan_svg_number(value, pos);
        if (!num.has_value()) {
            return std::nullopt;
        }
        nums.push_back(*num);
        bool saw_comma = false;
        if (!skip_comma_wsp(value, pos, saw_comma)) {
            return std::nullopt;
        }
        if (saw_comma && pos >= value.size()) {
            return std::nullopt;
        }
    }
    return nums;
}

double vector_angle(double ux, double uy, double vx, double vy) noexcept {
    const double dot = ux * vx + uy * vy;
    const double cross = ux * vy - uy * vx;
    return std::atan2(cross, dot);
}

/// Converts an SVG elliptical arc from endpoint parameterization to cubic Bezier segments
/// following W3C SVG 1.1 / SVG 2 Implementation Notes F.6.5 and F.6.6.
void append_elliptical_arc(std::vector<SvgPathCmd>& out, double x0, double y0, double rx, double ry,
                           double x_axis_rotation_deg, bool large_arc_flag, bool sweep_flag,
                           double x, double y) {
    if (x0 == x && y0 == y) {
        return;
    }
    rx = std::abs(rx);
    ry = std::abs(ry);
    if (rx == 0.0 || ry == 0.0) {
        out.push_back(SvgPathCmd{SvgPathCmd::Type::LineTo, 0.0, 0.0, 0.0, 0.0, x, y});
        return;
    }

    const double phi = x_axis_rotation_deg * (std::numbers::pi / 180.0);
    const double cos_phi = std::cos(phi);
    const double sin_phi = std::sin(phi);

    const double dx2 = (x0 - x) * 0.5;
    const double dy2 = (y0 - y) * 0.5;
    const double x1p = cos_phi * dx2 + sin_phi * dy2;
    const double y1p = -sin_phi * dx2 + cos_phi * dy2;

    double rx_sq = rx * rx;
    double ry_sq = ry * ry;
    const double x1p_sq = x1p * x1p;
    const double y1p_sq = y1p * y1p;

    const double lambda = x1p_sq / rx_sq + y1p_sq / ry_sq;
    if (lambda > 1.0) {
        const double scale = std::sqrt(lambda);
        rx *= scale;
        ry *= scale;
        rx_sq = rx * rx;
        ry_sq = ry * ry;
    }

    const double denom = rx_sq * y1p_sq + ry_sq * x1p_sq;
    if (denom == 0.0) {
        out.push_back(SvgPathCmd{SvgPathCmd::Type::LineTo, 0.0, 0.0, 0.0, 0.0, x, y});
        return;
    }

    const double numer = std::max(0.0, rx_sq * ry_sq - rx_sq * y1p_sq - ry_sq * x1p_sq);
    const double sign = (large_arc_flag == sweep_flag) ? -1.0 : 1.0;
    const double coef = sign * std::sqrt(numer / denom);
    const double cxp = coef * ((rx * y1p) / ry);
    const double cyp = coef * (-(ry * x1p) / rx);

    const double cx = cos_phi * cxp - sin_phi * cyp + (x0 + x) * 0.5;
    const double cy = sin_phi * cxp + cos_phi * cyp + (y0 + y) * 0.5;

    const double ux = (x1p - cxp) / rx;
    const double uy = (y1p - cyp) / ry;
    const double vx = (-x1p - cxp) / rx;
    const double vy = (-y1p - cyp) / ry;

    const double theta1 = vector_angle(1.0, 0.0, ux, uy);
    double dtheta = vector_angle(ux, uy, vx, vy);
    if (!sweep_flag && dtheta > 0.0) {
        dtheta -= 2.0 * std::numbers::pi;
    } else if (sweep_flag && dtheta < 0.0) {
        dtheta += 2.0 * std::numbers::pi;
    }

    const double max_seg = std::numbers::pi * 0.5;
    const int segments = std::max(1, static_cast<int>(std::ceil(std::abs(dtheta) / max_seg)));
    const double delta = dtheta / static_cast<double>(segments);
    const double alpha = (4.0 / 3.0) * std::tan(delta * 0.25);

    auto map_point = [&](double px, double py) noexcept -> std::pair<double, double> {
        const double sx = rx * px;
        const double sy = ry * py;
        return {cos_phi * sx - sin_phi * sy + cx, sin_phi * sx + cos_phi * sy + cy};
    };

    for (int i = 0; i < segments; ++i) {
        const double t1 = theta1 + static_cast<double>(i) * delta;
        const double t2 = t1 + delta;

        const double cos1 = std::cos(t1);
        const double sin1 = std::sin(t1);
        const double cos2 = std::cos(t2);
        const double sin2 = std::sin(t2);

        const auto [c1x, c1y] = map_point(cos1 - alpha * sin1, sin1 + alpha * cos1);
        const auto [c2x, c2y] = map_point(cos2 + alpha * sin2, sin2 - alpha * cos2);
        const auto [ex, ey] = (i + 1 == segments) ? std::pair<double, double>{x, y}
                                                  : map_point(cos2, sin2);

        out.push_back(SvgPathCmd{SvgPathCmd::Type::CubicTo, c1x, c1y, c2x, c2y, ex, ey});
    }
}

struct XmlAttribute {
    std::string name{};
    std::string value{};
};

std::string decode_xml_entities(std::string_view raw) {
    std::string out;
    out.reserve(raw.size());
    for (std::size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] != '&') {
            out.push_back(raw[i]);
            continue;
        }
        const std::size_t semi = raw.find(';', i + 1);
        if (semi == std::string_view::npos || semi - i > 16) {
            out.push_back(raw[i]);
            continue;
        }
        const std::string_view ent = raw.substr(i + 1, semi - (i + 1));
        if (ent == "lt") {
            out.push_back('<');
        } else if (ent == "gt") {
            out.push_back('>');
        } else if (ent == "amp") {
            out.push_back('&');
        } else if (ent == "quot") {
            out.push_back('"');
        } else if (ent == "apos") {
            out.push_back('\'');
        } else if (ent.size() >= 2 && ent[0] == '#') {
            std::uint32_t cp = 0;
            bool ok = false;
            if (ent.size() >= 3 && (ent[1] == 'x' || ent[1] == 'X')) {
                const auto* b = ent.data() + 2;
                const auto* e = ent.data() + ent.size();
                const auto [ptr, ec] = std::from_chars(b, e, cp, 16);
                ok = (ec == std::errc{} && ptr == e);
            } else {
                const auto* b = ent.data() + 1;
                const auto* e = ent.data() + ent.size();
                const auto [ptr, ec] = std::from_chars(b, e, cp, 10);
                ok = (ec == std::errc{} && ptr == e);
            }
            if (ok && cp > 0 && cp <= 0x10FFFFu) {
                if (cp < 0x80u) {
                    out.push_back(static_cast<char>(cp));
                } else if (cp < 0x800u) {
                    out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
                    out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
                } else if (cp < 0x10000u) {
                    out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
                    out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
                    out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
                } else {
                    out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
                    out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
                    out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
                    out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
                }
            } else {
                out.append(raw.substr(i, semi - i + 1));
            }
        } else {
            out.append(raw.substr(i, semi - i + 1));
        }
        i = semi;
    }
    return out;
}

std::string_view local_xml_name(std::string_view qname) noexcept {
    const std::size_t colon = qname.rfind(':');
    if (colon != std::string_view::npos) {
        return qname.substr(colon + 1);
    }
    return qname;
}

bool apply_style_property(std::string_view name, std::string_view val, SvgStyle& style,
                          std::string& err) {
    if (name == "fill") {
        const auto paint = parse_svg_color(val);
        if (!paint.has_value()) {
            err = "Invalid fill paint: " + std::string(val);
            return false;
        }
        style.fill = *paint;
    } else if (name == "stroke") {
        const auto paint = parse_svg_color(val);
        if (!paint.has_value()) {
            err = "Invalid stroke paint: " + std::string(val);
            return false;
        }
        style.stroke = *paint;
    } else if (name == "opacity") {
        const auto v = parse_single_number(val);
        if (!v.has_value()) {
            err = "Invalid opacity value: " + std::string(val);
            return false;
        }
        style.opacity = std::clamp(style.opacity * std::clamp(*v, 0.0, 1.0), 0.0, 1.0);
    } else if (name == "fill-opacity") {
        const auto v = parse_single_number(val);
        if (!v.has_value()) {
            err = "Invalid fill-opacity value: " + std::string(val);
            return false;
        }
        style.fill_opacity = std::clamp(*v, 0.0, 1.0);
    } else if (name == "stroke-opacity") {
        const auto v = parse_single_number(val);
        if (!v.has_value()) {
            err = "Invalid stroke-opacity value: " + std::string(val);
            return false;
        }
        style.stroke_opacity = std::clamp(*v, 0.0, 1.0);
    } else if (name == "stroke-width") {
        const auto v = parse_length_px(val);
        if (!v.has_value() || *v < 0.0) {
            err = "Invalid stroke-width value: " + std::string(val);
            return false;
        }
        style.stroke_width = *v;
    } else if (name == "stroke-miterlimit") {
        const auto v = parse_single_number(val);
        if (!v.has_value() || *v < 1.0) {
            err = "Invalid stroke-miterlimit value: " + std::string(val);
            return false;
        }
        style.stroke_miterlimit = *v;
    } else if (name == "stroke-linecap") {
        const std::string_view t = trim_ascii(val);
        if (t == "butt") {
            style.stroke_linecap = SvgLineCap::Butt;
        } else if (t == "round") {
            style.stroke_linecap = SvgLineCap::Round;
        } else if (t == "square") {
            style.stroke_linecap = SvgLineCap::Square;
        } else {
            err = "Invalid stroke-linecap value: " + std::string(val);
            return false;
        }
    } else if (name == "stroke-linejoin") {
        const std::string_view t = trim_ascii(val);
        if (t == "miter") {
            style.stroke_linejoin = SvgLineJoin::Miter;
        } else if (t == "round") {
            style.stroke_linejoin = SvgLineJoin::Round;
        } else if (t == "bevel") {
            style.stroke_linejoin = SvgLineJoin::Bevel;
        } else {
            err = "Invalid stroke-linejoin value: " + std::string(val);
            return false;
        }
    } else if (name == "fill-rule") {
        const std::string_view t = trim_ascii(val);
        if (t == "nonzero") {
            style.fill_rule = SvgFillRule::NonZero;
        } else if (t == "evenodd") {
            style.fill_rule = SvgFillRule::EvenOdd;
        } else {
            err = "Invalid fill-rule value: " + std::string(val);
            return false;
        }
    }
    return true;
}

bool apply_inline_style(std::string_view css, SvgStyle& style, std::string& err) {
    std::size_t pos = 0;
    while (pos < css.size()) {
        const std::size_t semi = css.find(';', pos);
        const std::string_view decl =
            trim_ascii(semi == std::string_view::npos ? css.substr(pos) : css.substr(pos, semi - pos));
        pos = (semi == std::string_view::npos) ? css.size() : semi + 1;
        if (decl.empty()) {
            continue;
        }
        const std::size_t colon = decl.find(':');
        if (colon == std::string_view::npos) {
            continue;
        }
        const std::string prop = ascii_lower(trim_ascii(decl.substr(0, colon)));
        const std::string_view val = trim_ascii(decl.substr(colon + 1));
        if (!apply_style_property(prop, val, style, err)) {
            return false;
        }
    }
    return true;
}

const std::string* find_attr(const std::vector<XmlAttribute>& attrs, std::string_view name) noexcept {
    for (const auto& a : attrs) {
        if (a.name == name) {
            return &a.value;
        }
    }
    return nullptr;
}

class SvgXmlParser {
  public:
    explicit SvgXmlParser(std::string_view src) noexcept : src_(src) {}

    SvgParseResult parse() {
        SvgParseResult result;
        if (src_.size() >= 3 && static_cast<unsigned char>(src_[0]) == 0xEF &&
            static_cast<unsigned char>(src_[1]) == 0xBB &&
            static_cast<unsigned char>(src_[2]) == 0xBF) {
            pos_ = 3;
        }

        if (!skip_prolog_and_comments(result.error)) {
            return result;
        }
        if (pos_ >= src_.size() || src_[pos_] != '<') {
            result.error = "Expected <svg> root element";
            return result;
        }

        std::string root_name;
        std::vector<XmlAttribute> root_attrs;
        bool self_closing = false;
        if (!parse_open_tag(root_name, root_attrs, self_closing, result.error)) {
            return result;
        }
        if (local_xml_name(root_name) != "svg") {
            result.error = "Root XML element must be <svg>, got <" + root_name + ">";
            return result;
        }

        SvgStyle root_style;
        SvgTransform root_transform = SvgTransform::identity();
        if (!apply_common_attrs(root_attrs, root_style, root_transform, result.error)) {
            return result;
        }

        double attr_w = 0.0;
        double attr_h = 0.0;
        bool has_w = false;
        bool has_h = false;

        if (const auto* w_attr = find_attr(root_attrs, "width")) {
            const auto v = parse_length_px(*w_attr);
            if (!v.has_value() || *v <= 0.0) {
                result.error = "Invalid <svg> width attribute";
                return result;
            }
            attr_w = *v;
            has_w = true;
        }
        if (const auto* h_attr = find_attr(root_attrs, "height")) {
            const auto v = parse_length_px(*h_attr);
            if (!v.has_value() || *v <= 0.0) {
                result.error = "Invalid <svg> height attribute";
                return result;
            }
            attr_h = *v;
            has_h = true;
        }
        if (const auto* vb_attr = find_attr(root_attrs, "viewBox")) {
            const auto nums = parse_number_list(*vb_attr);
            if (!nums.has_value() || nums->size() != 4 || (*nums)[2] <= 0.0 || (*nums)[3] <= 0.0) {
                result.error = "Invalid <svg> viewBox attribute";
                return result;
            }
            result.document.view_box = SvgViewBox{(*nums)[0], (*nums)[1], (*nums)[2], (*nums)[3]};
            result.document.has_view_box = true;
        } else if (has_w && has_h) {
            result.document.view_box = SvgViewBox{0.0, 0.0, attr_w, attr_h};
        } else {
            result.document.view_box = SvgViewBox{0.0, 0.0, 24.0, 24.0};
        }

        result.document.width = has_w ? attr_w : result.document.view_box.width;
        result.document.height = has_h ? attr_h : result.document.view_box.height;

        if (!self_closing) {
            if (!parse_children(root_name, root_style, root_transform, false, 1, result.document,
                                result.error)) {
                return result;
            }
        }

        if (!skip_prolog_and_comments(result.error)) {
            return result;
        }
        if (pos_ < src_.size()) {
            result.error = "Unexpected trailing content after </svg>";
            return result;
        }

        result.ok = true;
        return result;
    }

  private:
    static bool is_name_start(char ch) noexcept {
        return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || ch == '_' || ch == ':';
    }

    static bool is_name_char(char ch) noexcept {
        return is_name_start(ch) || (ch >= '0' && ch <= '9') || ch == '-' || ch == '.';
    }

    bool starts_with(std::string_view prefix) const noexcept {
        return src_.substr(pos_, prefix.size()) == prefix;
    }

    bool skip_prolog_and_comments(std::string& err) {
        while (pos_ < src_.size()) {
            skip_ws(src_, pos_);
            if (starts_with("<!--")) {
                const std::size_t end = src_.find("-->", pos_ + 4);
                if (end == std::string_view::npos) {
                    err = "Unterminated XML comment";
                    return false;
                }
                pos_ = end + 3;
                continue;
            }
            if (starts_with("<?")) {
                const std::size_t end = src_.find("?>", pos_ + 2);
                if (end == std::string_view::npos) {
                    err = "Unterminated XML processing instruction";
                    return false;
                }
                pos_ = end + 2;
                continue;
            }
            if (starts_with("<!DOCTYPE") || starts_with("<!doctype")) {
                pos_ += 9;
                int bracket_depth = 0;
                bool in_quote = false;
                char quote_char = '\0';
                bool closed = false;
                while (pos_ < src_.size()) {
                    const char ch = src_[pos_++];
                    if (in_quote) {
                        if (ch == quote_char) {
                            in_quote = false;
                        }
                        continue;
                    }
                    if (ch == '"' || ch == '\'') {
                        in_quote = true;
                        quote_char = ch;
                    } else if (ch == '[') {
                        ++bracket_depth;
                    } else if (ch == ']' && bracket_depth > 0) {
                        --bracket_depth;
                    } else if (ch == '>' && bracket_depth == 0) {
                        closed = true;
                        break;
                    }
                }
                if (!closed) {
                    err = "Unterminated DOCTYPE declaration";
                    return false;
                }
                continue;
            }
            break;
        }
        return true;
    }

    std::string_view read_name() noexcept {
        const std::size_t start = pos_;
        if (pos_ < src_.size() && is_name_start(src_[pos_])) {
            ++pos_;
            while (pos_ < src_.size() && is_name_char(src_[pos_])) {
                ++pos_;
            }
        }
        return src_.substr(start, pos_ - start);
    }

    bool parse_open_tag(std::string& tag_name, std::vector<XmlAttribute>& attrs, bool& self_closing,
                        std::string& err) {
        if (pos_ >= src_.size() || src_[pos_] != '<') {
            err = "Expected '<'";
            return false;
        }
        ++pos_;
        const std::string_view name_sv = read_name();
        if (name_sv.empty()) {
            err = "Expected XML tag name after '<'";
            return false;
        }
        tag_name.assign(name_sv);
        attrs.clear();
        self_closing = false;

        while (pos_ < src_.size()) {
            const bool had_ws = (pos_ < src_.size() && is_xml_space(src_[pos_]));
            skip_ws(src_, pos_);
            if (starts_with("/>")) {
                pos_ += 2;
                self_closing = true;
                return true;
            }
            if (pos_ < src_.size() && src_[pos_] == '>') {
                ++pos_;
                return true;
            }
            if (!had_ws) {
                err = "Expected whitespace before attribute in <" + tag_name + ">";
                return false;
            }
            const std::string_view attr_name = read_name();
            if (attr_name.empty()) {
                err = "Invalid attribute name in <" + tag_name + ">";
                return false;
            }
            skip_ws(src_, pos_);
            if (pos_ >= src_.size() || src_[pos_] != '=') {
                err = "Expected '=' after attribute '" + std::string(attr_name) + "'";
                return false;
            }
            ++pos_;
            skip_ws(src_, pos_);
            if (pos_ >= src_.size() || (src_[pos_] != '"' && src_[pos_] != '\'')) {
                err = "Expected quoted value for attribute '" + std::string(attr_name) + "'";
                return false;
            }
            const char quote = src_[pos_++];
            const std::size_t val_start = pos_;
            const std::size_t val_end = src_.find(quote, pos_);
            if (val_end == std::string_view::npos) {
                err = "Unterminated attribute value for '" + std::string(attr_name) + "'";
                return false;
            }
            pos_ = val_end + 1;
            attrs.push_back(XmlAttribute{std::string(attr_name),
                                         decode_xml_entities(src_.substr(val_start, val_end - val_start))});
        }

        err = "Unterminated start tag <" + tag_name + ">";
        return false;
    }

    static bool apply_common_attrs(const std::vector<XmlAttribute>& attrs, SvgStyle& style,
                                   SvgTransform& transform, std::string& err) {
        const std::string* inline_style = nullptr;
        for (const auto& a : attrs) {
            if (a.name == "style") {
                inline_style = &a.value;
            } else if (a.name == "transform") {
                const auto parsed = parse_svg_transform(a.value);
                if (!parsed.has_value()) {
                    err = "Invalid transform attribute: " + a.value;
                    return false;
                }
                transform = transform.multiplied(*parsed);
            } else if (a.name == "fill" || a.name == "stroke" || a.name == "opacity" ||
                       a.name == "fill-opacity" || a.name == "stroke-opacity" ||
                       a.name == "stroke-width" || a.name == "stroke-miterlimit" ||
                       a.name == "stroke-linecap" || a.name == "stroke-linejoin" ||
                       a.name == "fill-rule") {
                if (!apply_style_property(a.name, a.value, style, err)) {
                    return false;
                }
            }
        }
        if (inline_style != nullptr) {
            if (!apply_inline_style(*inline_style, style, err)) {
                return false;
            }
        }
        return true;
    }

    static std::optional<double> read_attr_double(const std::vector<XmlAttribute>& attrs,
                                                  std::string_view name, double default_val,
                                                  bool& ok, std::string& err) {
        const auto* val = find_attr(attrs, name);
        if (val == nullptr) {
            return default_val;
        }
        const auto parsed = parse_length_px(*val);
        if (!parsed.has_value()) {
            ok = false;
            err = "Invalid numeric attribute '" + std::string(name) + "': " + *val;
            return std::nullopt;
        }
        return *parsed;
    }

    bool parse_children(const std::string& expected_close, const SvgStyle& parent_style,
                        const SvgTransform& parent_transform, bool skip_subtree, int depth,
                        SvgDocument& doc, std::string& err) {
        if (depth > kMaxXmlDepth) {
            err = "Maximum XML nesting depth exceeded";
            return false;
        }

        while (pos_ < src_.size()) {
            // Skip character data / whitespace / CDATA / comments between child tags.
            while (pos_ < src_.size()) {
                if (starts_with("<!--")) {
                    const std::size_t end = src_.find("-->", pos_ + 4);
                    if (end == std::string_view::npos) {
                        err = "Unterminated XML comment";
                        return false;
                    }
                    pos_ = end + 3;
                    continue;
                }
                if (starts_with("<![CDATA[")) {
                    const std::size_t end = src_.find("]]>", pos_ + 9);
                    if (end == std::string_view::npos) {
                        err = "Unterminated CDATA section";
                        return false;
                    }
                    pos_ = end + 3;
                    continue;
                }
                if (starts_with("<?")) {
                    const std::size_t end = src_.find("?>", pos_ + 2);
                    if (end == std::string_view::npos) {
                        err = "Unterminated XML processing instruction";
                        return false;
                    }
                    pos_ = end + 2;
                    continue;
                }
                if (src_[pos_] == '<') {
                    break;
                }
                ++pos_;
            }

            if (pos_ >= src_.size()) {
                err = "Unexpected end of SVG before </" + expected_close + ">";
                return false;
            }

            if (starts_with("</")) {
                pos_ += 2;
                const std::string_view close_name = read_name();
                skip_ws(src_, pos_);
                if (pos_ >= src_.size() || src_[pos_] != '>') {
                    err = "Malformed closing tag </" + std::string(close_name) + ">";
                    return false;
                }
                ++pos_;
                if (close_name != expected_close) {
                    err = "Mismatched closing tag </" + std::string(close_name) +
                          ">, expected </" + expected_close + ">";
                    return false;
                }
                return true;
            }

            std::string tag_name;
            std::vector<XmlAttribute> attrs;
            bool self_closing = false;
            if (!parse_open_tag(tag_name, attrs, self_closing, err)) {
                return false;
            }

            const std::string_view lname = local_xml_name(tag_name);
            const bool is_hidden = [&]() {
                if (const auto* disp = find_attr(attrs, "display")) {
                    if (trim_ascii(*disp) == "none") {
                        return true;
                    }
                }
                if (const auto* vis = find_attr(attrs, "visibility")) {
                    const auto t = trim_ascii(*vis);
                    if (t == "hidden" || t == "collapse") {
                        return true;
                    }
                }
                return false;
            }();

            const bool child_skip = skip_subtree || is_hidden;

            if (lname == "g") {
                SvgStyle grp_style = parent_style;
                SvgTransform grp_transform = parent_transform;
                if (!child_skip && !apply_common_attrs(attrs, grp_style, grp_transform, err)) {
                    return false;
                }
                if (!self_closing) {
                    if (!parse_children(tag_name, grp_style, grp_transform, child_skip, depth + 1,
                                        doc, err)) {
                        return false;
                    }
                }
                continue;
            }

            const bool is_shape = (lname == "path" || lname == "rect" || lname == "circle" ||
                                   lname == "ellipse" || lname == "line" || lname == "polyline" ||
                                   lname == "polygon");

            if (!child_skip && is_shape) {
                SvgStyle elem_style = parent_style;
                SvgTransform elem_transform = parent_transform;
                if (!apply_common_attrs(attrs, elem_style, elem_transform, err)) {
                    return false;
                }

                SvgElement elem;
                if (const auto* id_attr = find_attr(attrs, "id")) {
                    elem.id = *id_attr;
                }
                elem.style = elem_style;
                elem.transform = elem_transform;

                bool ok = true;
                if (lname == "path") {
                    const auto* d = find_attr(attrs, "d");
                    if (d == nullptr) {
                        err = "<path> missing 'd' attribute";
                        return false;
                    }
                    const auto cmds = parse_svg_path_data(*d);
                    if (!cmds.has_value()) {
                        err = "Invalid <path> 'd' attribute";
                        return false;
                    }
                    elem.shape = SvgPathShape{*cmds};
                } else if (lname == "rect") {
                    const auto x = read_attr_double(attrs, "x", 0.0, ok, err);
                    const auto y = read_attr_double(attrs, "y", 0.0, ok, err);
                    const auto w = read_attr_double(attrs, "width", 0.0, ok, err);
                    const auto h = read_attr_double(attrs, "height", 0.0, ok, err);
                    const bool has_rx = find_attr(attrs, "rx") != nullptr;
                    const bool has_ry = find_attr(attrs, "ry") != nullptr;
                    auto rx = read_attr_double(attrs, "rx", 0.0, ok, err);
                    auto ry = read_attr_double(attrs, "ry", 0.0, ok, err);
                    if (!ok) {
                        return false;
                    }
                    if (*w < 0.0 || *h < 0.0 || *rx < 0.0 || *ry < 0.0) {
                        err = "<rect> dimensions and radii must be non-negative";
                        return false;
                    }
                    double eff_rx = *rx;
                    double eff_ry = *ry;
                    if (has_rx && !has_ry) {
                        eff_ry = eff_rx;
                    } else if (has_ry && !has_rx) {
                        eff_rx = eff_ry;
                    }
                    eff_rx = std::min(eff_rx, *w * 0.5);
                    eff_ry = std::min(eff_ry, *h * 0.5);
                    elem.shape = SvgRectShape{*x, *y, *w, *h, eff_rx, eff_ry};
                } else if (lname == "circle") {
                    const auto cx = read_attr_double(attrs, "cx", 0.0, ok, err);
                    const auto cy = read_attr_double(attrs, "cy", 0.0, ok, err);
                    const auto r = read_attr_double(attrs, "r", 0.0, ok, err);
                    if (!ok) {
                        return false;
                    }
                    if (*r < 0.0) {
                        err = "<circle> radius must be non-negative";
                        return false;
                    }
                    elem.shape = SvgCircleShape{*cx, *cy, *r};
                } else if (lname == "ellipse") {
                    const auto cx = read_attr_double(attrs, "cx", 0.0, ok, err);
                    const auto cy = read_attr_double(attrs, "cy", 0.0, ok, err);
                    const auto rx = read_attr_double(attrs, "rx", 0.0, ok, err);
                    const auto ry = read_attr_double(attrs, "ry", 0.0, ok, err);
                    if (!ok) {
                        return false;
                    }
                    if (*rx < 0.0 || *ry < 0.0) {
                        err = "<ellipse> radii must be non-negative";
                        return false;
                    }
                    elem.shape = SvgEllipseShape{*cx, *cy, *rx, *ry};
                } else if (lname == "line") {
                    const auto x1 = read_attr_double(attrs, "x1", 0.0, ok, err);
                    const auto y1 = read_attr_double(attrs, "y1", 0.0, ok, err);
                    const auto x2 = read_attr_double(attrs, "x2", 0.0, ok, err);
                    const auto y2 = read_attr_double(attrs, "y2", 0.0, ok, err);
                    if (!ok) {
                        return false;
                    }
                    elem.shape = SvgLineShape{*x1, *y1, *x2, *y2};
                } else {
                    const bool closed = (lname == "polygon");
                    const auto* pts_attr = find_attr(attrs, "points");
                    if (pts_attr == nullptr) {
                        err = "<" + std::string(lname) + "> missing 'points' attribute";
                        return false;
                    }
                    const auto nums = parse_number_list(*pts_attr);
                    if (!nums.has_value()) {
                        err = "Invalid 'points' attribute on <" + std::string(lname) + ">";
                        return false;
                    }
                    SvgPolyShape poly;
                    poly.closed = closed;
                    const std::size_t pairs = nums->size() / 2;
                    poly.points.reserve(pairs);
                    for (std::size_t i = 0; i + 1 < nums->size(); i += 2) {
                        poly.points.emplace_back((*nums)[i], (*nums)[i + 1]);
                    }
                    elem.shape = std::move(poly);
                }

                doc.elements.push_back(std::move(elem));
            }

            if (!self_closing) {
                const bool recurse_skip = child_skip || !is_shape;
                if (!parse_children(tag_name, parent_style, parent_transform, recurse_skip,
                                    depth + 1, doc, err)) {
                    return false;
                }
            }
        }

        err = "Unexpected end of SVG document";
        return false;
    }

    std::string_view src_;
    std::size_t pos_{0};
};

} // namespace

SvgTransform SvgTransform::multiplied(const SvgTransform& rhs) const noexcept {
    return SvgTransform{
        a * rhs.a + c * rhs.b,
        b * rhs.a + d * rhs.b,
        a * rhs.c + c * rhs.d,
        b * rhs.c + d * rhs.d,
        a * rhs.e + c * rhs.f + e,
        b * rhs.e + d * rhs.f + f,
    };
}

std::pair<double, double> SvgTransform::apply(double x, double y) const noexcept {
    return {a * x + c * y + e, b * x + d * y + f};
}

bool SvgTransform::is_identity() const noexcept {
    constexpr double kEps = 1e-12;
    return std::abs(a - 1.0) <= kEps && std::abs(b) <= kEps && std::abs(c) <= kEps &&
           std::abs(d - 1.0) <= kEps && std::abs(e) <= kEps && std::abs(f) <= kEps;
}

std::optional<SvgPaint> parse_svg_color(std::string_view value) {
    const std::string_view trimmed = trim_ascii(value);
    if (trimmed.empty()) {
        return std::nullopt;
    }
    if (iequals_ascii(trimmed, "none")) {
        return SvgPaint::none();
    }
    if (iequals_ascii(trimmed, "transparent")) {
        return SvgPaint::solid(SvgColor{0, 0, 0, 0});
    }
    if (trimmed.front() != '#') {
        return std::nullopt;
    }

    if (trimmed.size() == 4 || trimmed.size() == 5) {
        const auto r = hex_nibble(trimmed[1]);
        const auto g = hex_nibble(trimmed[2]);
        const auto b = hex_nibble(trimmed[3]);
        if (!r.has_value() || !g.has_value() || !b.has_value()) {
            return std::nullopt;
        }
        std::uint8_t a = 255;
        if (trimmed.size() == 5) {
            const auto an = hex_nibble(trimmed[4]);
            if (!an.has_value()) {
                return std::nullopt;
            }
            a = static_cast<std::uint8_t>(*an * 17);
        }
        return SvgPaint::solid(SvgColor{static_cast<std::uint8_t>(*r * 17),
                                        static_cast<std::uint8_t>(*g * 17),
                                        static_cast<std::uint8_t>(*b * 17), a});
    }

    if (trimmed.size() == 7 || trimmed.size() == 9) {
        const auto r = hex_byte(trimmed[1], trimmed[2]);
        const auto g = hex_byte(trimmed[3], trimmed[4]);
        const auto b = hex_byte(trimmed[5], trimmed[6]);
        if (!r.has_value() || !g.has_value() || !b.has_value()) {
            return std::nullopt;
        }
        std::uint8_t a = 255;
        if (trimmed.size() == 9) {
            const auto ab = hex_byte(trimmed[7], trimmed[8]);
            if (!ab.has_value()) {
                return std::nullopt;
            }
            a = *ab;
        }
        return SvgPaint::solid(SvgColor{*r, *g, *b, a});
    }

    return std::nullopt;
}

std::optional<SvgTransform> parse_svg_transform(std::string_view value) {
    SvgTransform total = SvgTransform::identity();
    std::size_t pos = 0;
    skip_ws(value, pos);

    while (pos < value.size()) {
        const std::size_t name_start = pos;
        while (pos < value.size() &&
               ((value[pos] >= 'a' && value[pos] <= 'z') ||
                (value[pos] >= 'A' && value[pos] <= 'Z'))) {
            ++pos;
        }
        const std::string_view fn_name = value.substr(name_start, pos - name_start);
        if (fn_name.empty()) {
            return std::nullopt;
        }
        skip_ws(value, pos);
        if (pos >= value.size() || value[pos] != '(') {
            return std::nullopt;
        }
        ++pos;
        const std::size_t close = value.find(')', pos);
        if (close == std::string_view::npos) {
            return std::nullopt;
        }
        const auto args = parse_number_list(value.substr(pos, close - pos));
        if (!args.has_value()) {
            return std::nullopt;
        }
        pos = close + 1;

        SvgTransform step = SvgTransform::identity();
        if (fn_name == "matrix") {
            if (args->size() != 6) {
                return std::nullopt;
            }
            step = SvgTransform{(*args)[0], (*args)[1], (*args)[2],
                                (*args)[3], (*args)[4], (*args)[5]};
        } else if (fn_name == "translate") {
            if (args->empty() || args->size() > 2) {
                return std::nullopt;
            }
            step.e = (*args)[0];
            step.f = (args->size() == 2) ? (*args)[1] : 0.0;
        } else if (fn_name == "scale") {
            if (args->empty() || args->size() > 2) {
                return std::nullopt;
            }
            step.a = (*args)[0];
            step.d = (args->size() == 2) ? (*args)[1] : (*args)[0];
        } else if (fn_name == "rotate") {
            if (args->size() != 1 && args->size() != 3) {
                return std::nullopt;
            }
            const double rad = (*args)[0] * (std::numbers::pi / 180.0);
            const double cos_a = std::cos(rad);
            const double sin_a = std::sin(rad);
            if (args->size() == 1) {
                step = SvgTransform{cos_a, sin_a, -sin_a, cos_a, 0.0, 0.0};
            } else {
                const double cx = (*args)[1];
                const double cy = (*args)[2];
                const SvgTransform t1{1.0, 0.0, 0.0, 1.0, cx, cy};
                const SvgTransform r{cos_a, sin_a, -sin_a, cos_a, 0.0, 0.0};
                const SvgTransform t2{1.0, 0.0, 0.0, 1.0, -cx, -cy};
                step = t1.multiplied(r).multiplied(t2);
            }
        } else if (fn_name == "skewX") {
            if (args->size() != 1) {
                return std::nullopt;
            }
            step.c = std::tan((*args)[0] * (std::numbers::pi / 180.0));
        } else if (fn_name == "skewY") {
            if (args->size() != 1) {
                return std::nullopt;
            }
            step.b = std::tan((*args)[0] * (std::numbers::pi / 180.0));
        } else {
            return std::nullopt;
        }

        total = total.multiplied(step);
        bool saw_comma = false;
        if (!skip_comma_wsp(value, pos, saw_comma)) {
            return std::nullopt;
        }
        if (saw_comma && pos >= value.size()) {
            return std::nullopt;
        }
    }

    return total;
}

std::optional<std::vector<SvgPathCmd>> parse_svg_path_data(std::string_view d) {
    std::vector<SvgPathCmd> cmds;
    std::size_t pos = 0;
    skip_ws(d, pos);
    if (pos >= d.size()) {
        return cmds;
    }

    double cur_x = 0.0;
    double cur_y = 0.0;
    double start_x = 0.0;
    double start_y = 0.0;
    double last_c2x = 0.0;
    double last_c2y = 0.0;
    double last_qx = 0.0;
    double last_qy = 0.0;
    bool has_subpath = false;
    char prev_cmd = '\0';

    auto read_first_num = [&](std::optional<double>& out) -> bool {
        skip_ws(d, pos);
        out = scan_svg_number(d, pos);
        return out.has_value();
    };

    auto read_next_num = [&](std::optional<double>& out) -> bool {
        bool saw_comma = false;
        if (!skip_comma_wsp(d, pos, saw_comma)) {
            return false;
        }
        out = scan_svg_number(d, pos);
        return out.has_value();
    };

    auto read_arc_flag = [&](bool& flag) -> bool {
        bool saw_comma = false;
        if (!skip_comma_wsp(d, pos, saw_comma)) {
            return false;
        }
        if (pos >= d.size() || (d[pos] != '0' && d[pos] != '1')) {
            return false;
        }
        flag = (d[pos] == '1');
        ++pos;
        return true;
    };

    while (pos < d.size()) {
        skip_ws(d, pos);
        if (pos >= d.size()) {
            break;
        }

        const char cmd = d[pos];
        const bool is_cmd_letter =
            (cmd == 'M' || cmd == 'm' || cmd == 'L' || cmd == 'l' || cmd == 'H' || cmd == 'h' ||
             cmd == 'V' || cmd == 'v' || cmd == 'C' || cmd == 'c' || cmd == 'S' || cmd == 's' ||
             cmd == 'Q' || cmd == 'q' || cmd == 'T' || cmd == 't' || cmd == 'A' || cmd == 'a' ||
             cmd == 'Z' || cmd == 'z');
        if (!is_cmd_letter) {
            return std::nullopt;
        }
        ++pos;

        if (!has_subpath && cmd != 'M' && cmd != 'm') {
            return std::nullopt;
        }

        if (cmd == 'Z' || cmd == 'z') {
            cmds.push_back(SvgPathCmd{SvgPathCmd::Type::Close, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0});
            cur_x = start_x;
            cur_y = start_y;
            prev_cmd = cmd;
            continue;
        }

        char active_cmd = cmd;
        bool first_tuple = true;

        while (true) {
            if (!first_tuple) {
                const std::size_t saved = pos;
                bool saw_comma = false;
                if (!skip_comma_wsp(d, pos, saw_comma)) {
                    return std::nullopt;
                }
                if (!can_start_number(d, pos)) {
                    if (saw_comma) {
                        return std::nullopt;
                    }
                    pos = saved;
                    break;
                }
            }

            std::optional<double> v1, v2, v3, v4, v5, v6;
            auto read_n = [&](std::optional<double>& dst, bool is_first_of_cmd) -> bool {
                return is_first_of_cmd ? read_first_num(dst) : read_next_num(dst);
            };

            const bool rel = (active_cmd >= 'a' && active_cmd <= 'z');
            const double base_x = rel ? cur_x : 0.0;
            const double base_y = rel ? cur_y : 0.0;

            switch (active_cmd) {
            case 'M':
            case 'm': {
                if (!read_n(v1, first_tuple) || !read_next_num(v2)) {
                    return std::nullopt;
                }
                const double nx = base_x + *v1;
                const double ny = base_y + *v2;
                cmds.push_back(SvgPathCmd{SvgPathCmd::Type::MoveTo, 0.0, 0.0, 0.0, 0.0, nx, ny});
                cur_x = nx;
                cur_y = ny;
                start_x = nx;
                start_y = ny;
                has_subpath = true;
                prev_cmd = active_cmd;
                active_cmd = (active_cmd == 'M') ? 'L' : 'l';
                break;
            }
            case 'L':
            case 'l': {
                if (!read_n(v1, first_tuple) || !read_next_num(v2)) {
                    return std::nullopt;
                }
                const double nx = base_x + *v1;
                const double ny = base_y + *v2;
                cmds.push_back(SvgPathCmd{SvgPathCmd::Type::LineTo, 0.0, 0.0, 0.0, 0.0, nx, ny});
                cur_x = nx;
                cur_y = ny;
                prev_cmd = active_cmd;
                break;
            }
            case 'H':
            case 'h': {
                if (!read_n(v1, first_tuple)) {
                    return std::nullopt;
                }
                const double nx = base_x + *v1;
                cmds.push_back(
                    SvgPathCmd{SvgPathCmd::Type::LineTo, 0.0, 0.0, 0.0, 0.0, nx, cur_y});
                cur_x = nx;
                prev_cmd = active_cmd;
                break;
            }
            case 'V':
            case 'v': {
                if (!read_n(v1, first_tuple)) {
                    return std::nullopt;
                }
                const double ny = base_y + *v1;
                cmds.push_back(
                    SvgPathCmd{SvgPathCmd::Type::LineTo, 0.0, 0.0, 0.0, 0.0, cur_x, ny});
                cur_y = ny;
                prev_cmd = active_cmd;
                break;
            }
            case 'C':
            case 'c': {
                if (!read_n(v1, first_tuple) || !read_next_num(v2) || !read_next_num(v3) ||
                    !read_next_num(v4) || !read_next_num(v5) || !read_next_num(v6)) {
                    return std::nullopt;
                }
                const double c1x = base_x + *v1;
                const double c1y = base_y + *v2;
                const double c2x = base_x + *v3;
                const double c2y = base_y + *v4;
                const double nx = base_x + *v5;
                const double ny = base_y + *v6;
                cmds.push_back(
                    SvgPathCmd{SvgPathCmd::Type::CubicTo, c1x, c1y, c2x, c2y, nx, ny});
                last_c2x = c2x;
                last_c2y = c2y;
                cur_x = nx;
                cur_y = ny;
                prev_cmd = active_cmd;
                break;
            }
            case 'S':
            case 's': {
                if (!read_n(v1, first_tuple) || !read_next_num(v2) || !read_next_num(v3) ||
                    !read_next_num(v4)) {
                    return std::nullopt;
                }
                const bool had_cubic =
                    (prev_cmd == 'C' || prev_cmd == 'c' || prev_cmd == 'S' || prev_cmd == 's');
                const double c1x = had_cubic ? (2.0 * cur_x - last_c2x) : cur_x;
                const double c1y = had_cubic ? (2.0 * cur_y - last_c2y) : cur_y;
                const double c2x = base_x + *v1;
                const double c2y = base_y + *v2;
                const double nx = base_x + *v3;
                const double ny = base_y + *v4;
                cmds.push_back(
                    SvgPathCmd{SvgPathCmd::Type::CubicTo, c1x, c1y, c2x, c2y, nx, ny});
                last_c2x = c2x;
                last_c2y = c2y;
                cur_x = nx;
                cur_y = ny;
                prev_cmd = active_cmd;
                break;
            }
            case 'Q':
            case 'q': {
                if (!read_n(v1, first_tuple) || !read_next_num(v2) || !read_next_num(v3) ||
                    !read_next_num(v4)) {
                    return std::nullopt;
                }
                const double qx = base_x + *v1;
                const double qy = base_y + *v2;
                const double nx = base_x + *v3;
                const double ny = base_y + *v4;
                const double c1x = cur_x + (2.0 / 3.0) * (qx - cur_x);
                const double c1y = cur_y + (2.0 / 3.0) * (qy - cur_y);
                const double c2x = nx + (2.0 / 3.0) * (qx - nx);
                const double c2y = ny + (2.0 / 3.0) * (qy - ny);
                cmds.push_back(
                    SvgPathCmd{SvgPathCmd::Type::CubicTo, c1x, c1y, c2x, c2y, nx, ny});
                last_qx = qx;
                last_qy = qy;
                cur_x = nx;
                cur_y = ny;
                prev_cmd = active_cmd;
                break;
            }
            case 'T':
            case 't': {
                if (!read_n(v1, first_tuple) || !read_next_num(v2)) {
                    return std::nullopt;
                }
                const bool had_quad =
                    (prev_cmd == 'Q' || prev_cmd == 'q' || prev_cmd == 'T' || prev_cmd == 't');
                const double qx = had_quad ? (2.0 * cur_x - last_qx) : cur_x;
                const double qy = had_quad ? (2.0 * cur_y - last_qy) : cur_y;
                const double nx = base_x + *v1;
                const double ny = base_y + *v2;
                const double c1x = cur_x + (2.0 / 3.0) * (qx - cur_x);
                const double c1y = cur_y + (2.0 / 3.0) * (qy - cur_y);
                const double c2x = nx + (2.0 / 3.0) * (qx - nx);
                const double c2y = ny + (2.0 / 3.0) * (qy - ny);
                cmds.push_back(
                    SvgPathCmd{SvgPathCmd::Type::CubicTo, c1x, c1y, c2x, c2y, nx, ny});
                last_qx = qx;
                last_qy = qy;
                cur_x = nx;
                cur_y = ny;
                prev_cmd = active_cmd;
                break;
            }
            case 'A':
            case 'a': {
                bool large_arc = false;
                bool sweep = false;
                if (!read_n(v1, first_tuple) || !read_next_num(v2) || !read_next_num(v3) ||
                    !read_arc_flag(large_arc) || !read_arc_flag(sweep) || !read_next_num(v4) ||
                    !read_next_num(v5)) {
                    return std::nullopt;
                }
                const double nx = base_x + *v4;
                const double ny = base_y + *v5;
                append_elliptical_arc(cmds, cur_x, cur_y, *v1, *v2, *v3, large_arc, sweep, nx, ny);
                cur_x = nx;
                cur_y = ny;
                prev_cmd = active_cmd;
                break;
            }
            default:
                return std::nullopt;
            }

            first_tuple = false;
        }
    }

    return cmds;
}

SvgParseResult parse_svg(std::string_view svg_text) {
    if (trim_ascii(svg_text).empty()) {
        return SvgParseResult{false, {}, "SVG input is empty"};
    }
    SvgXmlParser parser(svg_text);
    return parser.parse();
}

} // namespace notedit::svg
