// Solid fill against the Windows 7 oracle (oracle/jobs/fill1/result): colour 2 = (0,162,232), 1px black outline.
// Row A (y 30..110): outline + fill; row B (y 150..230): fill only. Columns: rectangle, oval, triangle, star5 at x = 20 + 150 i.
#include <QImage>
#include <cstdio>
#include <vector>
#include "shapes.hpp"

int main() {
    const QString d = QString(ORACLE_DIR) + "/jobs/fill1/result/";
    const QImage a = QImage(d + "fill_solid_outline_solid.png").convertToFormat(QImage::Format_RGB32);
    const QImage b = QImage(d + "fill_solid_no_outline.png").convertToFormat(QImage::Format_RGB32);
    if (a.isNull() || b.isNull()) { std::printf("SKIP: oracle screenshots missing\n"); return 0; }
    const shapes::Id ids[4] = {shapes::Id::Rectangle, shapes::Id::Oval, shapes::Id::Triangle, shapes::Id::Star5};
    const uint32_t kBlue = 0xFF00A2E8, kBlack = 0xFF000000;
    int bad = 0;
    for (int row = 0; row < 2; ++row)
        for (int i = 0; i < 4; ++i) {
            const int x0 = 20 + 150 * i, y0 = row ? 150 : 30, x1 = x0 + 110, y1 = y0 + 80;
            std::vector<uint32_t> buf(768 * 455, 0xFFFFFFFF);
            const shapes::Id id = ids[i];
            shapes::fill_shape({buf.data(), 768, 455, 768}, id, x0, y0, x1, y1, kBlue);
            if (row == 0) shapes::draw_outline({buf.data(), 768, 455, 768}, id, x0, y0, x1, y1, kBlack);
            const QImage& shot = row == 0 ? a : b;
            int diff = 0;
            // the active shape (last drawn in each shot: the star) shows a selection frame and handles: compare its interior only
            const bool active = i == 3;
            const int m = active ? -5 : 5;
            for (int y = y0 - m; y <= y1 + m; ++y) for (int x = x0 - m; x <= x1 + m; ++x) {
                diff += (buf[size_t(y) * 768 + x] & 0xFFFFFF) != (shot.pixel(140 + x, 230 + y) & 0xFFFFFF);
            }
            std::printf("%s shape %d diff=%d\n", row ? "fill only   " : "fill+outline", i, diff);
            bad += diff > (i == 1 && row == 0 ? 45 : 4);  // oval outline: the known 1px GDI+ flatten approximation
        }
    std::printf("%s\n", bad ? "FAIL" : "OK");
    return bad != 0;
}
