#include "raster.hpp"
#include <algorithm>
#include <cstdlib>
#include <utility>
#include <vector>

namespace { constexpr uint32_t kRgb = 0x00FFFFFFu; }

void draw_line(const Surface& s, int x0, int y0, int x1, int y1, uint32_t color) {
    // Pixel k along the major axis is computed directly: minor offset = floor((2*m*k + L - 1) / (2*L)).
    // This equals classic Bresenham (checked in tests) but lets us start at the first visible pixel,
    // so a line with huge off-screen end points costs O(surface size), not O(line length).
    const long long ax = std::llabs(static_cast<long long>(x1) - x0), ay = std::llabs(static_cast<long long>(y1) - y0);
    const bool xmajor = ax >= ay;
    const long long L = xmajor ? ax : ay, m = xmajor ? ay : ax;
    const int sx = x1 >= x0 ? 1 : -1, sy = y1 >= y0 ? 1 : -1;
    const long long p0 = xmajor ? x0 : y0, size = xmajor ? s.w : s.h;
    const int dir = xmajor ? sx : sy;
    long long klo, khi;  // k range where the major coordinate is on the surface
    if (dir > 0) { klo = std::max(0LL, -p0); khi = std::min(L, size - 1 - p0); }
    else         { klo = std::max(0LL, p0 - (size - 1)); khi = std::min(L, p0); }
    for (long long k = klo; k <= khi; ++k) {
        const long long j = L == 0 ? 0 : static_cast<long long>((static_cast<__int128>(2) * m * k + L - 1) / (2 * L));
        const long long x = xmajor ? x0 + sx * k : x0 + sx * j;
        const long long y = xmajor ? y0 + sy * j : y0 + sy * k;
        if (x >= 0 && y >= 0 && x < s.w && y < s.h) *s.at(int(x), int(y)) = color;
    }
}

void airbrush_puff(const Surface& s, int cx, int cy, int size, uint32_t color, MsvcrtRand& rng) {
    int diameter = (size + 1) & ~1;
    if (diameter < 4) diameter = 4;
    const int radius = diameter / 2;
    for (int dot = 0; dot < 10; ++dot) {
        int dx, dy;
        do {
            dx = rng.next() % (diameter + 1) - radius;
            dy = rng.next() % (diameter + 1) - radius;
        } while (dx * dx + dy * dy > radius * radius);
        if (s.inside(cx + dx, cy + dy)) *s.at(cx + dx, cy + dy) = color;
    }
}

size_t flood_fill(const Surface& s, int x, int y, uint32_t color) {
    if (!s.inside(x, y)) return 0;
    const uint32_t target = *s.at(x, y) & kRgb;
    if (target == (color & kRgb)) return 0;
    size_t changed = 0;
    std::vector<std::pair<int, int>> stack{{x, y}};  // explicit stack: no recursion limit on big images
    while (!stack.empty()) {
        auto [px, py] = stack.back();
        stack.pop_back();
        if ((*s.at(px, py) & kRgb) != target) continue;
        int l = px, r = px;
        while (l > 0 && (*s.at(l - 1, py) & kRgb) == target) --l;
        while (r < s.w - 1 && (*s.at(r + 1, py) & kRgb) == target) ++r;
        for (int i = l; i <= r; ++i) *s.at(i, py) = color;
        changed += size_t(r - l + 1);
        for (int ny : {py - 1, py + 1}) {
            if (ny < 0 || ny >= s.h) continue;
            bool run = false;  // push one seed per run of fillable pixels above/below
            for (int i = l; i <= r; ++i) {
                const bool ok = (*s.at(i, ny) & kRgb) == target;
                if (ok && !run) stack.push_back({i, ny});
                run = ok;
            }
        }
    }
    return changed;
}

void gdi_line_points(int x0, int y0, int x1, int y1, const std::function<void(int, int)>& put) {
    const long dx = std::labs(long(x1) - x0), dy = std::labs(long(y1) - y0);
    if (dx >= dy) {
        if (x0 > x1) { std::swap(x0, x1); std::swap(y0, y1); }
        const int sy = y1 >= y0 ? 1 : -1;
        for (long i = 0; i <= dx; ++i) put(int(x0 + i), int(y0 + sy * (dx ? (2 * dy * i + dx - 1) / (2 * dx) : 0)));
    } else {
        if (y0 > y1) { std::swap(x0, x1); std::swap(y0, y1); }
        const int sx = x1 >= x0 ? 1 : -1;
        for (long i = 0; i <= dy; ++i) put(int(x0 + sx * ((2 * dx * i + dy - 1) / (2 * dy))), int(y0 + i));
    }
}
void draw_gdi_line(const Surface& s, int x0, int y0, int x1, int y1, uint32_t color) {
    gdi_line_points(x0, y0, x1, y1, [&](int x, int y) { if (s.inside(x, y)) *s.at(x, y) = color; });
}
