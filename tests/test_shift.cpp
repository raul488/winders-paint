// Shift-constrained shape drags against the Windows 7 oracle (oracle/jobs/fill1/result/shift.png, canvas at screen (140,230)).
#include <QApplication>
#include <QImage>
#include <QMouseEvent>
#include <cstdio>
#include "canvas.hpp"
#include "document.hpp"

static void send(Canvas& c, QEvent::Type t, QPoint p, Qt::MouseButton b, Qt::MouseButtons down) {
    QMouseEvent e(t, QPointF(p), QPointF(p), b, down, Qt::ShiftModifier);
    QApplication::sendEvent(&c, &e);
}
int main(int argc, char** argv) {
    QApplication app(argc, argv);
    const QImage shot = QImage(QString(ORACLE_DIR) + "/jobs/fill1/result/shift.png").convertToFormat(QImage::Format_RGB32);
    if (shot.isNull()) { std::printf("SKIP: oracle screenshot missing\n"); return 0; }
    struct Case { shapes::Id id; QPoint a, b; QRect cmp; } cases[] = {
        {shapes::Id::Line, {20, 370}, {160, 395}, {10, 360, 160, 30}},      // -> horizontal, length 140
        {shapes::Id::Rectangle, {200, 360}, {300, 410}, {190, 356, 120, 64}},  // -> 50x50
        {shapes::Id::Oval, {340, 360}, {450, 420}, {330, 356, 130, 70}},    // -> circle 60
        {shapes::Id::Line, {500, 370}, {560, 440}, {504, 374, 58, 58}},     // -> 45 degrees, 65,65 (handles excluded)
    };
    int bad = 0;
    for (const Case& k : cases) {
        Document doc(768, 480);
        doc.image().fill(Qt::white);
        Canvas c(&doc);
        c.setShape(k.id);
        send(c, QEvent::MouseButtonPress, k.a, Qt::LeftButton, Qt::LeftButton);
        send(c, QEvent::MouseMove, (k.a + k.b) / 2, Qt::NoButton, Qt::LeftButton);
        send(c, QEvent::MouseMove, k.b, Qt::NoButton, Qt::LeftButton);
        send(c, QEvent::MouseButtonRelease, k.b, Qt::LeftButton, Qt::NoButton);
        int d = 0;
        for (int y = k.cmp.top(); y <= k.cmp.bottom(); ++y) for (int x = k.cmp.left(); x <= k.cmp.right(); ++x) {
            const QRgb o = shot.pixel(140 + x, 230 + y), m = doc.image().pixel(x, y);
            d += (qRed(o) + qGreen(o) + qBlue(o) < 384) != (qRed(m) < 128);
        }
        std::printf("shift %d diff=%d\n", int(k.id), d);
        if (d > 2 && getenv("SHIFT_DUMP")) for (int y = k.cmp.top(); y <= k.cmp.bottom(); ++y) { for (int x = k.cmp.left(); x <= k.cmp.right(); ++x) { const QRgb o = shot.pixel(140 + x, 230 + y), m = doc.image().pixel(x, y); const bool ob = qRed(o) + qGreen(o) + qBlue(o) < 384, mb = qRed(m) < 128; putchar(ob == mb ? (ob ? 0x23 : 0x2e) : (ob ? 0x4f : 0x4d)); } putchar(10); }
        bad += d > (k.id == shapes::Id::Oval ? 45 : 2);  // oval: the known flatten approximation
    }
    std::printf("%s\n", bad ? "FAIL" : "OK");
    return bad != 0;
}
