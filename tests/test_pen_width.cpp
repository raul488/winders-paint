// Outline widths 1/3/5/8 px against the Windows 7 oracle (oracle/jobs/sz1/result/sizes.png, canvas at screen (140,230)).
// Columns i = 0..4 start at image x = 20 + 150 i; rectangle/ellipse widths 5,1,3,5,8; line widths 1,3,5,8 (a width change
// while a shape is still active re-draws it, so each line carries the NEXT column's width).
#include <QImage>
#include <cstdio>
#include <vector>
#include "shapes.hpp"

int main() {
    const QImage shot = QImage(QString(ORACLE_DIR) + "/jobs/sz1/result/sizes.png").convertToFormat(QImage::Format_RGB32);
    if (shot.isNull()) { std::printf("SKIP: oracle screenshot missing\n"); return 0; }
    auto dark = [&](int x, int y) { const QRgb c = shot.pixel(140 + x, 230 + y); return qRed(c) + qGreen(c) + qBlue(c) < 384; };
    const int rw[5] = {5, 1, 3, 5, 8}, lw[4] = {1, 3, 5, 8};
    int bad = 0;
    auto run = [&](const char* name, shapes::Id id, int w, int x0, int y0, int x1, int y1, int tol) {
        std::vector<uint32_t> buf(768 * 455, 0);
        shapes::draw_outline({buf.data(), 768, 455, 768}, id, x0, y0, x1, y1, 1, w);
        int d = 0;
        for (int y = y0 - 15; y <= y1 + 15; ++y) for (int x = x0 - 15; x <= x1 + 15; ++x) d += (buf[size_t(y) * 768 + x] != 0) != dark(x, y);
        std::printf("%-10s w=%d x0=%d diff=%d (tol %d)\n", name, w, x0, d, tol);
        bad += d > tol;
    };
    for (int i = 0; i < 5; ++i) {
        const int x0 = 20 + 150 * i;
        run("rectangle", shapes::Id::Rectangle, rw[i], x0, 30, x0 + 120, 110, 0);
        run("oval", shapes::Id::Oval, rw[i], x0, 150, x0 + 120, 230, 45);
        if (i < 4) run("line", shapes::Id::Line, lw[i], x0, 270, x0 + 120, 350, 2);
    }
    // Polygons at 5 px (jobs/fill1 poly_w5: triangle, diamond, star5 at x = 20 + 150 i, y 270..350, box 110x80); round joins.
    {
        const QImage p5 = QImage(QString(ORACLE_DIR) + "/jobs/fill1/result/poly_w5.png").convertToFormat(QImage::Format_RGB32);
        const shapes::Id ids[3] = {shapes::Id::Triangle, shapes::Id::Diamond, shapes::Id::Star5};
        for (int i = 0; i < 3 && !p5.isNull(); ++i) {
            const int x0 = 20 + 150 * i, y0 = 270, x1 = x0 + 110, y1 = 350;
            std::vector<uint32_t> buf(768 * 455, 0);
            shapes::draw_outline({buf.data(), 768, 455, 768}, ids[i], x0, y0, x1, y1, 1, 5);
            int d = 0;
            for (int y = y0 - 8; y <= y1 + 8; ++y) for (int x = x0 - 8; x <= x1 + 8; ++x) {
                const QRgb c = p5.pixel(140 + x, 230 + y);
                d += (buf[size_t(y) * 768 + x] != 0) != (qRed(c) + qGreen(c) + qBlue(c) < 384);
            }
            std::printf("polygon %d w=5 diff=%d\n", i, d);
            bad += d > 60;
        }
    }
    std::printf("%s\n", bad ? "FAIL" : "OK");
    return bad != 0;
}
