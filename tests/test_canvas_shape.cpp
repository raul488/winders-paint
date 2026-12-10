// The Shape tool on the canvas: a synthetic press-drag-release must leave exactly what shapes::draw_outline draws,
// at 100% and zoomed, dragging in any direction, with the left (color 1) and right (color 2) buttons.
#include <QImage>
#include <QApplication>
#include <filesystem>
#include <QMouseEvent>
#include <cstdio>
#include <vector>
#include "canvas.hpp"

namespace {
void send(Canvas& c, QEvent::Type t, QPoint p, Qt::MouseButton b, Qt::MouseButtons down) {
    QMouseEvent e(t, QPointF(p), QPointF(p), b, down, Qt::NoModifier);
    QApplication::sendEvent(&c, &e);
}
int run(shapes::Id id, int zoom, QPoint a, QPoint b, Qt::MouseButton btn, QRgb c1, QRgb c2, const char* what) {
    Document doc(160, 140);
    doc.image().fill(Qt::white);
    Canvas c(&doc);
    c.setZoom(zoom);
    c.setColors(c1, c2);
    c.setShape(id);
    // image pixel (x,y) is hit at the middle of its zoomed cell
    auto at = [&](QPoint p) { return p * zoom + QPoint(zoom / 2, zoom / 2); };
    send(c, QEvent::MouseButtonPress, at(a), btn, btn);
    send(c, QEvent::MouseMove, at((a + b) / 2), Qt::NoButton, btn);  // an intermediate preview must not leave residue
    send(c, QEvent::MouseMove, at(b), Qt::NoButton, btn);
    send(c, QEvent::MouseButtonRelease, at(b), btn, Qt::NoButton);
    std::vector<uint32_t> ref(160 * 140, 0xFFFFFFFF);
    Surface s{ref.data(), 160, 140, 160};
    const uint32_t col = 0xFF000000 | (btn == Qt::LeftButton ? c1 : c2);
    if (id == shapes::Id::Line) shapes::draw_outline(s, id, a.x(), a.y(), b.x(), b.y(), col);  // a line keeps its direction
    else shapes::draw_outline(s, id, std::min(a.x(), b.x()), std::min(a.y(), b.y()), std::max(a.x(), b.x()), std::max(a.y(), b.y()), col);
    int diff = 0;
    for (int y = 0; y < 140; ++y)
        for (int x = 0; x < 160; ++x) diff += doc.image().pixel(x, y) != ref[size_t(y) * 160 + x];
    std::printf("%-28s diff=%d\n", what, diff);
    return diff != 0;
}
}  // namespace

// Pencil vs the oracle (oracle/jobs/pencil): ten single-jump lines, both directions, all exact under the GDI rule.
int pencil_vs_oracle() {
    const std::string png = std::string(ORACLE_DIR) + "/jobs/pencil/result/pencil.png";
    if (!std::filesystem::exists(png)) { std::puts("pencil: SKIP (oracle capture absent)"); return 0; }
    QImage ref(QString::fromStdString(png)); ref = ref.convertToFormat(QImage::Format_RGB32);
    const int geo[6][2] = {{120, 40}, {120, -37}, {37, 120}, {-37, 120}, {100, 67}, {61, 59}};
    Document doc(1000, 700);
    doc.image().fill(Qt::white);
    Canvas c(&doc);  // default tool: Pencil, colour 1 black
    const QPoint shift(-100, -200);  // screen -> image
    int i = 0, bad = 0, lines = 0;
    for (const auto& g : geo)
        for (int rev = 0; rev < 2; ++rev, ++i) {
            const int cx = 200 + 140 * (i % 6), cy = 300 + 140 * (i / 6);
            QPoint a(cx, cy + 70), b(cx + g[0], cy + 70 + g[1]);
            if (rev) std::swap(a, b);
            // two captures start at the canvas edge and left nothing; skip lines the oracle did not draw
            if (qRed(ref.pixel(a)) > 20 && qRed(ref.pixel(b)) > 20) continue;
            send(c, QEvent::MouseButtonPress, a + shift, Qt::LeftButton, Qt::LeftButton);
            send(c, QEvent::MouseMove, b + shift, Qt::NoButton, Qt::LeftButton);
            send(c, QEvent::MouseButtonRelease, b + shift, Qt::LeftButton, Qt::NoButton);
            int diff = 0;
            for (int y = std::min(a.y(), b.y()) - 3; y <= std::max(a.y(), b.y()) + 3; ++y)
                for (int x = std::min(a.x(), b.x()) - 3; x <= std::max(a.x(), b.x()) + 3; ++x)
                    diff += (qRed(ref.pixel(x, y)) < 20) != (qRed(doc.image().pixel(QPoint(x, y) + shift)) < 20);
            std::printf("pencil %3d,%-4d %s diff=%d\n", g[0], g[1], rev ? "rev" : "fwd", diff);
            bad += diff != 0; ++lines;
        }
    std::printf("pencil: %d lines compared\n", lines);
    return bad + (lines < 8);
}

// Art brushes on the canvas: the stroke composited in the stroke colour must equal the renderer's plane blended
// source-over onto white; and the preview must not leave residue from earlier mouse moves.
int art_brush_on_canvas() {
    ArtBrushes brushes;  // no exe: Marker only
    Document doc(300, 200);
    doc.image().fill(Qt::white);
    Canvas c(&doc);
    c.setColors(qRgb(0, 0, 0), qRgb(255, 255, 255));
    if (!c.setArtBrush(&brushes, ArtBrushes::Kind::Marker, 0)) { std::puts("marker unavailable"); return 1; }
    if (c.setArtBrush(&brushes, ArtBrushes::Kind::Crayon, 0)) { std::puts("crayon should need the exe"); return 1; }
    std::vector<QPoint> path; for (int t = 0; t <= 40; ++t) path.push_back({20 + 5 * t, 100});
    send(c, QEvent::MouseButtonPress, path[0], Qt::LeftButton, Qt::LeftButton);
    for (size_t t = 1; t < path.size(); ++t) send(c, QEvent::MouseMove, path[t], Qt::NoButton, Qt::LeftButton);
    send(c, QEvent::MouseButtonRelease, path.back(), Qt::LeftButton, Qt::NoButton);
    std::vector<artbrush::Pt> pts; for (auto& p : path) pts.push_back({p.x(), p.y()});
    artbrush::Strip strip = artbrush::prescale_strip({2, 2, std::vector<uint8_t>(4, 192)}, 8);
    auto pl = artbrush::render_stroke(pts, 8, artbrush::strip_v_extent(strip), artbrush::strip_sampler(strip));
    int diff = 0, ink = 0;
    for (int y = 0; y < 200; ++y)
        for (int x = 0; x < 300; ++x) {
            const int a = pl.at(x, y), want = a ? (255 * (255 - a) + 127) / 255 : 255;
            ink += a > 0;
            diff += qRed(doc.image().pixel(x, y)) != want;
        }
    std::printf("marker on canvas: ink=%d diff=%d (interior grey %d, oracle 63)\n", ink, diff, qRed(doc.image().pixel(120, 100)));
    return diff != 0 || ink == 0 || qRed(doc.image().pixel(120, 100)) != 63;
}

// The exe-free brushes (plain Brush, Calligraphy 1/2, Airbrush) work on the canvas and are deterministic: two strokes
// give identical pixels, and the plain Brush interior is solid.
int geometric_brushes_on_canvas() {
    int bad = 0;
    ArtBrushes brushes;
    for (auto kind : {ArtBrushes::Kind::Brush, ArtBrushes::Kind::Calligraphy1, ArtBrushes::Kind::Calligraphy2, ArtBrushes::Kind::Airbrush}) {
        QImage shot[2];
        for (int run = 0; run < 2; ++run) {
            Document doc(300, 200);
            doc.image().fill(Qt::white);
            Canvas c(&doc);
            c.setColors(qRgb(0, 0, 0), qRgb(255, 255, 255));
            if (!c.setArtBrush(&brushes, kind, 3)) { std::printf("%s unavailable\n", ArtBrushes::name(kind)); return 1; }
            send(c, QEvent::MouseButtonPress, QPoint(20, 100), Qt::LeftButton, Qt::LeftButton);
            for (int t = 1; t <= 40; ++t) send(c, QEvent::MouseMove, QPoint(20 + 5 * t, 100), Qt::NoButton, Qt::LeftButton);
            send(c, QEvent::MouseButtonRelease, QPoint(220, 100), Qt::LeftButton, Qt::NoButton);
            shot[run] = doc.image();
        }
        int ink = 0; for (int y = 0; y < 200; ++y) for (int x = 0; x < 300; ++x) ink += qRed(shot[0].pixel(x, y)) < 255;
        const bool same = shot[0] == shot[1];
        std::printf("%s: ink=%d deterministic=%d\n", ArtBrushes::name(kind), ink, same);
        bad += ink == 0 || !same;
        if (kind == ArtBrushes::Kind::Brush && qRed(shot[0].pixel(120, 100)) != 0) ++bad;
    }
    return bad;
}

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    const QRgb red = qRgb(237, 28, 36), blue = qRgb(63, 72, 204);
    int bad = 0;
    bad += run(shapes::Id::Triangle, 1, {20, 15}, {140, 115}, Qt::LeftButton, red, blue, "triangle 100% left");
    bad += run(shapes::Id::Star5, 1, {140, 115}, {20, 15}, Qt::LeftButton, red, blue, "5-star dragged up-left");
    bad += run(shapes::Id::Diamond, 1, {20, 115}, {140, 15}, Qt::RightButton, red, blue, "diamond right button");
    bad += run(shapes::Id::Lightning, 3, {10, 8}, {50, 45}, Qt::LeftButton, red, blue, "lightning at 300%");
    bad += run(shapes::Id::Line, 2, {5, 5}, {70, 60}, Qt::LeftButton, red, blue, "line at 200%");
    // Dragging past the press point flips the line to the other diagonal (smiley-face bug): all four directions, plus an anti-diagonal pixel check.
    bad += run(shapes::Id::Line, 1, {100, 20}, {20, 100}, Qt::LeftButton, red, blue, "line dragged down-left");
    bad += run(shapes::Id::Line, 1, {20, 100}, {100, 20}, Qt::LeftButton, red, blue, "line dragged up-right");
    bad += run(shapes::Id::Line, 1, {100, 100}, {20, 20}, Qt::LeftButton, red, blue, "line dragged up-left");
    {
        Document doc(160, 140);
        doc.image().fill(Qt::white);
        Canvas c(&doc);
        c.setColors(red, blue);
        c.setShape(shapes::Id::Line);
        send(c, QEvent::MouseButtonPress, {20, 100}, Qt::LeftButton, Qt::LeftButton);
        send(c, QEvent::MouseMove, {100, 20}, Qt::NoButton, Qt::LeftButton);
        send(c, QEvent::MouseButtonRelease, {100, 20}, Qt::LeftButton, Qt::NoButton);
        const bool ok = doc.image().pixel(60, 60) == red && doc.image().pixel(20, 100) == red && doc.image().pixel(100, 20) == red && doc.image().pixel(60, 40) == qRgb(255, 255, 255);
        std::printf("line up-right is the anti-diagonal: %s\n", ok ? "ok" : "FAIL");
        bad += !ok;
    }
    // Oracle jobs/flip1: every preset shape dragged from any corner of the same box is pixel-identical to the down-right drag (no mirroring),
    // so the canvas must draw lightning / right triangle / arrow from the normalised box whichever way they are dragged.
    for (auto id : {shapes::Id::Lightning, shapes::Id::RightTriangle, shapes::Id::RightArrow}) {
        bad += run(id, 1, {20, 15}, {140, 115}, Qt::LeftButton, red, blue, "flip1: down-right");
        bad += run(id, 1, {140, 15}, {20, 115}, Qt::LeftButton, red, blue, "flip1: down-left");
        bad += run(id, 1, {20, 115}, {140, 15}, Qt::LeftButton, red, blue, "flip1: up-right");
        bad += run(id, 1, {140, 115}, {20, 15}, Qt::LeftButton, red, blue, "flip1: up-left");
    }
    {   // the same drags against the real captures (jobs/flip1: screenshot canvas origin (140,230), box (60,70)-(180,170) in picture pixels)
        struct Cap { int slot; shapes::Id id; } caps[] = {{22, shapes::Id::Lightning}, {7, shapes::Id::RightTriangle}, {11, shapes::Id::RightArrow}};
        struct Dir { const char* n; QPoint a, b; } dirs[] = {{"dl", {180, 70}, {60, 170}}, {"ur", {60, 170}, {180, 70}}, {"ul", {180, 170}, {60, 70}}};
        for (auto cap : caps) for (auto d : dirs) {
            const QImage shot = QImage(QString(ORACLE_DIR) + "/jobs/flip1/result/s" + QString::number(cap.slot) + "_" + d.n + ".png").convertToFormat(QImage::Format_RGB32);
            if (shot.isNull()) { std::puts("flip1 capture absent: skipped"); continue; }
            Document doc(768, 480);
            doc.image().fill(Qt::white);
            Canvas c(&doc);
            c.setColors(qRgb(0, 0, 0), qRgb(255, 255, 255));
            c.setShape(cap.id);
            send(c, QEvent::MouseButtonPress, d.a, Qt::LeftButton, Qt::LeftButton);
            send(c, QEvent::MouseMove, d.b, Qt::NoButton, Qt::LeftButton);
            send(c, QEvent::MouseButtonRelease, d.b, Qt::LeftButton, Qt::NoButton);
            int diff = 0;
            for (int y = 60; y < 180; ++y) for (int x = 50; x < 190; ++x) diff += doc.image().pixel(x, y) != shot.pixel(140 + x, 230 + y);
            std::printf("oracle flip1 slot %d %s: diff=%d\n", cap.slot, d.n, diff);
            bad += diff > 40;  // lightning/arrow are exact at this size; allow the known small-shape slack
        }
    }
    bad += pencil_vs_oracle();
    bad += art_brush_on_canvas();
    bad += geometric_brushes_on_canvas();
    std::puts(bad ? "FAIL" : "OK");
    return bad;
}
