#include <QApplication>
#include <QMouseEvent>
#include "canvas.hpp"
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    Document d(20, 20);
    for (int y = 0; y < 20; ++y) for (int x = 0; x < 20; ++x) d.image().setPixel(x, y, qRgb(x * 10, y * 10, 7));
    const QImage orig = d.image();
    Canvas c(&d);
    c.setColors(qRgb(0, 0, 0), qRgb(255, 0, 255));
    auto mouse = [&](QEvent::Type t, QPoint p, Qt::MouseButton b, Qt::MouseButtons down) {
        QMouseEvent ev(t, QPointF(p), QPointF(p), b, down, Qt::NoModifier);
        QApplication::sendEvent(&c, &ev);
    };
    auto drag = [&](QPoint a, QPoint b) {
        mouse(QEvent::MouseButtonPress, a, Qt::LeftButton, Qt::LeftButton);
        mouse(QEvent::MouseMove, b, Qt::NoButton, Qt::LeftButton);
        mouse(QEvent::MouseButtonRelease, b, Qt::LeftButton, Qt::NoButton);
    };
    c.setTool(Canvas::Tool::Select);
    drag({2, 3}, {5, 6});
    CHECK(c.hasSelection() && c.selection() == QRect(2, 3, 4, 4));  // both corner pixels included
    CHECK(d.image() == orig);                                        // selecting alone does not touch the picture
    const QImage part = c.copySelection();
    CHECK(part == orig.copy(2, 3, 4, 4));
    // move: press inside, drag by (+10, +5)
    drag({3, 4}, {13, 9});
    CHECK(c.selection() == QRect(12, 8, 4, 4));
    CHECK(d.image().pixel(2, 3) == qRgb(255, 0, 255) && d.image().pixel(5, 6) == qRgb(255, 0, 255));  // hole = colour 2
    CHECK(d.image().pixel(12, 8) == orig.pixel(2, 3) && d.image().pixel(15, 11) == orig.pixel(5, 6));
    CHECK(c.copySelection() == part);
    // undo restores the picture from before the move
    c.commitSelection();
    CHECK(d.undo() && d.image() == orig);   // first undo: floating piece back in place
    CHECK(d.undo() && d.image() == orig);   // second undo: the lift itself (same picture; oracle jobs sel2/sel3)
    // delete fills with colour 2
    c.selectRect(QRect(0, 0, 3, 2));
    c.deleteSelection();
    CHECK(!c.hasSelection() && d.image().pixel(2, 1) == qRgb(255, 0, 255) && d.image().pixel(3, 1) == orig.pixel(3, 1));
    CHECK(d.undo() && d.image() == orig);
    // flip / invert / rotate of a selection
    c.selectRect(QRect(0, 0, 4, 2));
    c.flip(true);
    CHECK(d.image().pixel(0, 0) == orig.pixel(3, 0) && d.image().pixel(0, 0) != orig.pixel(0, 0));
    c.commitSelection();
    CHECK(d.undo() && d.image() == orig);
    c.flip(false);  // no selection: whole picture
    CHECK(d.image().pixel(0, 0) == orig.pixel(0, 19));
    c.rotate(90);
    CHECK(d.undo() && d.undo() && d.image() == orig);
    // paste lands at the top-left as a floating selection; crop keeps the selection only
    c.paste(part);
    CHECK(c.hasSelection() && c.selection() == QRect(0, 0, 4, 4) && d.image().copy(0, 0, 4, 4) == part);
    c.cropToSelection();
    CHECK(d.image().size() == QSize(4, 4) && d.image() == part);
    CHECK(d.undo() && d.image().size() == QSize(20, 20));
    c.selectAll();
    CHECK(c.selection() == QRect(0, 0, 20, 20));
    std::puts("OK");
}
