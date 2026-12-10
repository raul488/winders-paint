// Selection behaviour against the Windows 7 oracle (oracle/jobs/sel1): the committed pictures after move, delete,
// copy+paste (+move) and crop must equal what Canvas produces from the same starting picture and mouse gestures.
#include <QApplication>
#include <QMouseEvent>
#include <filesystem>
#include "canvas.hpp"
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    const QString root = QString(ORACLE_DIR) + "/jobs/sel1/result/";
    if (!std::filesystem::exists((root + "0_pattern.png").toStdString())) { std::puts("SKIP: oracle captures absent"); return 77; }
    // The oracle screenshot shows the canvas with its top-left at screen (140,230); 455 rows are visible.
    auto canvasOf = [&](const char* n) { return QImage(root + n + ".png").convertToFormat(QImage::Format_RGB32).copy(140, 230, 768, 455); };
    const QImage start = canvasOf("0_pattern");
    CHECK(!start.isNull());
    Document d(768, 455);
    d.image() = start;
    Canvas c(&d);
    c.setColors(qRgb(255, 0, 0), qRgb(255, 255, 255));
    auto mouse = [&](QEvent::Type t, QPoint p, Qt::MouseButton b, Qt::MouseButtons down) {
        QMouseEvent ev(t, QPointF(p), QPointF(p), b, down, Qt::NoModifier);
        QApplication::sendEvent(&c, &ev);
    };
    auto drag = [&](QPoint a, QPoint b) {
        mouse(QEvent::MouseButtonPress, a, Qt::LeftButton, Qt::LeftButton);
        mouse(QEvent::MouseMove, b, Qt::NoButton, Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease, b, Qt::LeftButton, Qt::NoButton);
    };
    auto diff = [&](const char* n) {
        const QImage ref = canvasOf(n);
        int bad = 0;
        for (int y = 0; y < ref.height(); ++y) for (int x = 0; x < ref.width(); ++x) bad += ref.pixel(x, y) != d.image().pixel(x, y);
        std::printf("%-20s diff=%d\n", n, bad);
        return bad;
    };
    int bad = 0;
    c.setTool(Canvas::Tool::Select);
    drag({10, 10}, {70, 70});
    CHECK(c.selection() == QRect(10, 10, 61, 61));
    drag({40, 40}, {240, 100});          // move by (+200,+60)
    c.commitSelection();
    bad += diff("3_committed");
    CHECK(d.undo());
    bad += diff("4_undo");
    drag({10, 10}, {70, 70});
    c.deleteSelection();
    bad += diff("5_del");
    CHECK(d.undo());
    drag({10, 10}, {70, 70});
    const QImage part = c.copySelection();
    c.paste(part);
    CHECK(c.selection() == QRect(0, 0, 61, 61));
    drag({30, 30}, {300, 170});          // move the pasted piece by (+270,+140)
    c.commitSelection();
    bad += diff("8_paste_committed");
    CHECK(d.undo());
    drag({10, 10}, {70, 70});
    c.cropToSelection();
    CHECK(d.image().size() == QSize(61, 61));
    const QImage crop = QImage(root + "9_crop.png").convertToFormat(QImage::Format_RGB32).copy(140, 230, 61, 61);
    // The oracle run had already undone the last pencil stroke (its Ctrl+Z pair after the paste pops that stroke too:
    // paste = 1 step, then one more), so the short red tick at crop x=30, y=18..30 is missing there. Everything else must match.
    int cropBad = 0;
    for (int y = 0; y < 61; ++y) for (int x = 0; x < 61; ++x) cropBad += d.image().pixel(x, y) != crop.pixel(x, y) && !(x == 30 && y >= 18 && y <= 30);
    CHECK(cropBad == 0);
    // Transparent selection (jobs/sel4): red canvas, colour 2 = red, yellow patch; a black outline selected and moved onto it.
    {
        const QString r4 = QString(ORACLE_DIR) + "/jobs/sel4/result/";
        auto cv = [&](const char* n) { return QImage(r4 + n + ".png").convertToFormat(QImage::Format_RGB32).copy(140, 230, 768, 455); };
        Document td(768, 455);
        td.image() = cv("t_orig");
        Canvas tc(&td);
        tc.setColors(qRgb(0, 0, 0), qRgb(237, 28, 36));
        tc.setTransparentSelection(true);
        tc.setTool(Canvas::Tool::Select);
        auto tm = [&](QEvent::Type t, QPoint p, Qt::MouseButton b, Qt::MouseButtons down) {
            QMouseEvent ev(t, QPointF(p), QPointF(p), b, down, Qt::NoModifier);
            QApplication::sendEvent(&tc, &ev);
        };
        tm(QEvent::MouseButtonPress, {30, 20}, Qt::LeftButton, Qt::LeftButton); tm(QEvent::MouseMove, {100, 80}, Qt::NoButton, Qt::LeftButton); tm(QEvent::MouseButtonRelease, {100, 80}, Qt::LeftButton, Qt::NoButton);
        tm(QEvent::MouseButtonPress, {60, 50}, Qt::LeftButton, Qt::LeftButton); tm(QEvent::MouseMove, {280, 90}, Qt::NoButton, Qt::LeftButton); tm(QEvent::MouseButtonRelease, {280, 90}, Qt::LeftButton, Qt::NoButton);
        tc.commitSelection();
        const QImage ref = cv("t_committed");
        int tb = 0;
        for (int y = 0; y < ref.height(); ++y) for (int x = 0; x < ref.width(); ++x) tb += ref.pixel(x, y) != td.image().pixel(x, y);
        std::printf("%-20s diff=%d\n", "transparent move", tb);
        bad += tb;
    }
    // Free-form selection (jobs/sel4): polygon through six mouse positions, then moved by (+200,+80). The original's region
    // differs from the pixel-centre even-odd mask by one boundary pixel (and its moved copy): tolerance 2.
    {
        const QString r4 = QString(ORACLE_DIR) + "/jobs/sel4/result/";
        auto cv = [&](const char* n) { return QImage(r4 + n + ".png").convertToFormat(QImage::Format_RGB32).copy(140, 230, 768, 455); };
        Document fd(768, 455);
        fd.image() = cv("f_orig");
        Canvas fc(&fd);
        fc.setColors(qRgb(0, 0, 0), qRgb(255, 255, 255));
        fc.setTool(Canvas::Tool::FreeSelect);
        auto fm = [&](QEvent::Type t, QPoint p, Qt::MouseButton b, Qt::MouseButtons down) {
            QMouseEvent ev(t, QPointF(p), QPointF(p), b, down, Qt::NoModifier);
            QApplication::sendEvent(&fc, &ev);
        };
        fm(QEvent::MouseButtonPress, {30, 20}, Qt::LeftButton, Qt::LeftButton);
        for (QPoint q : {QPoint(130, 25), QPoint(135, 70), QPoint(110, 115), QPoint(50, 120), QPoint(32, 70), QPoint(30, 22)}) fm(QEvent::MouseMove, q, Qt::NoButton, Qt::LeftButton);
        fm(QEvent::MouseButtonRelease, {30, 22}, Qt::LeftButton, Qt::NoButton);
        fm(QEvent::MouseButtonPress, {80, 70}, Qt::LeftButton, Qt::LeftButton); fm(QEvent::MouseMove, {280, 150}, Qt::NoButton, Qt::LeftButton); fm(QEvent::MouseButtonRelease, {280, 150}, Qt::LeftButton, Qt::NoButton);
        fc.commitSelection();
        const QImage ref = cv("f_committed");
        int fb = 0;
        for (int y = 0; y < ref.height(); ++y) for (int x = 0; x < ref.width(); ++x) fb += ref.pixel(x, y) != fd.image().pixel(x, y);
        std::printf("%-20s diff=%d\n", "free-form move", fb);
        bad += fb > 2;
    }
    std::printf("%s\n", bad ? "FAIL" : "OK");
    return bad != 0;
}
