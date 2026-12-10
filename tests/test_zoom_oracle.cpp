// Zoom-out view (50/25/12.5 %) against oracle job zoom2: the Canvas must draw imgops::resize_to of the picture at floor(size/N);
// the original is within +-1 per channel of that (docs/PLAN.md "Zoom-out").
#include <QApplication>
#include <filesystem>
#include "canvas.hpp"

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    const QString root = QString(ORACLE_DIR) + "/jobs/zoom2/result/";
    if (!std::filesystem::exists((root + "test.bmp").toStdString())) { std::puts("SKIP: oracle captures absent"); return 77; }
    Document d;
    QString err;
    if (!d.load(root + "test.bmp", &err)) { std::fprintf(stderr, "load: %s\n", qPrintable(err)); return 1; }
    Canvas c(&d);
    struct Case { const char* shot; int level, w, h; } cases[] = {{"z50", 0, 200, 150}, {"z25", -1, 100, 75}, {"z12", -2, 50, 37}};
    int bad = 0;
    for (auto k : cases) {
        c.setZoom(k.level);
        const QImage got = c.grab().toImage().convertToFormat(QImage::Format_RGB32);
        const QImage shot = QImage(root + k.shot + ".png").convertToFormat(QImage::Format_RGB32);
        int n = 0, mx = 0;
        if (got.size() != QSize(k.w, k.h)) n = -1;
        else for (int y = 0; y < k.h; ++y) for (int x = 0; x < k.w; ++x) {
            const QRgb a = got.pixel(x, y), b = shot.pixel(140 + x, 230 + y);
            const int dd = std::max({std::abs(qRed(a) - qRed(b)), std::abs(qGreen(a) - qGreen(b)), std::abs(qBlue(a) - qBlue(b))});
            if (dd) { ++n; mx = std::max(mx, dd); }
        }
        const bool ok = n >= 0 && mx <= 1;
        std::printf("%s %s: %d px differ (max %d)\n", ok ? "ok  " : "FAIL", k.shot, n, mx);
        bad += !ok;
    }
    return bad != 0;
}
