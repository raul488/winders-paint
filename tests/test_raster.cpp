#include <array>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <set>
#include <vector>
#include "raster.hpp"

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

struct Img {
    std::vector<uint32_t> d;
    Surface s;
    Img(int w, int h, uint32_t fill = 0x00FFFFFF) : d(size_t(w) * h, fill) { s = {d.data(), w, h, w}; }
    uint32_t& at(int x, int y) { return d[size_t(y) * s.w + x]; }
    size_t count(uint32_t c) { size_t n = 0; for (auto v : d) n += v == c; return n; }
};
constexpr uint32_t W = 0x00FFFFFF, B = 0x00000000, R = 0x00FF0000;

int main() {
    // lines: end points included, pixel count = max(|dx|,|dy|)+1, no gaps in the major axis
    for (auto [x0, y0, x1, y1] : std::vector<std::array<int, 4>>{{2, 2, 20, 2}, {3, 1, 3, 25}, {0, 0, 24, 24}, {1, 2, 28, 9}, {28, 9, 1, 2}, {5, 20, 6, 0}, {7, 7, 7, 7}}) {
        Img im(32, 32);
        draw_line(im.s, x0, y0, x1, y1, B);
        CHECK(im.at(x0, y0) == B && im.at(x1, y1) == B);
        CHECK(im.count(B) == size_t(std::max(std::abs(x1 - x0), std::abs(y1 - y0)) + 1));
        std::set<int> xs, ys;
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) if (im.at(x, y) == B) { xs.insert(x); ys.insert(y); }
        CHECK(int(xs.size()) == std::abs(x1 - x0) + 1 && int(ys.size()) == std::abs(y1 - y0) + 1);  // no skipped column/row
    }
    // clipping: a line leaving the surface draws only inside pixels and never writes outside the buffer
    {
        Img im(10, 10);
        draw_line(im.s, -50, 5, 60, 5, B);
        CHECK(im.count(B) == 10);
        draw_line(im.s, -2000000000, -2000000000, 2000000000, 2000000000, R);  // overflow check
        CHECK(im.count(R) == 10 && im.at(0, 0) == R && im.at(9, 9) == R);
    }
    // draw_line must match a slow textbook Bresenham, also for lines that start/end off-surface
    {
        auto slow = [](Img& im, int x0, int y0, int x1, int y1, uint32_t c) {
            int dx = std::abs(x1 - x0), dy = -std::abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
            // major/minor form with d>0 rule
            bool xm = dx >= -dy; int L = xm ? dx : -dy, m = xm ? -dy : dx, d = 2 * m - L, x = x0, y = y0;
            for (int k = 0; k <= L; ++k) {
                if (x >= 0 && y >= 0 && x < im.s.w && y < im.s.h) im.at(x, y) = c;
                if (d > 0) { (xm ? y : x) += xm ? sy : sx; d += 2 * (m - L); } else d += 2 * m;
                (xm ? x : y) += xm ? sx : sy;
            }
        };
        unsigned seed = 12345;
        auto rnd = [&](int lo, int hi) { seed = seed * 1664525u + 1013904223u; return lo + int((seed >> 8) % unsigned(hi - lo + 1)); };
        for (int i = 0; i < 3000; ++i) {
            Img a(40, 30), b(40, 30);
            int x0 = rnd(-80, 120), y0 = rnd(-60, 90), x1 = rnd(-80, 120), y1 = rnd(-60, 90);
            draw_line(a.s, x0, y0, x1, y1, B);
            slow(b, x0, y0, x1, y1, B);
            CHECK(a.d == b.d);
        }
    }
    // flood fill: stays inside a closed box
    {
        Img im(20, 20);
        for (int i = 5; i <= 14; ++i) { im.at(i, 5) = im.at(i, 14) = im.at(5, i) = im.at(14, i) = B; }
        CHECK(flood_fill(im.s, 10, 10, R) == 8 * 8);
        CHECK(im.at(4, 4) == W && im.at(5, 5) == B && im.at(6, 6) == R);
        CHECK(im.count(W) == 400 - 100);                    // outside untouched
    }
    // 4-connectivity: a diagonal wall of single pixels blocks the fill
    {
        Img im(8, 8);
        for (int i = 0; i < 8; ++i) im.at(i, 7 - i) = B;
        const size_t n = flood_fill(im.s, 0, 0, R);
        CHECK(n == 28);                                      // only the triangle above the diagonal
        CHECK(im.at(7, 7) == W);
    }
    // no-ops and edges
    {
        Img im(5, 5);
        CHECK(flood_fill(im.s, 1, 1, W) == 0);               // already that color
        CHECK(flood_fill(im.s, -1, 0, R) == 0 && flood_fill(im.s, 5, 5, R) == 0);
        CHECK(flood_fill(im.s, 0, 0, R) == 25 && im.count(R) == 25);
        Img a(5, 5, 0xFF123456);                             // alpha ignored in matching
        a.at(2, 2) = 0x00123456;
        CHECK(flood_fill(a.s, 0, 0, R) == 25);
    }
    // serpentine region, big image: must not overflow the stack and must reach every pixel
    {
        const int N = 1500;
        Img im(N, N);
        for (int y = 1; y < N; y += 2) for (int x = 0; x < N; ++x) if (!(y % 4 == 1 ? x == N - 1 : x == 0)) im.at(x, y) = B;
        const size_t walls = im.count(B);
        CHECK(flood_fill(im.s, 0, 0, R) == size_t(N) * N - walls);
        CHECK(im.count(W) == 0);
    }
    // msvcrt rand(): the well-known sequence from seed 1
    {
        MsvcrtRand r;
        for (int want : {41, 18467, 6334, 26500, 19169, 15724, 11478, 29358, 26962, 24464}) CHECK(r.next() == want);
    }
    // airbrush puff: 10 draws, every dot inside the disc, deterministic, never writes outside the surface
    {
        for (int size : {1, 4, 5, 10, 40}) {
            Img a(100, 100), b(100, 100);
            MsvcrtRand r1, r2;
            airbrush_puff(a.s, 50, 50, size, B, r1);
            airbrush_puff(b.s, 50, 50, size, B, r2);
            CHECK(a.d == b.d);
            const int rad = std::max(4, (size + 1) & ~1) / 2;
            CHECK(a.count(B) >= 1 && a.count(B) <= 10);   // duplicates can land on the same pixel
            for (int y = 0; y < 100; ++y) for (int x = 0; x < 100; ++x)
                if (a.at(x, y) == B) CHECK((x - 50) * (x - 50) + (y - 50) * (y - 50) <= rad * rad);
        }
        Img edge(10, 10);
        MsvcrtRand r;
        for (int i = 0; i < 200; ++i) airbrush_puff(edge.s, 0, 0, 40, B, r);   // mostly off-surface: must not crash
        CHECK(edge.count(B) > 0);
    }
    std::puts("OK");
}
