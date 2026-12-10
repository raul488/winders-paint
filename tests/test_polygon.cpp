// Polygon tool against the Windows 7 oracle (oracle/jobs/poly1/result/p_c_done.png: three polygons, canvas at screen (140,230)).
// A: drag first edge, 3 clicks, double click closes; B: closed by clicking the first vertex; C: open, finished with Enter.
#include <QApplication>
#include <QImage>
#include <QMouseEvent>
#include <cstdio>
#include "canvas.hpp"
#include "document.hpp"

static void send(Canvas& c, QEvent::Type t, QPoint p, Qt::MouseButton b, Qt::MouseButtons down) {
    QMouseEvent e(t, QPointF(p), QPointF(p), b, down, Qt::NoModifier);
    QApplication::sendEvent(&c, &e);
}
static void drag(Canvas& c, QPoint a, QPoint b) {
    send(c, QEvent::MouseButtonPress, a, Qt::LeftButton, Qt::LeftButton);
    send(c, QEvent::MouseMove, (a + b) / 2, Qt::NoButton, Qt::LeftButton);
    send(c, QEvent::MouseMove, b, Qt::NoButton, Qt::LeftButton);
    send(c, QEvent::MouseButtonRelease, b, Qt::LeftButton, Qt::NoButton);
}
static void click(Canvas& c, QPoint p) {
    send(c, QEvent::MouseMove, p, Qt::NoButton, Qt::NoButton);
    send(c, QEvent::MouseButtonPress, p, Qt::LeftButton, Qt::LeftButton);
    send(c, QEvent::MouseButtonRelease, p, Qt::LeftButton, Qt::NoButton);
}
static void dclick(Canvas& c, QPoint p) {
    click(c, p);
    QMouseEvent e(QEvent::MouseButtonDblClick, QPointF(p), QPointF(p), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&c, &e);
    send(c, QEvent::MouseButtonRelease, p, Qt::LeftButton, Qt::NoButton);
}
int main(int argc, char** argv) {
    QApplication app(argc, argv);
    const QImage shot = QImage(QString(ORACLE_DIR) + "/jobs/poly1/result/p_c_done.png").convertToFormat(QImage::Format_RGB32);
    if (shot.isNull()) { std::printf("SKIP: oracle screenshot missing\n"); return 0; }
    Document doc(768, 480);
    doc.image().fill(Qt::white);
    Canvas c(&doc);
    c.setPolygonTool();
    drag(c, {560, 70}, {680, 70}); click(c, {700, 150}); click(c, {620, 200}); dclick(c, {560, 130});        // A
    drag(c, {300, 220}, {400, 220}); click(c, {420, 290}); click(c, {330, 310}); click(c, {300, 220});       // B
    drag(c, {460, 220}, {560, 240}); click(c, {580, 310}); click(c, {500, 330}); c.finishPolygon(false);     // C
    struct R { const char* n; QRect r; bool exact; } regions[] = {{"A", {550, 60, 160, 160}, true}, {"B", {290, 211, 150, 115}, true}, {"C", {450, 211, 150, 135}, true}};
    int bad = 0;
    for (const R& r : regions) {
        int extra = 0, missing = 0;
        for (int y = r.r.top(); y <= r.r.bottom(); ++y) for (int x = r.r.left(); x <= r.r.right(); ++x) {
            const QRgb o = shot.pixel(140 + x, 230 + y);
            const bool od = qRed(o) + qGreen(o) + qBlue(o) < 384, md = qRed(doc.image().pixel(x, y)) < 128;
            missing += md && !od; extra += od && !md;
        }
        std::printf("polygon %s: model-only=%d oracle-only=%d\n", r.n, missing, extra);
        bad += missing > 0 || (r.exact && extra > 0);
    }
    std::printf("%s\n", bad ? "FAIL" : "OK");
    return bad != 0;
}
