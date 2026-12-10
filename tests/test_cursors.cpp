// Cursor groups of the user's mspaint.exe against oracle job cur1 (GetCursorInfo + DrawIconEx of the real cursor per tool), and the Canvas
// tool -> cursor mapping. Skips without the exe or the gitignored oracle results.
#include <QApplication>
#include <QEnterEvent>
#include <QPainter>
#include <filesystem>
#include "canvas.hpp"
#include "cursors.hpp"

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    const QString root = QString(SOURCE_DIR), oracle = QString(ORACLE_DIR);
    const std::string exePath = (root + "/win7mspaint/mspaint.exe").toStdString(), shots = (oracle + "/jobs/cur1/result/hot.txt").toStdString();
    if (!std::filesystem::exists(exePath) || !std::filesystem::exists(shots)) { std::puts("SKIP: exe or oracle captures absent"); return 77; }
    const PeFile exe = PeFile::load(exePath);
    struct C { const char* shot; uint32_t group; int hx, hy; bool exact; } cs[] = {
        {"pencil", 9273, 0, 15, false}, {"fill", 9271, 1, 12, false}, {"picker", 9269, 0, 14, false}, {"magnifier", 9275, 5, 5, false},
        {"select", 9267, 10, 10, true}, {"art0", 9265, 9, 9, true}, {"art3", 9285, 8, 21, false}, {"text", 9293, 3, 16, true}, {"sel_inside", 9263, 11, 11, false}};
    int bad = 0;
    for (auto c : cs) {
        QPoint hot;
        const QImage im = cursors::decode(exe, c.group, &hot);
        const QImage cap = QImage(oracle + "/jobs/cur1/result/" + c.shot + ".png").convertToFormat(QImage::Format_RGB32);
        int diff = 0;
        if (c.exact) {
            QImage w(48, 48, QImage::Format_RGB32); w.fill(Qt::white);
            QPainter p(&w); p.drawImage(0, 0, im); p.end();
            for (int y = 0; y < 48; ++y) for (int x = 0; x < 48; ++x) diff += w.pixel(x, y) != cap.pixel(x, y);
        }
        const bool ok = !im.isNull() && im.size() == QSize(32, 32) && hot == QPoint(c.hx, c.hy) && diff == 0;
        std::printf("%s %s -> group %u: hot %d,%d, %d px differ\n", ok ? "ok  " : "FAIL", c.shot, c.group, hot.x(), hot.y(), diff);
        bad += !ok;
    }
    Document doc(100, 100);
    Canvas canvas(&doc);
    canvas.loadCursors(exe);
    using T = Canvas::Tool;
    struct M { T tool; QPoint hot; } maps[] = {{T::Pencil, {0, 15}}, {T::Fill, {1, 12}}, {T::Picker, {0, 14}}, {T::Magnifier, {5, 5}}, {T::Text, {3, 16}},
        {T::Select, {10, 10}}, {T::FreeSelect, {10, 10}}, {T::Shape, {10, 10}}, {T::Curve, {10, 10}}, {T::Polygon, {10, 10}}};
    for (auto m : maps) {
        canvas.setTool(m.tool);
        QEnterEvent e(QPointF(5, 5), QPointF(5, 5), QPointF(5, 5));
        QApplication::sendEvent(&canvas, &e);
        const bool ok = canvas.cursor().hotSpot() == m.hot;
        std::printf("%s tool %d cursor hot %d,%d\n", ok ? "ok  " : "FAIL", int(m.tool), canvas.cursor().hotSpot().x(), canvas.cursor().hotSpot().y());
        bad += !ok;
    }
    canvas.setEraserTool(8);
    QEnterEvent e(QPointF(5, 5), QPointF(5, 5), QPointF(5, 5));
    QApplication::sendEvent(&canvas, &e);
    bad += canvas.cursor().shape() != Qt::BlankCursor;  // oracle: the eraser has no cursor image
    return bad != 0;
}
