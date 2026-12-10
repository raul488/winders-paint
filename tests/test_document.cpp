#include <QPlainTextEdit>
#include <QApplication>
#include <QTemporaryDir>
#include <QMouseEvent>
#include <QWidget>
#include "canvas.hpp"

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

static QImage pattern() {
    QImage im(37, 23, QImage::Format_RGB32);  // odd sizes catch stride/rounding bugs
    for (int y = 0; y < im.height(); ++y)
        for (int x = 0; x < im.width(); ++x) im.setPixel(x, y, qRgb(x * 7 % 256, y * 11 % 256, (x ^ y) * 5 % 256));
    return im;
}

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    QTemporaryDir dir;
    CHECK(dir.isValid());

    Document d;
    d.image() = pattern();
    for (const char* ext : {"png", "bmp"}) {  // lossless formats must round-trip every pixel
        const QString p = dir.filePath(QString("t.") + ext);
        QString err;
        CHECK(d.save(p, &err));
        Document back;
        CHECK(back.load(p, &err));
        CHECK(back.image() == d.image());
    }
    {   // history depth 50 (oracle jobs/undo1)
        Document h;
        for (int i = 0; i < 120; ++i) { h.snapshot(); h.image().setPixel(i, 0, qRgb(0, 0, 0)); }
        int n = 0;
        while (h.undo()) ++n;
        CHECK(n == 50);
        CHECK(h.image().pixel(69, 0) == qRgb(0, 0, 0) && h.image().pixel(70, 0) == qRgb(255, 255, 255));  // 70 dots remain, like the oracle
        int r = 0;
        while (h.redo()) ++r;
        CHECK(r == 50);
    }
    Document bad;
    QString err;
    CHECK(!bad.load(dir.filePath("missing.png"), &err) && !err.isEmpty());
    CHECK(!d.save(dir.filePath("no/such/dir/x.png"), &err));

    Canvas c(&d);
    CHECK(c.size() == d.image().size());
    CHECK(c.grab().toImage().convertToFormat(QImage::Format_RGB32) == d.image());  // 100% is pixel-exact

    c.setZoom(3);
    CHECK(c.size() == d.image().size() * 3);
    QImage z = c.grab().toImage().convertToFormat(QImage::Format_RGB32);
    for (int y = 0; y < z.height(); ++y)
        for (int x = 0; x < z.width(); ++x) CHECK(z.pixel(x, y) == d.image().pixel(x / 3, y / 3));  // nearest neighbour, no smoothing

    c.setZoom(100); CHECK(c.zoom() == Canvas::kMaxZoom);
    c.setZoom(-5);  CHECK(c.zoom() == Canvas::kMinZoom);
    CHECK(c.size() == QSize(37 / 8, 23 / 8));  // 12.5 %: floored (oracle jobs/zoom2: 300 -> 37)
    c.setZoom(1); c.zoomOut(); CHECK(c.zoom() == 0 && c.size() == QSize(18, 11));
    {   // magnifier: left click zooms in one step, right click out
        const QImage before = d.image();
        c.setZoom(1); c.setMagnifierTool();
        QMouseEvent m(QEvent::MouseButtonPress, QPointF(5, 5), c.mapToGlobal(QPointF(5, 5)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&c, &m);
        CHECK(c.zoom() == 2);
        QMouseEvent r(QEvent::MouseButtonPress, QPointF(5, 5), c.mapToGlobal(QPointF(5, 5)), Qt::RightButton, Qt::RightButton, Qt::NoModifier);
        QApplication::sendEvent(&c, &r); QApplication::sendEvent(&c, &r);
        CHECK(c.zoom() == 0);
        CHECK(d.image() == before);  // clicks never touch the picture
    }
    {   // Text tool (oracle jobs/text1): drag box inclusive of both corners, opaque fills with colour 2, text only inside, one undo step
        Document td(120, 60);
        td.image().fill(qRgb(255, 255, 255));
        Canvas tc(&td);
        tc.setColors(qRgb(0, 0, 0), qRgb(255, 242, 0));
        tc.setTextTool();
        QRect got;
        QObject::connect(&tc, &Canvas::textBox, [&](QRect b) { got = b; });
        auto ev = [&](QEvent::Type t, QPoint p) { QMouseEvent m(t, QPointF(p), tc.mapToGlobal(QPointF(p)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier); QApplication::sendEvent(&tc, &m); };
        ev(QEvent::MouseButtonPress, {10, 10}); ev(QEvent::MouseMove, {40, 30}); ev(QEvent::MouseMove, {60, 40}); ev(QEvent::MouseButtonRelease, {60, 40});
        CHECK(got == QRect(10, 10, 51, 31));
        CHECK(td.image() == [&] { QImage w(td.image()); w.fill(qRgb(255, 255, 255)); return w; }());  // the drag draws nothing (no pencil fall-through)
        tc.setTextOptions(QFont("Sans", 9), true);
        tc.commitText(got, "Hi Wii");
        CHECK(td.image().pixel(10, 10) != qRgb(255, 255, 255) && td.image().pixel(60, 40) == qRgb(255, 242, 0));  // opaque box incl. both corners
        CHECK(td.image().pixel(9, 10) == qRgb(255, 255, 255) && td.image().pixel(61, 40) == qRgb(255, 255, 255) && td.image().pixel(10, 41) == qRgb(255, 255, 255));
        bool ink = false;
        for (int y = 10; y < 41; ++y) for (int x = 10; x < 61; ++x) ink |= td.image().pixel(x, y) != qRgb(255, 242, 0);
        CHECK(ink);
        CHECK(td.undo() && td.image().pixel(60, 40) == qRgb(255, 255, 255) && !td.canUndo());
        tc.setTextOptions(QFont("Sans", 9), false);
        tc.commitText(got, "Hi");
        CHECK(td.image().pixel(60, 40) == qRgb(255, 255, 255));  // transparent leaves the picture
        // in-place editor: the drag opened it; typing then clicking outside the box commits once, the next click starts a new box
        auto* ed = tc.findChild<QPlainTextEdit*>();
        CHECK(ed && tc.textEditing() && ed->geometry() == QRect(9, 9, 53, 33));
        td.image().fill(qRgb(255, 255, 255));
        ed->insertPlainText("Hello");
        ev(QEvent::MouseButtonPress, {100, 50}); ev(QEvent::MouseButtonRelease, {100, 50});
        CHECK(!tc.textEditing());
        bool ink2 = false;
        for (int y = 10; y < 41; ++y) for (int x = 10; x < 61; ++x) ink2 |= td.image().pixel(x, y) != qRgb(255, 255, 255);
        CHECK(ink2 && td.image().pixel(100, 50) == qRgb(255, 255, 255));
        tc.finishText();  // nothing open: no-op
        ev(QEvent::MouseButtonPress, {20, 20}); ev(QEvent::MouseButtonRelease, {20, 20});  // a plain click still opens a usable box
        ed = tc.findChild<QPlainTextEdit*>();
        CHECK(ed && ed->width() > 30 && ed->height() > 8);
        const int h0 = ed->height();
        ed->insertPlainText("one\ntwo\nthree");
        CHECK(ed->height() > h0);  // grows with the lines typed
        tc.finishText();
    }
    // tools, driven by real mouse events at 2x zoom
    {
        Document td(20, 20);
        Canvas tc(&td);
        tc.setZoom(2);
        auto send = [&](QEvent::Type t, QPoint pos, Qt::MouseButton b, Qt::MouseButtons down) {
            QMouseEvent ev(t, QPointF(pos), QPointF(pos), b, down, Qt::NoModifier);
            QApplication::sendEvent(&tc, &ev);
        };
        tc.setTool(Canvas::Tool::Pencil);
        send(QEvent::MouseButtonPress, {2, 2}, Qt::LeftButton, Qt::LeftButton);   // image pixel (1,1)
        send(QEvent::MouseMove, {20, 2}, Qt::NoButton, Qt::LeftButton);          // drag to (10,1)
        send(QEvent::MouseButtonRelease, {20, 2}, Qt::LeftButton, Qt::NoButton);
        for (int x = 1; x <= 10; ++x) CHECK(td.image().pixel(x, 1) == qRgb(0, 0, 0));
        CHECK(td.image().pixel(11, 1) == qRgb(255, 255, 255) && td.image().pixel(0, 1) == qRgb(255, 255, 255));
        send(QEvent::MouseMove, {30, 30}, Qt::NoButton, Qt::NoButton);           // no stroke: moving does nothing
        CHECK(td.image().pixel(15, 15) == qRgb(255, 255, 255));
        send(QEvent::MouseButtonPress, {30, 8}, Qt::RightButton, Qt::RightButton);  // right button = color 2 (white)
        send(QEvent::MouseMove, {30, 8}, Qt::NoButton, Qt::RightButton);
        send(QEvent::MouseButtonRelease, {30, 8}, Qt::RightButton, Qt::NoButton);
        tc.setTool(Canvas::Tool::Fill);
        send(QEvent::MouseButtonPress, {10, 30}, Qt::LeftButton, Qt::LeftButton);  // fill white area with black
        send(QEvent::MouseButtonRelease, {10, 30}, Qt::LeftButton, Qt::NoButton);
        CHECK(td.image().pixel(5, 15) == qRgb(0, 0, 0) && td.image().pixel(19, 19) == qRgb(0, 0, 0));
    }
    std::puts("OK");
}
