// The widget's default swatches vs the Windows 7 oracle screenshot (cells start at screen (869,138)).
#include <QApplication>
#include <QImage>
#include <cstdio>
#include <filesystem>
#include "palette_widget.hpp"
#include "palette.hpp"

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    const std::string png = std::string(ORACLE_DIR) + "/jobs/probe3/result/brushes.png";
    if (!std::filesystem::exists(png)) { std::puts("SKIP: oracle capture absent"); return 77; }
    QImage ref(QString::fromStdString(png)); ref = ref.convertToFormat(QImage::Format_RGB32);
    PaletteWidget w; w.show();
    QImage got = w.grab().toImage().convertToFormat(QImage::Format_RGB32);
    int bad = 0;
    for (int y = 0; y < 2 * kCellPitch - 2; ++y)            // the two default rows, gutters included are skipped
        for (int x = 0; x < kPaletteWidth; ++x) {
            if (palette_cell_at(x, y) < 0) continue;
            if (got.pixel(x, y) != ref.pixel(869 + x, 138 + y)) ++bad;
        }
    for (int c = 0; c < kPaletteColumns; ++c) {              // empty custom slots: border pixels only
        const int x = c * kCellPitch;
        if (got.pixel(x, 2 * kCellPitch) != ref.pixel(869 + x, 138 + 2 * kCellPitch)) ++bad;
    }
    std::printf("mismatched pixels: %d\n", bad);
    return bad != 0;
}
