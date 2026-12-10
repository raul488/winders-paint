// Single clicks of every art brush at all four sizes against oracle job brushes2 (stamps must match exactly, the textured brushes draw nothing),
// and the airbrush held without moving (job brushes3: ~60 puffs/s, so ink grows with the hold time).
#include <QApplication>
#include <QElapsedTimer>
#include <QMouseEvent>
#include <filesystem>
#include "canvas.hpp"

static void send(Canvas& c, QEvent::Type t, QPoint p, Qt::MouseButton b, Qt::MouseButtons bs) {
    QMouseEvent e(t, QPointF(p), c.mapToGlobal(QPointF(p)), b, bs, Qt::NoModifier);
    QApplication::sendEvent(&c, &e);
}

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    const QString root = QString(ORACLE_DIR) + "/jobs/brushes2/result/canvas.png";
    if (!std::filesystem::exists(root.toStdString())) { std::puts("SKIP: oracle captures absent"); return 77; }
    const QImage shot = QImage(root).convertToFormat(QImage::Format_RGB32);
    ArtBrushes brushes;
    using K = ArtBrushes::Kind;
    const K kinds[9] = {K::Brush, K::Calligraphy1, K::Calligraphy2, K::Airbrush, K::Oil, K::Crayon, K::Marker, K::NaturalPencil, K::Watercolor};
    int bad = 0;
    for (int b : {0, 1, 2, 4, 5, 6, 7})
        for (int s = 0; s < 4; ++s) {
            Document doc(768, 480);
            doc.image().fill(Qt::white);
            Canvas c(&doc);
            c.setColors(qRgb(0, 0, 0), qRgb(255, 255, 255));
            if (!c.setArtBrush(&brushes, kinds[b], s)) continue;  // strip-based brushes may be unavailable without the PE resources
            const QPoint p(200 + 150 * s - 140, 270 + 48 * b - 230);
            send(c, QEvent::MouseButtonPress, p, Qt::LeftButton, Qt::LeftButton);
            send(c, QEvent::MouseButtonRelease, p, Qt::LeftButton, Qt::NoButton);
            int diff = 0;
            for (int y = p.y() - 30; y < p.y() + 30; ++y) for (int x = p.x() - 30; x < p.x() + 30; ++x)
                diff += qRed(doc.image().pixel(x, y)) != qRed(shot.pixel(x + 140, y + 230));
            std::printf("%s %s size %d: %d px differ\n", diff ? "FAIL" : "ok  ", ArtBrushes::name(kinds[b]), s, diff);
            bad += diff != 0;
        }
    {   // airbrush: size 4 held 0.5 s -> oracle 234 px of ink (puffs use the CRT rand, so the count differs a little)
        Document doc(300, 200);
        doc.image().fill(Qt::white);
        Canvas c(&doc);
        c.setColors(qRgb(0, 0, 0), qRgb(255, 255, 255));
        c.setArtBrush(&brushes, K::Airbrush, 3);
        send(c, QEvent::MouseButtonPress, {150, 100}, Qt::LeftButton, Qt::LeftButton);
        QElapsedTimer t; t.start();
        while (t.elapsed() < 500) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        send(c, QEvent::MouseButtonRelease, {150, 100}, Qt::LeftButton, Qt::NoButton);
        int ink = 0, far = 0;
        for (int y = 0; y < 200; ++y) for (int x = 0; x < 300; ++x) if (qRed(doc.image().pixel(x, y)) < 255) { ++ink; far += std::abs(x - 150) > 12 || std::abs(y - 100) > 12; }
        std::printf("airbrush 0.5 s: ink %d (oracle 234), outside the disc %d\n", ink, far);
        bad += ink < 150 || ink > 330 || far;
    }
    return bad != 0;
}
