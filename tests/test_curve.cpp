// Curve tool geometry against the Windows 7 oracle (oracle/jobs/curve1/result, canvas at screen (140,230)).
#include <QApplication>
#include <QImage>
#include <QMouseEvent>
#include "canvas.hpp"
#include "document.hpp"
#include <cstdio>
#include <vector>
#include "shapes.hpp"

static void drag(Canvas& c, QPoint a, QPoint b) {
    auto send = [&](QEvent::Type t, QPoint p, Qt::MouseButton bt, Qt::MouseButtons dn) { QMouseEvent e(t, QPointF(p), QPointF(p), bt, dn, Qt::NoModifier); QApplication::sendEvent(&c, &e); };
    send(QEvent::MouseButtonPress, a, Qt::LeftButton, Qt::LeftButton);
    send(QEvent::MouseMove, (a + b) / 2, Qt::NoButton, Qt::LeftButton);
    send(QEvent::MouseMove, b, Qt::NoButton, Qt::LeftButton);
    send(QEvent::MouseButtonRelease, b, Qt::LeftButton, Qt::NoButton);
}
int main(int argc, char** argv) {
    QApplication app(argc, argv);
    const QString d = QString(ORACLE_DIR) + "/jobs/curve1/result/";
    struct C { const char* png; shapes::Pt p0, c1, c2, p3; } cases[] = {
        {"ca_bend1", {20, 70}, {120, 10}, {120, 10}, {220, 70}},   // one bend: both control points at the drag end
        {"cb_bend1", {20, 70}, {80, 30}, {80, 30}, {220, 100}},
        {"cb_bend2", {20, 70}, {80, 30}, {160, 160}, {220, 100}},  // second bend moves c2
        {"cc_click", {20, 70}, {120, 10}, {180, 110}, {220, 70}},  // a click (no drag) is a bend at that point
        {"cf_diag", {20, 70}, {200, 20}, {10, 220}, {220, 170}},
    };
    int bad = 0;
    for (const C& c : cases) {
        const QImage shot = QImage(d + c.png + ".png").convertToFormat(QImage::Format_RGB32);
        if (shot.isNull()) { std::printf("SKIP %s: oracle screenshot missing\n", c.png); continue; }
        std::vector<uint32_t> buf(768 * 455, 0);
        shapes::draw_curve({buf.data(), 768, 455, 768}, c.p0, c.c1, c.c2, c.p3, 1);
        int model = 0, oracle = 0, diff = 0;
        for (int y = 0; y < 300; ++y) for (int x = 0; x < 300; ++x) {
            const bool m = buf[size_t(y) * 768 + x] != 0, o = (shot.pixel(140 + x, 230 + y) & 0xFFFFFF) == 0;  // pure black: the dashed frame is grey
            model += m; oracle += o; diff += m != o;
        }
        std::printf("%-9s model=%d oracle=%d diff=%d\n", c.png, model, oracle, diff);
        bad += diff > 20;  // approximate: flatten/rasteriser differences of 6-19 pixels
    }
    {   // The same curve through the Canvas tool: line, two bends (cb_bend2)
        Document doc(768, 480);
        doc.image().fill(Qt::white);
        Canvas c(&doc);
        c.setCurveTool();
        drag(c, {20, 70}, {220, 100}); drag(c, {80, 100}, {80, 30}); drag(c, {10, 10}, {160, 160});
        std::vector<uint32_t> ref(768 * 480, 0xFFFFFFFF);
        shapes::draw_curve({ref.data(), 768, 480, 768}, {20, 70}, {80, 30}, {160, 160}, {220, 100}, 0xFF000000);
        int diff = 0;
        for (int y = 0; y < 480; ++y) for (int x = 0; x < 768; ++x) diff += (doc.image().pixel(x, y) & 0xFFFFFF) != (ref[size_t(y) * 768 + x] & 0xFFFFFF);
        std::printf("canvas curve tool diff=%d\n", diff);
        bad += diff != 0;
    }
    std::printf("%s\n", bad ? "FAIL" : "OK");
    return bad != 0;
}
