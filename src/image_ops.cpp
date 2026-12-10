#include "image_ops.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

namespace imgops {
namespace {
constexpr int kCot[89] = {
    5728996, 2863625, 1908114, 1430067, 1143005, 951436, 814436, 711537,
    631375, 567128, 514455, 470463, 433148, 401078, 373205, 348741,
    327085, 307768, 290421, 274748, 260509, 247509, 235585, 224604,
    214451, 205030, 196261, 188073, 180405, 173205, 166428, 160034,
    153987, 148256, 142815, 137638, 132705, 127994, 123490, 119175,
    115037, 111061, 107237, 103553, 100000, 96569, 93252, 90040,
    86929, 83910, 80978, 78129, 75355, 72654, 70021, 67451,
    64941, 62487, 60086, 57735, 55431, 53171, 50953, 48773,
    46631, 44523, 42448, 40403, 38386, 36397, 34433, 32492,
    30573, 28675, 26795, 24933, 23087, 21256, 19438, 17633,
    15838, 14054, 12279, 10510, 8749, 6993, 5241, 3492,
    1746};  // kCot[a-1] = cot(a deg) * 1e5 (round, six entries one higher): table at 0x1000d2870 of mspaint.exe (docs/PLAN.md round 5)

template <class F> QImage remap(const QImage& im, int w, int h, F src) {  // src(x, y) -> source pixel position
    QImage out(w, h, im.format());
    for (int y = 0; y < h; ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < w; ++x) { const QPoint p = src(x, y); row[x] = reinterpret_cast<const QRgb*>(im.constScanLine(p.y()))[p.x()]; }
    }
    return out;
}
}  // namespace
QImage flip_horizontal(const QImage& im) { return remap(im, im.width(), im.height(), [&](int x, int y) { return QPoint(im.width() - 1 - x, y); }); }
QImage flip_vertical(const QImage& im) { return remap(im, im.width(), im.height(), [&](int x, int y) { return QPoint(x, im.height() - 1 - y); }); }
QImage rotate90_cw(const QImage& im) { return remap(im, im.height(), im.width(), [&](int x, int y) { return QPoint(y, im.height() - 1 - x); }); }
QImage rotate90_ccw(const QImage& im) { return remap(im, im.height(), im.width(), [&](int x, int y) { return QPoint(im.width() - 1 - y, x); }); }
QImage rotate180(const QImage& im) { return remap(im, im.width(), im.height(), [&](int x, int y) { return QPoint(im.width() - 1 - x, im.height() - 1 - y); }); }
QImage invert_colors(const QImage& im) {
    QImage out = im;
    for (int y = 0; y < out.height(); ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < out.width(); ++x) row[x] = (row[x] & 0xff000000u) | (~row[x] & 0x00ffffffu);
    }
    return out;
}
QImage crop(const QImage& im, QRect r) {
    r = r.intersected(im.rect());
    return r.isEmpty() ? QImage() : im.copy(r);  // copy() of an empty rect would return the whole picture
}
// FUN_100069c88 (REA): the original skews with integer arithmetic on whole-degree angles: strip offset(n) =
// ((n * 1000000) / T[a] + 5) / 10 = round(n * tan a), T[a] = kCot[a-1]. Rows (horizontal skew) or columns (vertical skew)
// are copied as 1-pixel strips; for angle < 0 the offset is mirrored (S - offset).
static long offset(long n, int a) { return (n * 1000000 / kCot[a - 1] + 5) / 10; }
QImage skew_horizontal(const QImage& im, double deg, QRgb fill) {
    const int a = std::min(89, int(std::lround(std::fabs(deg))));
    if (a == 0) return im;
    const int W = im.width(), H = im.height(), S = int(offset(H, a));
    QImage out(W + S, H, im.format());
    out.fill(fill);
    for (int y = 0; y < H; ++y) {
        const int r = int(offset(H - 1 - y, a)), shift = deg >= 0 ? r : S - r;
        for (int x = 0; x < W; ++x) reinterpret_cast<QRgb*>(out.scanLine(y))[x + shift] = reinterpret_cast<const QRgb*>(im.constScanLine(y))[x];
    }
    return out;
}
QImage skew_vertical(const QImage& im, double deg, QRgb fill) {
    const int a = std::min(89, int(std::lround(std::fabs(deg))));
    if (a == 0) return im;
    const int W = im.width(), H = im.height(), S = int(offset(W, a));
    QImage out(W, H + S, im.format());
    out.fill(fill);
    for (int x = 0; x < W; ++x) {
        const int r = int(offset(W + 1 - x, a)), shift = deg >= 0 ? r : S - r;
        for (int y = 0; y < H; ++y) {
            const int Y = y + shift;
            if (Y >= 0 && Y < out.height()) reinterpret_cast<QRgb*>(out.scanLine(Y))[x] = reinterpret_cast<const QRgb*>(im.constScanLine(y))[x];
        }
    }
    return out;
}
namespace {
using Wts = std::vector<std::pair<int, double>>;
// Source pixels (with fractional coverage, normalised) under box k of width N on an axis of n pixels; empty if the box leaves the picture.
Wts box_weights(int k, double N, int n) {
    const double a = k * N, b = (k + 1) * N;
    if (a < -1e-9 || b > n + 1e-9) return {};
    Wts w;
    for (int i = int(std::floor(a + 1e-9)); i < n && i < b - 1e-9; ++i) w.push_back({i, (std::min(b, i + 1.0) - std::max(a, double(i))) / N});
    return w;
}
}  // namespace

QImage resize_to(const QImage& src, int W, int H) {
    QImage im = src.convertToFormat(QImage::Format_RGB32);
    // Enlarged axes: nearest with pixel-centre mapping, ties rounding down: i = ceil((2x+1)*n/(2d)) - 1 (oracle rs2: 0 diff, 9 cases).
    auto nearest = [](int d, int n) { std::vector<int> m(d); for (int x = 0; x < d; ++x) m[x] = std::min(n - 1, int(((long long)(2 * x + 1) * n + 2LL * d - 1) / (2LL * d)) - 1); return m; };
    if (W > im.width() || H > im.height()) {
        const std::vector<int> mx = W > im.width() ? nearest(W, im.width()) : std::vector<int>();
        const std::vector<int> my = H > im.height() ? nearest(H, im.height()) : std::vector<int>();
        QImage t(W > im.width() ? W : im.width(), H > im.height() ? H : im.height(), QImage::Format_RGB32);
        for (int y = 0; y < t.height(); ++y)
            for (int x = 0; x < t.width(); ++x)
                reinterpret_cast<QRgb*>(t.scanLine(y))[x] = reinterpret_cast<const QRgb*>(im.constScanLine(my.empty() ? y : my[y]))[mx.empty() ? x : mx[x]];
        im = t;
    }
    const int w = im.width(), h = im.height();
    if (W >= w && H >= h) return im;
    // Reduced axes (oracle rs2): the destination pixel is 1.5*C - 0.25*(L+R) (one axis) or 1.5*C - 0.125*(L+R+U+D) (both axes), C/L/R/U/D being
    // the area averages of the source boxes N = n/d wide at the destination pixel and its four neighbours; a box that leaves the picture is
    // replaced by C. Result floored. Exact for N = 2, 4, 4/3 and at the edges; +-1 on some pixels for other N and for two-axis reductions
    // (rounding of the original unrecovered, docs/PLAN.md Unknown).
    const bool rx = W < w, ry = H < h;
    const double Nx = rx ? double(w) / W : 1, Ny = ry ? double(h) / H : 1;
    QImage out(W, H, QImage::Format_RGB32);
    for (int j = 0; j < H; ++j)
        for (int i = 0; i < W; ++i) {
            auto box = [&](int jj, int ii, double v[3]) {
                const Wts wy = ry ? box_weights(jj, Ny, h) : Wts{{jj, 1.0}}, wx = rx ? box_weights(ii, Nx, w) : Wts{{ii, 1.0}};
                if (wy.empty() || wx.empty() || (!ry && (jj < 0 || jj >= h)) || (!rx && (ii < 0 || ii >= w))) return false;
                v[0] = v[1] = v[2] = 0;
                for (auto [y, a] : wy) for (auto [x, b] : wx) { const QRgb p = reinterpret_cast<const QRgb*>(im.constScanLine(y))[x]; v[0] += a * b * qRed(p); v[1] += a * b * qGreen(p); v[2] += a * b * qBlue(p); }
                return true;
            };
            double C[3], res[3];
            box(j, i, C);
            for (int c = 0; c < 3; ++c) res[c] = 1.5 * C[c];
            const bool both = rx && ry;
            const int nb[4][2] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
            for (const auto& d : nb) {
                if (!both && (rx ? d[0] != 0 : d[1] != 0)) continue;
                double B[3];
                const bool in = box(j + d[0], i + d[1], B);
                for (int c = 0; c < 3; ++c) res[c] -= (both ? 0.125 : 0.25) * (in ? B[c] : C[c]);
            }
            auto q = [](double v) { return std::clamp(int(std::floor(v + 1e-6)), 0, 255); };
            reinterpret_cast<QRgb*>(out.scanLine(j))[i] = qRgb(q(res[0]), q(res[1]), q(res[2]));
        }
    return out;
}
QImage resize_percent(const QImage& im, double px, double py) {
    return resize_to(im, std::max(1, int(std::ceil(im.width() * px / 100 - 1e-9))), std::max(1, int(std::ceil(im.height() * py / 100 - 1e-9))));
}
}  // namespace imgops
