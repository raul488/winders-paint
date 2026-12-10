#include "art_brush.hpp"
#include <algorithm>
#include <cmath>

namespace artbrush {
namespace {
struct V4 { double x, y, u, v; };

// Keep a point only if its squared distance from the last kept point exceeds L*0.25+1 (FUN_10002eac4).
std::vector<Pt> simplify(const std::vector<Pt>& in, double L) {
    std::vector<Pt> out;
    if (in.empty()) return out;
    const double thr = L * 0.25 + 1.0;
    out.push_back(in[0]);
    for (size_t i = 1; i < in.size(); ++i) {
        double dx = in[i].x - out.back().x, dy = in[i].y - out.back().y;
        if (dx * dx + dy * dy > thr) out.push_back(in[i]);
    }
    return out;
}

// One pass of PIL's BILINEAR (triangle) resample along an axis; in is (n_in x lines) with stride, out likewise.
void resample_axis(const std::vector<uint8_t>& in, int w, int h, bool horizontal, int n_out, std::vector<uint8_t>& out) {
    const int n_in = horizontal ? w : h, lines = horizontal ? h : w;
    const double scale = double(n_in) / n_out, fs = std::max(scale, 1.0), support = fs;
    out.assign(size_t(horizontal ? n_out : w) * (horizontal ? h : n_out), 0);
    std::vector<double> wt;
    for (int o = 0; o < n_out; ++o) {
        const double c = (o + 0.5) * scale;
        const int lo = std::max(0, int(c - support + 0.5)), hi = std::min(n_in, int(c + support + 0.5));
        wt.assign(size_t(hi - lo), 0.0);
        double sum = 0;
        for (int k = lo; k < hi; ++k) {
            const double t = std::fabs((k - c + 0.5) / fs);
            wt[size_t(k - lo)] = t < 1 ? 1 - t : 0;
            sum += wt[size_t(k - lo)];
        }
        for (int l = 0; l < lines; ++l) {
            double acc = 0;
            for (int k = lo; k < hi; ++k) acc += wt[size_t(k - lo)] / sum * in[horizontal ? size_t(l) * w + k : size_t(k) * w + l];
            const uint8_t v = uint8_t(std::clamp(int(acc + 0.5), 0, 255));
            if (horizontal) out[size_t(l) * n_out + o] = v; else out[size_t(o) * w + l] = v;
        }
    }
}
}  // namespace

Strip resize_strip(const Strip& src, int ws, int hs) {
    std::vector<uint8_t> tmp;
    resample_axis(src.g, src.w, src.h, true, ws, tmp);
    Strip out{ws, hs, {}};
    resample_axis(tmp, ws, src.h, false, hs, out.g);
    return out;
}

Strip prescale_strip(const Strip& src, int L) {
    if (L >= src.h) return src;
    return resize_strip(src, int(std::lround(src.w * double(L) / src.h + 1.0)), L);
}

Sampler strip_sampler(const Strip& s) {
    return [&s](float u, float v) {
        u = std::clamp(u, 0.f, float(s.w - 1)); v = std::clamp(v, 0.f, float(s.h - 1));
        const int x0 = std::min(int(u), s.w - 1), y0 = std::min(int(v), s.h - 1), x1 = std::min(x0 + 1, s.w - 1), y1 = std::min(y0 + 1, s.h - 1);
        const float fx = u - x0, fy = v - y0;
        auto g = [&](int x, int y) { return float(s.g[size_t(y) * s.w + x]); };
        return g(x0, y0) * (1 - fy) * (1 - fx) + g(x1, y0) * (1 - fy) * fx + g(x0, y1) * fy * (1 - fx) + g(x1, y1) * fy * fx;
    };
}

Plane render_stroke(const std::vector<Pt>& raw, double L, double V, const Sampler& strip) {
    Plane pl;
    auto pts = simplify(raw, L);
    if (pts.size() < 2) return pl;
    const double h = L / 2;
    // cross-section end points p +/- n*h per path point; n is the normal of the incoming segment (first: outgoing)
    struct Sec { double ax, ay, bx, by; };
    std::vector<Sec> sec(pts.size());
    for (size_t i = 0; i < pts.size(); ++i) {
        size_t a = i ? i - 1 : 0, b = i ? i : 1;
        double dx = pts[b].x - pts[a].x, dy = pts[b].y - pts[a].y, n = std::hypot(dx, dy);
        double nx = -dy / n, ny = dx / n;
        sec[i] = {pts[i].x + nx * h, pts[i].y + ny * h, pts[i].x - nx * h, pts[i].y - ny * h};
    }
    double minx = 1e9, miny = 1e9, maxx = -1e9, maxy = -1e9;
    for (auto& s : sec) {
        minx = std::min({minx, s.ax, s.bx}); maxx = std::max({maxx, s.ax, s.bx});
        miny = std::min({miny, s.ay, s.by}); maxy = std::max({maxy, s.ay, s.by});
    }
    pl.x0 = int(std::floor(minx)) - 1; pl.y0 = int(std::floor(miny)) - 1;
    pl.w = int(std::ceil(maxx)) + 2 - pl.x0; pl.h = int(std::ceil(maxy)) + 2 - pl.y0;
    pl.a.assign(size_t(pl.w) * pl.h, 0);

    double u0 = 0;
    for (size_t i = 1; i < pts.size(); ++i) {
        double u1 = u0 + std::hypot(double(pts[i].x - pts[i - 1].x), double(pts[i].y - pts[i - 1].y));
        const Sec &p = sec[i - 1], &q = sec[i];
        const V4 q4[4] = {{p.bx, p.by, u0, 0}, {q.bx, q.by, u1, 0}, {q.ax, q.ay, u1, V}, {p.ax, p.ay, u0, V}};
        int ylo = int(std::ceil(std::min({q4[0].y, q4[1].y, q4[2].y, q4[3].y})));
        int yhi = int(std::ceil(std::max({q4[0].y, q4[1].y, q4[2].y, q4[3].y}))) - 1;
        for (int y = ylo; y <= yhi; ++y) {
            bool have = false; V4 l{}, r{};
            for (int e = 0; e < 4; ++e) {
                const V4 &a = q4[e], &b = q4[(e + 1) % 4];
                if (a.y == b.y) continue;
                const V4 &lo = a.y < b.y ? a : b, &hi = a.y < b.y ? b : a;
                if (y < lo.y || y > hi.y) continue;
                double t = (y - lo.y) / (hi.y - lo.y + 0.0001);
                V4 c{lo.x + (hi.x - lo.x) * t, double(y), lo.u + (hi.u - lo.u) * t, lo.v + (hi.v - lo.v) * t};
                if (!have) { l = r = c; have = true; }
                else { if (c.x < l.x) l = c; if (c.x > r.x) r = c; }
            }
            if (!have) continue;
            double span = (r.x - l.x) + 0.0001;
            for (int x = int(std::ceil(l.x)); x <= int(std::ceil(r.x)) - 1; ++x) {
                double t = (x - l.x) / span;
                float s = std::clamp(strip(float(l.u + (r.u - l.u) * t), float(l.v + (r.v - l.v) * t)), 0.f, 255.f);
                uint8_t& d = pl.a[size_t(y - pl.y0) * pl.w + (x - pl.x0)];
                // truncating float blend: dst = int(dst*(1-s/255)) + int(s)
                d = d == 0 ? uint8_t(int(s)) : uint8_t(int(d * (1 - s / 255.f)) + int(s));
            }
        }
        u0 = u1;
    }
    return pl;
}
}  // namespace artbrush

namespace artbrush {
Plane render_nib(const std::vector<Pt>& path, int L, bool slash) {
    Plane pl;
    if (path.size() < 2 || L < 1) return pl;
    // nib centre sits on the pixel centre for even L and one half-pixel lower for odd L (oracle fit)
    const double h = L / 2.0, cy = (L % 2 ? 1.0 : 0.5), cx = slash ? (L % 2 ? 0.5 : 0.0) : (L % 2 ? 1.0 : 0.75);
    const double sy = slash ? -1.0 : 1.0;  // "/" : right end of the nib is up
    int xmin = path[0].x, xmax = xmin, ymin = path[0].y, ymax = ymin;
    for (auto& p : path) { xmin = std::min(xmin, p.x); xmax = std::max(xmax, p.x); ymin = std::min(ymin, p.y); ymax = std::max(ymax, p.y); }
    pl.x0 = xmin - L - 1; pl.y0 = ymin - L - 1; pl.w = xmax - xmin + 2 * L + 3; pl.h = ymax - ymin + 2 * L + 3;
    pl.a.assign(size_t(pl.w) * pl.h, 0);
    constexpr int SS = 8;
    std::vector<uint64_t> cov(pl.a.size(), 0);  // one bit per subsample: exact union of the segment sweeps
    // A subsample (X,Y) is inside the sweep of the nib along segment p->q iff it is inside the parallelogram
    // p-d, p+d, q+d, q-d (d = nib half-vector); test with the nib axis u=(1,sy)/sqrt2 and its normal.
    for (size_t i = 0; i + 1 < path.size(); ++i) {
        const double px = path[i].x + cx, py = path[i].y + cy, qx = path[i + 1].x + cx, qy = path[i + 1].y + cy;
        const double dx = h, dy = sy * h;
        const double ex[4] = {px - dx, px + dx, qx + dx, qx - dx}, ey[4] = {py - dy, py + dy, qy + dy, qy - dy};
        double sg = 0;
        for (int k = 0; k < 4; ++k) {  // polygon orientation
            const int a = k, b = (k + 1) % 4, c = (k + 2) % 4;
            sg += (ex[b] - ex[a]) * (ey[c] - ey[b]) - (ey[b] - ey[a]) * (ex[c] - ex[b]);
        }
        if (std::abs(sg) < 1e-9) {  // degenerate (path along the nib axis): the sweep is the nib segment itself
            continue;
        }
        const int bx0 = int(std::floor(*std::min_element(ex, ex + 4))) - pl.x0, bx1 = int(std::ceil(*std::max_element(ex, ex + 4))) - pl.x0;
        const int by0 = int(std::floor(*std::min_element(ey, ey + 4))) - pl.y0, by1 = int(std::ceil(*std::max_element(ey, ey + 4))) - pl.y0;
        for (int y = std::max(0, by0); y < std::min(pl.h, by1); ++y)
            for (int x = std::max(0, bx0); x < std::min(pl.w, bx1); ++x) {
                uint64_t bits = 0;
                for (int sj = 0; sj < SS; ++sj)
                    for (int si = 0; si < SS; ++si) {
                        const double X = pl.x0 + x + (si + 0.5) / SS, Y = pl.y0 + y + (sj + 0.5) / SS;
                        bool in = true;
                        for (int k = 0; k < 4 && in; ++k) {
                            const int b = (k + 1) % 4;
                            const double c = (ex[b] - ex[k]) * (Y - ey[k]) - (ey[b] - ey[k]) * (X - ex[k]);
                            in = c * sg >= 0;
                        }
                        if (in) bits |= uint64_t(1) << (sj * SS + si);
                    }
                cov[size_t(y) * pl.w + x] |= bits;
            }
    }
    for (size_t i = 0; i < cov.size(); ++i) pl.a[i] = uint8_t((__builtin_popcountll(cov[i]) * 255 + SS * SS / 2) / (SS * SS));
    return pl;
}
}  // namespace artbrush

namespace artbrush {
Plane render_round(const std::vector<Pt>& path, int W) {
    Plane pl;
    if (path.size() < 2 || W < 1) return pl;
    const double r = W / 2.0;
    int xmin = path[0].x, xmax = xmin, ymin = path[0].y, ymax = ymin;
    for (auto& p : path) { xmin = std::min(xmin, p.x); xmax = std::max(xmax, p.x); ymin = std::min(ymin, p.y); ymax = std::max(ymax, p.y); }
    pl.x0 = xmin - W - 1; pl.y0 = ymin - W - 1; pl.w = xmax - xmin + 2 * W + 3; pl.h = ymax - ymin + 2 * W + 3;
    pl.a.assign(size_t(pl.w) * pl.h, 0);
    constexpr int SS = 8;
    std::vector<uint64_t> cov(pl.a.size(), 0);
    for (size_t i = 0; i + 1 < path.size(); ++i) {
        const double px = path[i].x + 0.5, py = path[i].y + 0.5, qx = path[i + 1].x + 0.5, qy = path[i + 1].y + 0.5;
        const double vx = qx - px, vy = qy - py, vv = vx * vx + vy * vy;
        const int bx0 = int(std::floor(std::min(px, qx) - r)) - pl.x0, bx1 = int(std::ceil(std::max(px, qx) + r)) - pl.x0;
        const int by0 = int(std::floor(std::min(py, qy) - r)) - pl.y0, by1 = int(std::ceil(std::max(py, qy) + r)) - pl.y0;
        for (int y = std::max(0, by0); y < std::min(pl.h, by1); ++y)
            for (int x = std::max(0, bx0); x < std::min(pl.w, bx1); ++x) {
                uint64_t bits = 0;
                for (int sj = 0; sj < SS; ++sj)
                    for (int si = 0; si < SS; ++si) {
                        const double X = pl.x0 + x + (si + 0.5) / SS, Y = pl.y0 + y + (sj + 0.5) / SS;
                        double t = vv > 0 ? ((X - px) * vx + (Y - py) * vy) / vv : 0;
                        t = std::clamp(t, 0.0, 1.0);
                        const double dx = X - (px + t * vx), dy = Y - (py + t * vy);
                        if (dx * dx + dy * dy <= r * r) bits |= uint64_t(1) << (sj * SS + si);
                    }
                cov[size_t(y) * pl.w + x] |= bits;
            }
    }
    for (size_t i = 0; i < cov.size(); ++i) pl.a[i] = uint8_t((__builtin_popcountll(cov[i]) * 255 + SS * SS / 2) / (SS * SS));
    return pl;
}
}  // namespace artbrush
