#include "shapes.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace shapes {
namespace {
struct Pct { int x, y; };
struct Shape { const Pct* p; int n; bool closed; };
#define SHAPE(name, ...) const Pct name[] = {__VA_ARGS__}
SHAPE(kLine, {0,0},{100,100});
SHAPE(kRect, {0,0},{100,0},{100,100},{0,100});
SHAPE(kTri, {0,100},{50,0},{100,100});
SHAPE(kRTri, {0,0},{0,100},{100,100});
SHAPE(kDiamond, {50,0},{100,50},{50,100},{0,50});
SHAPE(kPenta, {50,0},{100,38},{81,100},{19,100},{0,38});
SHAPE(kHexa, {50,0},{100,25},{100,75},{50,100},{0,75},{0,25});
SHAPE(kRArrow, {0,25},{50,25},{50,0},{100,50},{50,100},{50,75},{0,75});
SHAPE(kLArrow, {100,25},{50,25},{50,0},{0,50},{50,100},{50,75},{100,75});
SHAPE(kUArrow, {50,0},{100,50},{75,50},{75,100},{25,100},{25,50},{0,50});
SHAPE(kDArrow, {25,0},{75,0},{75,50},{100,50},{50,100},{0,50},{25,50});
SHAPE(kStar4, {50,0},{62,38},{100,50},{62,62},{50,100},{38,62},{0,50},{38,38});
SHAPE(kStar5, {50,0},{62,38},{100,39},{70,62},{81,100},{50,78},{19,100},{30,62},{0,39},{38,38});
SHAPE(kStar6, {50,0},{68,25},{100,25},{84,50},{100,75},{68,75},{50,100},{32,75},{0,75},{16,50},{0,25},{32,25});
SHAPE(kBolt, {0,19},{39,0},{59,28},{52,32},{76,55},{68,59},{100,100},{47,69},{56,64},{24,45},{35,39});
#undef SHAPE
#define S(a, closed) {a, int(sizeof(a) / sizeof(a[0])), closed}
const Shape kShapes[] = {S(kLine, false), S(kRect, true), S(kTri, true), S(kRTri, true), S(kDiamond, true), S(kPenta, true),
    S(kHexa, true), S(kRArrow, true), S(kLArrow, true), S(kUArrow, true), S(kDArrow, true), S(kStar4, true), S(kStar5, true),
    S(kStar6, true), S(kBolt, true)};
#undef S

// Integer vertices: p <= 50 rounds S*p/100 half up; p > 50 mirrors (S - round(S*(100-p)/100)), which only
// differs on exact halves (e.g. h=82: 25% -> 21 but 75% -> 61).
int snap(int size, int p) { return p <= 50 ? (size * p + 50) / 100 : size - (size * (100 - p) + 50) / 100; }

long fdiv(long a, long b) { long q = a / b; return (a % b != 0 && ((a < 0) != (b < 0))) ? q - 1 : q; }
long cdiv(long a, long b) { return -fdiv(-a, b); }

// Edge between points given in 1/100 pixel. Major-axis pixels run from round(start) to round(end) (half down);
// the minor coordinate is the exact line value, ties rounding down.
void frac_line(const Surface& s, long X0, long Y0, long X1, long Y1, uint32_t color) {
    auto put = [&](long x, long y) { if (s.inside(int(x), int(y))) *s.at(int(x), int(y)) = color; };
    const bool xmajor = std::labs(X1 - X0) >= std::labs(Y1 - Y0);
    if (xmajor ? X0 > X1 : Y0 > Y1) { std::swap(X0, X1); std::swap(Y0, Y1); }
    const long A0 = xmajor ? X0 : Y0, A1 = xmajor ? X1 : Y1, B0 = xmajor ? Y0 : X0, B1 = xmajor ? Y1 : X1;
    const long den = A1 - A0;
    for (long a = cdiv(A0 - 50, 100), end = cdiv(A1 - 50, 100); a <= end; ++a) {
        const long d = den ? den : 1, num = den ? B0 * den + (B1 - B0) * (100 * a - A0) : B0;
        const long b = cdiv(num - 50 * d, 100 * d);
        xmajor ? put(a, b) : put(b, a);
    }
}
}  // namespace

std::vector<Pt> vertices(Id id, int x0, int y0, int x1, int y1) {
    if (id >= Id::Oval) return {};
    const Shape& sh = kShapes[int(id)];
    std::vector<Pt> v;
    for (int i = 0; i < sh.n; ++i) v.push_back({x0 + snap(x1 - x0, sh.p[i].x), y0 + snap(y1 - y0, sh.p[i].y)});
    return v;
}

// --- GDI+ path shapes ------------------------------------------------------------------------------------
struct Fp { double x, y; };
// Flatten a cubic Bezier at flatness 0.25 (the constant passed to GdipFlattenPath by FUN_100037340): split at t = 0.5
// until both control points are within 0.25 of the chord. Appends the end points (not p0).
void flatten(Fp p0, Fp p1, Fp p2, Fp p3, std::vector<Fp>& out, int depth = 0) {
    const double dx = p3.x - p0.x, dy = p3.y - p0.y, len = std::hypot(dx, dy);
    auto dist = [&](Fp p) { return len == 0 ? std::hypot(p.x - p0.x, p.y - p0.y) : std::fabs((p.x - p0.x) * dy - (p.y - p0.y) * dx) / len; };
    if (depth > 16 || std::max(dist(p1), dist(p2)) <= 0.25) { out.push_back(p3); return; }
    auto mid = [](Fp a, Fp b) { return Fp{(a.x + b.x) / 2, (a.y + b.y) / 2}; };
    const Fp a = mid(p0, p1), b = mid(p1, p2), c = mid(p2, p3), d = mid(a, b), e = mid(b, c), f = mid(d, e);
    flatten(p0, a, d, f, out, depth + 1);
    flatten(f, e, c, p3, out, depth + 1);
}
// GdipAddPathArcI for a 90 degree sweep (clockwise in y-down space): the quarter of the ellipse in rect (x,y,w,h).
// Appends the arc's start point and its flattened points.
void quarter_arc(double x, double y, double w, double h, int startDeg, std::vector<Fp>& out) {
    const double cx = x + w / 2, cy = y + h / 2, rx = w / 2, ry = h / 2, k = 4.0 / 3.0 * std::tan(M_PI / 8);
    const double a0 = startDeg * M_PI / 180, a1 = (startDeg + 90) * M_PI / 180;
    const Fp p0{cx + rx * std::cos(a0), cy + ry * std::sin(a0)}, p3{cx + rx * std::cos(a1), cy + ry * std::sin(a1)};
    const Fp p1{p0.x - k * rx * std::sin(a0), p0.y + k * ry * std::cos(a0)}, p2{p3.x + k * rx * std::sin(a1), p3.y - k * ry * std::cos(a1)};
    out.push_back(p0);
    flatten(p0, p1, p2, p3, out);
}
// Recovered rasteriser for GDI+ non-antialiased paths (oracle, docs/PLAN.md): coordinates are pixel corners; an edge
// that is x-major gets one pixel per integer x in [ceil(min x), floor(max x)] with y = round_half_up(interpolated y)
// (y-major likewise). Zero-length edges draw nothing.
void seg_line(const Surface& s, Fp a, Fp b, uint32_t color) {
    auto put = [&](long x, long y) { if (s.inside(int(x), int(y))) *s.at(int(x), int(y)) = color; };
    const bool xmajor = std::fabs(b.x - a.x) >= std::fabs(b.y - a.y);
    const double a0 = xmajor ? a.x : a.y, a1 = xmajor ? b.x : b.y, b0 = xmajor ? a.y : a.x, b1 = xmajor ? b.y : b.x;
    if (a1 == a0) return;
    for (long m = long(std::ceil(std::min(a0, a1))), end = long(std::floor(std::max(a0, a1))); m <= end; ++m) {
        const double t = std::clamp((m - a0) / (a1 - a0), 0.0, 1.0), v = b0 + t * (b1 - b0);
        const long q = long(std::floor(v + 0.5));
        xmajor ? put(m, q) : put(q, m);
    }
}
void draw_polyline(const Surface& s, const std::vector<Fp>& pts, uint32_t color) {
    for (size_t i = 0; i + 1 < pts.size(); ++i) seg_line(s, pts[i], pts[i + 1], color);
}
// Ellipse path of the box: GdipAddPathEllipseI(x0, y0, w, h) = four Beziers starting at the right-hand point and going
// clockwise. Scaling the 100x100 template ellipse gives the same Beziers, so there is no small-box regime for it.
std::vector<Fp> oval_path(int x0, int y0, int x1, int y1) {
    const double w = x1 - x0, h = y1 - y0, cx = x0 + w / 2, cy = y0 + h / 2, rx = w / 2, ry = h / 2, k = 0.5522847498307936;
    std::vector<Fp> pts{{cx + rx, cy}};
    const Fp c[4][4] = {{{cx + rx, cy}, {cx + rx, cy + k * ry}, {cx + k * rx, cy + ry}, {cx, cy + ry}},
                        {{cx, cy + ry}, {cx - k * rx, cy + ry}, {cx - rx, cy + k * ry}, {cx - rx, cy}},
                        {{cx - rx, cy}, {cx - rx, cy - k * ry}, {cx - k * rx, cy - ry}, {cx, cy - ry}},
                        {{cx, cy - ry}, {cx + k * rx, cy - ry}, {cx + rx, cy - k * ry}, {cx + rx, cy}}};
    for (auto& b : c) flatten(b[0], b[1], b[2], b[3], pts);
    return pts;
}
// FUN_100037e84 (docs/PLAN.md): r = min(16, h/2, w/2); four quarter arcs, then the closing line.
std::vector<Fp> rounded_rect_path(int x0, int y0, int xr, int yb) {
    const int r = std::min({16, (yb - y0) / 2, (xr - x0) / 2});
    std::vector<Fp> pts;
    quarter_arc(x0, y0, 2 * r, 2 * r, 180, pts);
    quarter_arc(xr - 2 * r - 2, y0, 2 * r + 1, 2 * r, 270, pts);
    quarter_arc(xr - 2 * r - 2, yb - 2 * r - 1, 2 * r + 1, 2 * r, 0, pts);
    quarter_arc(x0, yb - 2 * r - 1, 2 * r, 2 * r, 90, pts);
    pts.push_back({double(x0), double(y0 + r - 1)});
    pts.push_back({double(x0), double(y0 + r + 1)});
    return pts;
}
// Boxes with both sides >= 75 use the box coordinates directly; smaller ones go through the 100x100 template
// (centred on the origin) scaled by side/100 about the box centre, flattened after the transform (FUN_100037254).
std::vector<Fp> rounded_rect_for_box(int x0, int y0, int x1, int y1) {
    const int w = x1 - x0, h = y1 - y0;
    if (w >= kExactMinSide && h >= kExactMinSide) return rounded_rect_path(x0, y0, x1, y1);
    const double sx = w / 100.0, sy = h / 100.0, cx = x0 + w / 2.0, cy = y0 + h / 2.0;
    const int r = 16, a = -50, b = 50;
    std::vector<Fp> pts;
    auto tf = [&](Fp p) { return Fp{cx + sx * p.x, cy + sy * p.y}; };
    auto arc = [&](double x, double y, double aw, double ah, int st) {
        const double ccx = x + aw / 2, ccy = y + ah / 2, rx = aw / 2, ry = ah / 2, k = 4.0 / 3.0 * std::tan(M_PI / 8);
        const double a0 = st * M_PI / 180, a1 = (st + 90) * M_PI / 180;
        const Fp p0{ccx + rx * std::cos(a0), ccy + ry * std::sin(a0)}, p3{ccx + rx * std::cos(a1), ccy + ry * std::sin(a1)};
        const Fp p1{p0.x - k * rx * std::sin(a0), p0.y + k * ry * std::cos(a0)}, p2{p3.x + k * rx * std::sin(a1), p3.y - k * ry * std::cos(a1)};
        pts.push_back(tf(p0));
        flatten(tf(p0), tf(p1), tf(p2), tf(p3), pts);
    };
    arc(a, a, 2 * r, 2 * r, 180);
    arc(b - 2 * r - 2, a, 2 * r + 1, 2 * r, 270);
    arc(b - 2 * r - 2, b - 2 * r - 1, 2 * r + 1, 2 * r, 0);
    arc(a, b - 2 * r - 1, 2 * r, 2 * r, 90);
    pts.push_back(tf({double(a), double(a + r - 1)}));
    pts.push_back(tf({double(a), double(a + r + 1)}));
    return pts;
}

// --- Template callouts and heart ---------------------------------------------------------------------------
// Pieces of the 100x100 template (coordinates -50..50, centred on the origin) recovered from the builders in mspaint.exe
// (docs/PLAN.md "Phase 1, shapes round 4"). L = line, A = arc (box l,t,r,b + start/sweep degrees, parametric), B = cubic.
struct Piece { char k; int v[8]; float st, sw; };
constexpr Piece kRoundCallout[] = {
    {'L', {-34, -50, 34, -50}, 0, 0}, {'A', {18, -50, 50, -18}, 270, 90}, {'L', {50, -34, 50, 22}, 0, 0},
    {'A', {18, 4, 50, 38}, 0, 90},    {'L', {34, 38, -10, 38}, 0, 0},     {'L', {-10, 38, -22, 50}, 0, 0},
    {'L', {-22, 50, -34, 38}, 0, 0},  {'A', {-50, 4, -18, 38}, 90, 90},   {'L', {-50, 22, -50, -34}, 0, 0},
    {'A', {-50, -50, -18, -18}, 180, 90}};
constexpr Piece kOvalCallout[] = {{'A', {-50, -50, 50, 38}, 127, 334}, {'L', {-10, 37, -28, 50}, 0, 0}, {'L', {-28, 50, -30, 29}, 0, 0}};
constexpr Piece kHeart[] = {{'B', {-45, 2, -65, -48, -17, -71, 0, -24}, 0, 0}, {'B', {0, -24, 17, -71, 65, -48, 45, 2}, 0, 0},
                            {'B', {45, 2, 32, 35, 0, 50, 0, 50}, 0, 0},       {'B', {0, 50, 0, 50, -32, 35, -45, 2}, 0, 0}};

void flatten_arc(Fp c, double rx, double ry, double start, double sweep, std::vector<Fp>& out) {
    const int n = std::max(1, int(std::ceil(std::fabs(sweep) / 90 - 1e-9)));
    const double th = sweep / n * M_PI / 180, k = 4.0 / 3.0 * std::tan(th / 4);
    for (int i = 0; i < n; ++i) {
        const double t0 = (start * M_PI / 180) + i * th, t1 = t0 + th;
        const Fp p0{c.x + rx * std::cos(t0), c.y + ry * std::sin(t0)}, p3{c.x + rx * std::cos(t1), c.y + ry * std::sin(t1)};
        const Fp p1{p0.x - k * rx * std::sin(t0), p0.y + k * ry * std::cos(t0)}, p2{p3.x + k * rx * std::sin(t1), p3.y - k * ry * std::cos(t1)};
        if (i == 0) out.push_back(p0);
        flatten(p0, p1, p2, p3, out);
    }
}
long floordiv(long a, long b) { long q = a / b; return (a % b != 0 && ((a < 0) != (b < 0))) ? q - 1 : q; }
// Both sides >= 75: template points snapped to integer box coordinates (percent mirrored above 50, floor division);
// smaller boxes: float scale about the box centre.
void draw_template(const Surface& s, const Piece* pcs, int n, int x0, int y0, int x1, int y1, uint32_t color, std::vector<Fp>* collect = nullptr) {
    const int w = x1 - x0, h = y1 - y0;
    const bool big = w >= kExactMinSide && h >= kExactMinSide;
    auto snapf = [](long S, long p) { return p <= 50 ? floordiv(S * p + 50, 100) : S - floordiv(S * (100 - p) + 50, 100); };
    auto X = [&](int t) { return big ? double(x0 + snapf(w, t + 50)) : x0 + w / 2.0 + w / 100.0 * t; };
    auto Y = [&](int t) { return big ? double(y0 + snapf(h, t + 50)) : y0 + h / 2.0 + h / 100.0 * t; };
    for (int i = 0; i < n; ++i) {
        const Piece& p = pcs[i];
        std::vector<Fp> pts;
        if (p.k == 'L') pts = {{X(p.v[0]), Y(p.v[1])}, {X(p.v[2]), Y(p.v[3])}};
        else if (p.k == 'A') {
            const double l = X(p.v[0]), t = Y(p.v[1]), r = X(p.v[2]), b = Y(p.v[3]);
            flatten_arc({(l + r) / 2, (t + b) / 2}, std::fabs(r - l) / 2, std::fabs(b - t) / 2, p.st, p.sw, pts);
        } else {
            const Fp q[4] = {{X(p.v[0]), Y(p.v[1])}, {X(p.v[2]), Y(p.v[3])}, {X(p.v[4]), Y(p.v[5])}, {X(p.v[6]), Y(p.v[7])}};
            pts.push_back(q[0]);
            flatten(q[0], q[1], q[2], q[3], pts);
        }
        if (collect) collect->insert(collect->end(), pts.begin(), pts.end());
        else draw_polyline(s, pts, color);
    }
}

namespace {
// Pen widths > 1 (oracle jobs/sz1, widths 1/3/5/8): a stroke covers every pixel whose index point (i, j) is strictly less than
// width/2 from the path (exact for lines at 5 and 8, 2 differing pixels at 3; ellipses differ by 23-39 pixels, the same
// order as the 1px approximation). Rectangles are square-cornered: each edge is a bar covering [p - w/2, p + w - w/2 - 1].
void stroke(const Surface& s, const std::vector<Fp>& path, int width, uint32_t color) {
    if (path.empty()) return;
    const double r = width / 2.0;
    double lx = path[0].x, hx = lx, ly = path[0].y, hy = ly;
    for (const Fp& p : path) { lx = std::min(lx, p.x); hx = std::max(hx, p.x); ly = std::min(ly, p.y); hy = std::max(hy, p.y); }
    for (int y = std::max(0, int(std::floor(ly - r))); y <= std::min(s.h - 1, int(std::ceil(hy + r))); ++y)
        for (int x = std::max(0, int(std::floor(lx - r))); x <= std::min(s.w - 1, int(std::ceil(hx + r))); ++x) {
            double best = 1e18;
            for (size_t i = 0; i + 1 < path.size() || (i == 0 && path.size() == 1); ++i) {
                const Fp a = path[i], b = path[std::min(i + 1, path.size() - 1)];
                const double dx = b.x - a.x, dy = b.y - a.y, l2 = dx * dx + dy * dy;
                const double t = l2 == 0 ? 0 : std::clamp(((x - a.x) * dx + (y - a.y) * dy) / l2, 0.0, 1.0);
                best = std::min(best, std::hypot(x - (a.x + t * dx), y - (a.y + t * dy)));
            }
            if (best < r) *s.at(x, y) = color;
        }
}
void fill_box(const Surface& s, int x0, int y0, int x1, int y1, uint32_t color) {
    for (int y = std::max(0, y0); y <= std::min(s.h - 1, y1); ++y)
        for (int x = std::max(0, x0); x <= std::min(s.w - 1, x1); ++x) *s.at(x, y) = color;
}
}  // namespace

// Closed outline of a shape as float points (pixel-index coordinates); empty for Line.
std::vector<Fp> shape_path(Id id, int x0, int y0, int x1, int y1) {
    if (id == Id::Oval) return oval_path(x0, y0, x1, y1);
    if (id == Id::RoundedRect) return rounded_rect_for_box(x0, y0, x1, y1);
    std::vector<Fp> pts;
    if (id == Id::RoundedCallout) { Surface none; draw_template(none, kRoundCallout, std::size(kRoundCallout), x0, y0, x1, y1, 0, &pts); return pts; }
    if (id == Id::OvalCallout) { Surface none; draw_template(none, kOvalCallout, std::size(kOvalCallout), x0, y0, x1, y1, 0, &pts); return pts; }
    if (id == Id::Heart) { Surface none; draw_template(none, kHeart, std::size(kHeart), x0, y0, x1, y1, 0, &pts); return pts; }
    if (id == Id::Line) return pts;
    const Shape& sh = kShapes[int(id)];
    const int w = x1 - x0, h = y1 - y0;
    if (w >= kExactMinSide && h >= kExactMinSide) { for (const Pt& v : vertices(id, x0, y0, x1, y1)) pts.push_back({double(v.x), double(v.y)}); }
    else for (int i = 0; i < sh.n; ++i) pts.push_back({x0 + w * sh.p[i].x / 100.0, y0 + h * sh.p[i].y / 100.0});
    return pts;
}

// GDI-style interior (oracle jobs/fill1): a pixel is inside when its centre (i + 0.5, j + 0.5) lies inside the path whose
// vertices are the pixel-corner coordinates used by the outline; even-odd. A rectangle therefore fills [x0, x1) x [y0, y1).
static double kFillOx = 0.0, kFillOy = 0.0;
static void fill_path(const Surface& s, const std::vector<Fp>& path, uint32_t color);
void fill_shape(const Surface& s, Id id, int x0, int y0, int x1, int y1, uint32_t color) { fill_path(s, shape_path(id, x0, y0, x1, y1), color); }
static void fill_path(const Surface& s, const std::vector<Fp>& path, uint32_t color) {
    const size_t n = path.size();
    if (n < 3) return;
    double ly = path[0].y, hy = ly;
    for (const Fp& p : path) { ly = std::min(ly, p.y); hy = std::max(hy, p.y); }
    for (int y = std::max(0, int(std::floor(ly))); y <= std::min(s.h - 1, int(std::ceil(hy))); ++y) {
        const double yc = y + kFillOy;
        std::vector<double> xs;
        for (size_t i = 0; i < n; ++i) {
            const Fp a = path[i], b = path[(i + 1) % n];
            if ((a.y <= yc && yc < b.y) || (b.y <= yc && yc < a.y)) xs.push_back(a.x + (yc - a.y) * (b.x - a.x) / (b.y - a.y));
        }
        std::sort(xs.begin(), xs.end());
        for (size_t k = 0; k + 1 < xs.size(); k += 2)
            for (int x = std::max(0, int(std::floor(xs[k] - kFillOx)) - 1); x < s.w && x < xs[k + 1] + 2; ++x)
                if (x + kFillOx >= xs[k] && x + kFillOx < xs[k + 1]) *s.at(x, y) = color;
    }
}

void draw_outline(const Surface& s, Id id, int x0, int y0, int x1, int y1, uint32_t color, int width) {
    if (width > 1) {
        const int lo = width / 2, hi = width - lo - 1;
        if (id == Id::Rectangle) {
            fill_box(s, x0 - lo, y0 - lo, x1 + hi, y0 + hi, color); fill_box(s, x0 - lo, y1 - lo, x1 + hi, y1 + hi, color);
            fill_box(s, x0 - lo, y0 - lo, x0 + hi, y1 + hi, color); fill_box(s, x1 - lo, y0 - lo, x1 + hi, y1 + hi, color);
            return;
        }
        std::vector<Fp> path;
        if (id == Id::Oval) path = oval_path(x0, y0, x1, y1);
        else if (id == Id::RoundedRect) path = rounded_rect_for_box(x0, y0, x1, y1);
        else if (id == Id::Line) path = {{double(x0), double(y0)}, {double(x1), double(y1)}};
        if (!path.empty()) { stroke(s, path, width, color); return; }
        // Polygons and template shapes: round joins (oracle jobs/fill1: triangle/diamond/star at 5 px), distance to the closed path.
        path = shape_path(id, x0, y0, x1, y1);
        if (!path.empty()) { path.push_back(path[0]); stroke(s, path, width, color); }
        return;
    }
    if (id == Id::Oval) { draw_polyline(s, oval_path(x0, y0, x1, y1), color); return; }
    if (id == Id::RoundedCallout) { draw_template(s, kRoundCallout, std::size(kRoundCallout), x0, y0, x1, y1, color); return; }
    if (id == Id::OvalCallout) { draw_template(s, kOvalCallout, std::size(kOvalCallout), x0, y0, x1, y1, color); return; }
    if (id == Id::Heart) { draw_template(s, kHeart, std::size(kHeart), x0, y0, x1, y1, color); return; }
    if (id == Id::RoundedRect) { draw_polyline(s, rounded_rect_for_box(x0, y0, x1, y1), color); return; }
    if (id == Id::Line) { draw_gdi_line(s, x0, y0, x1, y1, color); return; }  // endpoints as given: either diagonal
    const Shape& sh = kShapes[int(id)];
    const int w = x1 - x0, h = y1 - y0, n = sh.n, edges = sh.closed ? n : n - 1;
    if (w >= kExactMinSide && h >= kExactMinSide) {
        auto v = vertices(id, x0, y0, x1, y1);
        for (int i = 0; i < edges; ++i) draw_gdi_line(s, v[i].x, v[i].y, v[(i + 1) % n].x, v[(i + 1) % n].y, color);
        return;
    }
    auto X = [&](int i) { return 100L * x0 + long(w) * sh.p[i % n].x; };
    auto Y = [&](int i) { return 100L * y0 + long(h) * sh.p[i % n].y; };
    for (int i = 0; i < edges; ++i) frac_line(s, X(i), Y(i), X(i + 1), Y(i + 1), color);
}
void draw_curve(const Surface& s, Pt p0, Pt c1, Pt c2, Pt p3, uint32_t color, int width) {
    std::vector<Fp> pts{{double(p0.x), double(p0.y)}};
    flatten({double(p0.x), double(p0.y)}, {double(c1.x), double(c1.y)}, {double(c2.x), double(c2.y)}, {double(p3.x), double(p3.y)}, pts);
    if (width > 1) stroke(s, pts, width, color);
    else draw_polyline(s, pts, color);
}
void fill_polygon(const Surface& s, const std::vector<Pt>& pts, uint32_t color) {
    std::vector<Fp> p;
    for (const Pt& v : pts) p.push_back({double(v.x), double(v.y)});
    fill_path(s, p, color);
}
void draw_polygon(const Surface& s, const std::vector<Pt>& pts, bool closed, uint32_t color, int width) {
    if (pts.empty()) return;
    if (width > 1) {
        std::vector<Fp> p;
        for (const Pt& v : pts) p.push_back({double(v.x), double(v.y)});
        if (closed) p.push_back(p[0]);
        stroke(s, p, width, color);
        return;
    }
    if (pts.size() == 1) { draw_gdi_line(s, pts[0].x, pts[0].y, pts[0].x, pts[0].y, color); return; }
    for (size_t i = 0; i + 1 < pts.size(); ++i) draw_gdi_line(s, pts[i].x, pts[i].y, pts[i + 1].x, pts[i + 1].y, color);
    if (closed) draw_gdi_line(s, pts.back().x, pts.back().y, pts[0].x, pts[0].y, color);
}
}  // namespace shapes
