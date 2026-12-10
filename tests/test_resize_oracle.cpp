// Resize kernel against oracle job rs2 (48x32 noise resized to 22 sizes by the Windows 7 dialog). Enlargement must be exact; reduction is
// exact for N = 2, 4, 4/3 and within +-1 elsewhere (docs/PLAN.md, Resize kernel).
#include "image_ops.hpp"
#include <QImage>
#include <QString>
#include <cstdio>
#include <filesystem>
#include <cstdlib>

int main() {
    const QString root = QString(ORACLE_DIR) + "/jobs/rs2/result/";
    if (!std::filesystem::exists((root + "noise.bmp").toStdString())) { std::puts("SKIP: oracle captures absent"); return 77; }
    const QImage src = QImage(root + "noise.bmp").convertToFormat(QImage::Format_RGB32);
    struct Case { int w, h; bool exact; } cases[] = {
        {36, 32, true}, {24, 32, true}, {12, 32, true}, {48, 24, true}, {48, 16, true}, {48, 12, true}, {48, 8, true},
        {32, 32, false}, {16, 32, false}, {8, 32, false}, {5, 32, false}, {24, 16, false}, {17, 11, false},
        {60, 32, true}, {72, 32, true}, {96, 32, true}, {144, 32, true}, {48, 48, true}, {48, 64, true}, {48, 96, true}, {96, 64, true}, {70, 45, true}};
    int bad = 0;
    for (auto c : cases) {
        const QImage want = QImage(root + QString("w%1_h%2.bmp").arg(c.w).arg(c.h)).convertToFormat(QImage::Format_RGB32);
        const QImage got = imgops::resize_to(src, c.w, c.h);
        int n = 0, mx = 0;
        if (got.size() != want.size()) { n = -1; }
        else for (int y = 0; y < got.height(); ++y) for (int x = 0; x < got.width(); ++x) {
            const QRgb a = got.pixel(x, y), b = want.pixel(x, y);
            const int d = std::max({std::abs(qRed(a) - qRed(b)), std::abs(qGreen(a) - qGreen(b)), std::abs(qBlue(a) - qBlue(b))});
            if (d) { ++n; mx = std::max(mx, d); }
        }
        const bool ok = n == 0 || (!c.exact && n > 0 && mx <= 1);
        std::printf("%s %dx%d: %d px differ (max %d)\n", ok ? "ok  " : "FAIL", c.w, c.h, n, mx);
        bad += !ok;
    }
    std::printf("%s\n", bad ? "FAIL" : "OK");
    return bad != 0;
}
