#include <QImage>
#include <cstdio>
#include "image_ops.hpp"
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

static QImage pattern(int w, int h) {
    QImage im(w, h, QImage::Format_RGB32);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) im.setPixel(x, y, qRgb(x * 7 % 256, y * 11 % 256, (x * 31 + y) % 256));
    return im;
}
int main() {
    const QImage a = pattern(5, 3);
    CHECK(imgops::flip_horizontal(imgops::flip_horizontal(a)) == a);
    CHECK(imgops::flip_vertical(imgops::flip_vertical(a)) == a);
    CHECK(imgops::flip_horizontal(a).pixel(0, 0) == a.pixel(4, 0));
    CHECK(imgops::flip_vertical(a).pixel(2, 0) == a.pixel(2, 2));
    const QImage r = imgops::rotate90_cw(a);
    CHECK(r.width() == 3 && r.height() == 5);
    CHECK(r.pixel(2, 0) == a.pixel(0, 0));  // top-left goes to top-right
    CHECK(r.pixel(0, 0) == a.pixel(0, 2));  // bottom-left goes to top-left
    CHECK(imgops::rotate90_ccw(r) == a);
    CHECK(imgops::rotate90_cw(imgops::rotate90_cw(a)) == imgops::rotate180(a));
    CHECK(imgops::rotate90_ccw(a).pixel(0, 4) == a.pixel(0, 0));  // top-left goes to bottom-left
    CHECK(imgops::invert_colors(imgops::invert_colors(a)) == a);
    CHECK(imgops::invert_colors(a).pixel(0, 0) == (0xff000000u | (~a.pixel(0, 0) & 0xffffffu)));
    CHECK(imgops::crop(a, QRect(1, 1, 3, 2)).pixel(0, 0) == a.pixel(1, 1));
    CHECK(imgops::crop(a, QRect(3, 1, 10, 10)).size() == QSize(2, 2));
    CHECK(imgops::crop(a, QRect(9, 9, 2, 2)).isNull());
    std::puts("OK");
}
