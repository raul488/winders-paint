// Flood fill against the Windows 7 oracle (oracle/jobs/fl1/result): the four outlined shapes are filled one after another
// (red, green, blue, orange) and the outside yellow. Model input = the oracle's own outlines capture (canvas at (140,230)).
#include <QImage>
#include <cstdio>
#include <vector>
#include "raster.hpp"

int main() {
    const QString d = QString(ORACLE_DIR) + "/jobs/fl1/result/";
    const QImage in = QImage(d + "outlines.png").convertToFormat(QImage::Format_RGB32);
    const QImage out = QImage(d + "outside.png").convertToFormat(QImage::Format_RGB32);
    if (in.isNull() || out.isNull()) { std::printf("SKIP: oracle screenshots missing\n"); return 0; }
    std::vector<uint32_t> buf(768 * 455);
    for (int y = 0; y < 455; ++y) for (int x = 0; x < 768; ++x) buf[size_t(y) * 768 + x] = in.pixel(140 + x, 230 + y) | 0xFF000000u;
    Surface s{buf.data(), 768, 455, 768};
    const int px[4] = {90, 260, 430, 600}, py[4] = {80, 90, 80, 100};
    const uint32_t col[4] = {0xFFED1C24, 0xFF22B14C, 0xFF3F48CC, 0xFFFF7F27};
    for (int i = 0; i < 4; ++i) flood_fill(s, px[i], py[i], col[i]);
    flood_fill(s, 360, 220, 0xFFFFF200);
    int diff = 0;
    for (int y = 0; y < 455; ++y) for (int x = 0; x < 768; ++x) diff += (buf[size_t(y) * 768 + x] & 0xFFFFFF) != (out.pixel(140 + x, 230 + y) & 0xFFFFFF);
    std::printf("flood diff=%d\n%s\n", diff, diff ? "FAIL" : "OK");
    return diff != 0;
}
