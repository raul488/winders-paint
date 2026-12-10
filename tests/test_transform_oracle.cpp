// Image-menu transforms against the Windows 7 oracle: Rotate/Flip (oracle/jobs/sel2) and Skew (oracle/jobs/sk1, sel2).
// The oracle screenshots show the canvas at screen (140,230), 768x455 pixels visible; larger results are compared on
// that window only.
#include <QImage>
#include <filesystem>
#include <algorithm>
#include "image_ops.hpp"
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

static QImage window(const QString& png) { return QImage(png).convertToFormat(QImage::Format_RGB32).copy(140, 230, 768, 455); }
static QImage full(const QImage& win) {  // 768x480 canvas; rows below the window are still white in the oracle's start picture
    QImage im(768, 480, QImage::Format_RGB32);
    im.fill(Qt::white);
    for (int y = 0; y < win.height(); ++y) for (int x = 0; x < win.width(); ++x) im.setPixel(x, y, win.pixel(x, y));
    return im;
}
static int diff(const QImage& model, const QImage& oracleWin) {
    int bad = 0;
    // A canvas wider than the window brings up a horizontal scroll bar that covers the bottom ~18 rows of the capture.
    const int rows = std::min(model.height(), model.width() > 768 ? 430 : oracleWin.height());
    for (int y = 0; y < rows; ++y)
        for (int x = 0; x < std::min(model.width(), oracleWin.width()); ++x) bad += model.pixel(x, y) != oracleWin.pixel(x, y);
    return bad;
}

int main() {
    const QString r2 = QString(ORACLE_DIR) + "/jobs/sel2/result/", r1 = QString(ORACLE_DIR) + "/jobs/sk1/result/";
    if (!std::filesystem::exists((r2 + "u1_undo1.png").toStdString()) || !std::filesystem::exists((r1 + "orig.png").toStdString())) { std::puts("SKIP: oracle captures absent"); return 77; }
    int bad = 0;
    auto report = [&](const char* n, int d, int tol) { std::printf("%-12s diff=%d%s\n", n, d, d > tol ? "  <-- FAIL" : ""); bad += d > tol; };
    // Rotate / flip of the two-stroke picture (oracle: u1_undo1 is the picture before each transform)
    const QImage pic = full(window(r2 + "u1_undo1.png"));
    report("rotate right", diff(imgops::rotate90_cw(pic), window(r2 + "c_r90.png")), 0);
    report("rotate left", diff(imgops::rotate90_ccw(pic), window(r2 + "c_l90.png")), 0);
    report("rotate 180", diff(imgops::rotate180(pic), window(r2 + "c_r180.png")), 0);
    report("flip vertical", diff(imgops::flip_vertical(pic), window(r2 + "c_fv.png")), 0);
    report("flip horizontal", diff(imgops::flip_horizontal(pic), window(r2 + "c_fh.png")), 0);
    // Skew of a long vertical line (H) and a long horizontal line (V); white corners (colour 2 = white)
    const QImage lines = full(window(r1 + "orig.png"));
    for (int a : {5, 10, 20, 30, -5, -20}) {
        report(("skew H " + std::to_string(a)).c_str(), diff(imgops::skew_horizontal(lines, a, 0xffffffff), window(r1 + "h" + QString::number(a) + ".png")), 0);
        report(("skew V " + std::to_string(a)).c_str(), diff(imgops::skew_vertical(lines, a, 0xffffffff), window(r1 + "v" + QString::number(a) + ".png")), 0);
    }
    // Exposed corners take colour 2 (oracle jobs/sel4: yellow), the picture's own white stays white.
    {
        const QString r4 = QString(ORACLE_DIR) + "/jobs/sel4/result/";
        QImage l(768, 480, QImage::Format_RGB32);
        l.fill(Qt::white);
        for (int x = 20; x <= 120; ++x) l.setPixel(x, 20, qRgb(0, 0, 0));
        for (int y = 20; y <= 100; ++y) l.setPixel(20, y, qRgb(0, 0, 0));
        const QRgb yellow = qRgb(255, 242, 0);
        report("skew H 20 fill", diff(imgops::skew_horizontal(l, 20, yellow), window(r4 + "k_h20.png")), 0);
        report("skew V -20 fill", diff(imgops::skew_vertical(l, -20, yellow), window(r4 + "k_vm20.png")), 0);
    }
    CHECK(imgops::skew_horizontal(lines, 20, 0xffffffff).width() == 943 && imgops::skew_horizontal(lines, -30, 0xffffffff).width() == 1045);
    CHECK(imgops::skew_vertical(lines, 15, 0xffffffff).height() == 686);
    CHECK(imgops::resize_percent(lines, 33, 33).size() == QSize(254, 159) && imgops::resize_percent(lines, 150, 150).size() == QSize(1152, 720));
    std::printf("%s\n", bad ? "FAIL" : "OK");
    return bad != 0;
}
