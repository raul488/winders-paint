// Eraser against the Windows 7 oracle (oracle/jobs/er1/result/erased.png, canvas at screen (140,230)): blue block, white Color 2.
// Horizontal strokes at sides 4/6/8/10, a diagonal at 10, two single clicks at 8.
#include <QApplication>
#include <QImage>
#include <QMouseEvent>
#include <cstdio>
#include "canvas.hpp"
#include "document.hpp"

static void send(Canvas& c, QEvent::Type t, QPoint p, Qt::MouseButton b, Qt::MouseButtons dn) {
    QMouseEvent e(t, QPointF(p), QPointF(p), b, dn, Qt::NoModifier);
    QApplication::sendEvent(&c, &e);
}
static void drag(Canvas& c, QPoint a, QPoint b) {
    send(c, QEvent::MouseButtonPress, a, Qt::LeftButton, Qt::LeftButton);
    for (int i = 1; i <= 10; ++i) send(c, QEvent::MouseMove, a + (b - a) * i / 10, Qt::NoButton, Qt::LeftButton);
    send(c, QEvent::MouseButtonRelease, b, Qt::LeftButton, Qt::NoButton);
}
int main(int argc, char** argv) {
    QApplication app(argc, argv);
    const QImage shot = QImage(QString(ORACLE_DIR) + "/jobs/er1/result/erased.png").convertToFormat(QImage::Format_RGB32);
    const QImage blockShot = QImage(QString(ORACLE_DIR) + "/jobs/er1/result/block.png").convertToFormat(QImage::Format_RGB32);
    if (shot.isNull() || blockShot.isNull()) { std::printf("SKIP: oracle screenshots missing\n"); return 0; }
    Document doc(768, 480);
    for (int y = 0; y < 455; ++y) for (int x = 0; x < 768; ++x) doc.image().setPixel(x, y, blockShot.pixel(140 + x, 230 + y));
    // the block shot still shows the shape's selection frame: repaint the block cleanly (outline 1px black, interior (0,162,232))
    for (int y = 25; y < 260; ++y) for (int x = 15; x < 430; ++x) doc.image().setPixel(x, y, qRgb(255, 255, 255));
    for (int y = 30; y <= 250; ++y) for (int x = 20; x <= 420; ++x)
        doc.image().setPixel(x, y, (x == 20 || x == 420 || y == 30 || y == 250) ? qRgb(0, 0, 0) : qRgb(0, 162, 232));
    Canvas c(&doc);
    c.setColors(qRgb(0, 0, 0), qRgb(255, 255, 255));
    const int sides[4] = {4, 6, 8, 10};
    for (int i = 0; i < 4; ++i) { c.setEraserTool(sides[i]); drag(c, {40, 60 + 30 * i}, {160, 60 + 30 * i}); }
    c.setEraserTool(10); drag(c, {190, 50}, {290, 220});
    c.setEraserTool(8); drag(c, {360, 70}, {360, 70}); drag(c, {380, 100}, {380, 100});
    int diff = 0;
    for (int y = 0; y < 300; ++y) for (int x = 0; x < 450; ++x) diff += doc.image().pixel(x, y) != shot.pixel(140 + x, 230 + y);
    std::printf("eraser diff=%d\n", diff);
    if (diff && getenv("ERASER_DUMP")) for (int y = 0; y < 300; ++y) for (int x = 0; x < 450; ++x) if (doc.image().pixel(x, y) != shot.pixel(140 + x, 230 + y)) std::printf("(%d,%d) model %06x oracle %06x\n", x, y, doc.image().pixel(x, y) & 0xffffff, shot.pixel(140 + x, 230 + y) & 0xffffff);
    std::printf("%s\n", diff == 0 ? "OK" : "FAIL");
    return diff != 0;
}
