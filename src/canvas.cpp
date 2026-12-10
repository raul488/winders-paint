#include "canvas.hpp"
#include <QKeyEvent>
#include <QMouseEvent>
#include "raster.hpp"
#include <QPaintEvent>
#include <QPainter>
#include <algorithm>
#include <cmath>
#include "image_ops.hpp"
#include "art_click.hpp"
#include "cursors.hpp"

Canvas::Canvas(Document* doc, QWidget* parent) : QWidget(parent), doc_(doc) { setFocusPolicy(Qt::StrongFocus); setMouseTracking(true); documentChanged(); }

void Canvas::setZoom(int z) {
    z = std::clamp(z, kMinZoom, kMaxZoom);
    if (z == zoom_) return;
    zoom_ = z;
    documentChanged();
    placeTextEditor();
}

// Zoom-out sizes are floored (oracle zoom2: 300 rows at 12.5 % -> 37); odd sizes at 50 % not probed.
QSize Canvas::viewSize() const {
    const QSize s = doc_->image().size();
    if (zoom_ >= 1) return s * zoom_;
    const int d = 1 << (1 - zoom_);
    return {std::max(1, s.width() / d), std::max(1, s.height() / d)};
}

QPoint Canvas::toPixel(QPointF v) const {
    if (zoom_ >= 1) return {int(std::floor(v.x() / zoom_)), int(std::floor(v.y() / zoom_))};
    const QSize s = doc_->image().size(), vs = viewSize();
    return {int(std::floor(v.x() * s.width() / vs.width())), int(std::floor(v.y() * s.height() / vs.height()))};
}

void Canvas::loadCursors(const PeFile& exe) {
    static constexpr uint32_t ids[CurCount] = {9267, 9265, 9285, 9273, 9271, 9269, 9275, 9293, 9263};  // 32 px variants
    for (int i = 0; i < CurCount; ++i) { QPoint hot; const QImage im = cursors::decode(exe, ids[i], &hot); if (!im.isNull()) cur_[i] = QCursor(QPixmap::fromImage(im), hot.x(), hot.y()); }
}

void Canvas::applyCursor(QPoint p) {
    Cur k = CurCross;
    Qt::CursorShape fb = Qt::CrossCursor;
    switch (tool_) {
        case Tool::Pencil: k = CurPencil; break;
        case Tool::Fill: k = CurFill; break;
        case Tool::Picker: k = CurPicker; break;
        case Tool::Magnifier: k = CurMagnifier; break;
        case Tool::Text: k = CurText; fb = Qt::IBeamCursor; break;
        case Tool::ArtBrush: k = artKind_ == ArtBrushes::Kind::Airbrush ? CurSpray : CurBrush; break;
        case Tool::Select: case Tool::FreeSelect: if (hasSel_ && sel_.contains(p)) { k = CurMove; fb = Qt::SizeAllCursor; } break;
        case Tool::Eraser: setCursor(Qt::BlankCursor); return;
        default: break;
    }
    if (cur_[k]) setCursor(*cur_[k]); else setCursor(fb);
}

void Canvas::enterEvent(QEnterEvent* e) { hover_ = toPixel(e->position()); applyCursor(hover_); update(); }
void Canvas::leaveEvent(QEvent*) { hover_ = {-1, -1}; emit cursorMoved(hover_); update(); }

void Canvas::documentChanged() {
    shrunkKey_ = 0;
    setFixedSize(viewSize());
    update();
    emit viewChanged();
}

void Canvas::paintEvent(QPaintEvent* e) {
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    const QRect r = e->rect();
    if (zoom_ < 1) {
        const QImage& im = doc_->image();
        if (shrunkKey_ != im.cacheKey() || shrunk_.size() != viewSize()) { shrunk_ = imgops::resize_to(im, viewSize().width(), viewSize().height()); shrunkKey_ = im.cacheKey(); }
        p.drawImage(r.topLeft(), shrunk_, r);
        if (hasSel_) {
            const double sx = double(viewSize().width()) / im.width(), sy = double(viewSize().height()) / im.height();
            p.setPen(QPen(Qt::black, 1, Qt::DashLine));
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRect(int(sel_.x() * sx), int(sel_.y() * sy), std::max(1, int(sel_.width() * sx)), std::max(1, int(sel_.height() * sy))).adjusted(0, 0, -1, -1));
        }
        return;
    }
    // map the dirty rect back to image pixels (rounded outwards) so only that part is scaled
    const QRect src(r.left() / zoom_, r.top() / zoom_, r.width() / zoom_ + 2, r.height() / zoom_ + 2);
    const QRect clipped = src.intersected(doc_->image().rect());
    p.drawImage(QRect(clipped.topLeft() * zoom_, clipped.size() * zoom_), doc_->image(), clipped);
    if (tool_ == Tool::Eraser && doc_->image().rect().contains(hover_)) {  // eraser square preview (outline shape Unknown)
        p.setPen(Qt::black); p.setBrush(Qt::NoBrush);
        p.drawRect(QRect((hover_ - QPoint(eraserSide_ / 2, eraserSide_ / 2)) * zoom_, QSize(eraserSide_, eraserSide_) * zoom_).adjusted(0, 0, -1, -1));
    }
    if (tool_ == Tool::Text && drawing_) {  // text box being dragged
        const double s = double(viewSize().width()) / doc_->image().width();
        const QRect b = QRect(origin_, textDrag_).normalized();
        p.setPen(QPen(QColor(0x33, 0x99, 0xff), 1, Qt::DashLine)); p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(b.x() * s, b.y() * s, b.width() * s, b.height() * s).toRect().adjusted(-1, -1, 0, 0));
    }
    if (hasSel_) {  // selection frame: overlay only, never part of the picture
        p.setPen(QPen(Qt::black, 1, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRect(sel_.topLeft() * zoom_, sel_.size() * zoom_).adjusted(0, 0, -1, -1));
    }
}

namespace {
Surface surface_of(QImage& im) {
    return {reinterpret_cast<uint32_t*>(im.bits()), im.width(), im.height(), int(im.bytesPerLine() / 4)};
}
}  // namespace

// Left button paints with color 1, right button with color 2 (as the original's tooltips say).
void Canvas::mousePressEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton && e->button() != Qt::RightButton) return;
    if (drawing_) return;  // ignore a second button while a stroke is active
    if (tool_ == Tool::Magnifier) { e->button() == Qt::LeftButton ? zoomIn() : zoomOut(); return; }
    if (tool_ == Tool::Text && textEdit_) { finishText(); return; }  // a click outside the open box commits it
    if (tool_ == Tool::Text) { commitSelection(); origin_ = textDrag_ = toPixel(e->position()); drawing_ = true; return; }
    color_ = e->button() == Qt::LeftButton ? color1_ : color2_;
    const QPoint p = toPixel(e->position());
    QImage& im = doc_->image();
    Surface s = surface_of(im);
    if (tool_ == Tool::Picker) {
        if (im.rect().contains(p)) { emit colorPicked(im.pixel(p) | 0xff000000u, e->button()); tool_ = prevTool_; }
        return;
    }
    if (tool_ == Tool::Eraser) {
        commitSelection();
        doc_->snapshot();
        stampEraser(p, p);
        drawing_ = true;
        last_ = p;
        return;
    }
    if (tool_ == Tool::Curve) {
        commitSelection();
        if (curveStage_ == 0 || curveStage_ == 3) { doc_->snapshot(); base_ = im; curve_[0] = curve_[3] = curve_[1] = curve_[2] = p; curveStage_ = 0; drawing_ = true; }
        else { (curveStage_ == 1 ? curve_[1] : curve_[2]) = p; if (curveStage_ == 1) curve_[2] = p; drawing_ = true; }
        previewCurve();
        return;
    }
    if (tool_ == Tool::Polygon) {
        commitSelection();
        if (poly_.empty()) { doc_->snapshot(); base_ = im; poly_ = {p, p}; polyDragging_ = true; }
        else if (p == poly_.front()) { poly_.back() = p; finishPolygon(true); return; }
        else { poly_.back() = p; poly_.push_back(p); }
        previewPolygon(false);
        return;
    }
    const bool selTool = tool_ == Tool::Select || tool_ == Tool::FreeSelect;
    if (!selTool) commitSelection();
    if (!selTool && tool_ != Tool::Fill) doc_->snapshot();
    if (selTool) {
        if (hasSel_ && sel_.contains(p)) {
            if (!lifted_) lift();
            moving_ = true;
            grab_ = p - sel_.topLeft();
        } else {
            commitSelection();
            origin_ = p;
            selecting_ = true;
            freePath_ = {p};
            sel_ = QRect(p, QSize(1, 1)).intersected(im.rect());
            hasSel_ = !sel_.isEmpty();
        }
        drawing_ = true;
    } else if (tool_ == Tool::Fill) {
        doc_->snapshot();
        flood_fill(s, p.x(), p.y(), color_);
    } else if (tool_ == Tool::ArtBrush) {
        base_ = im;
        path_ = {{p.x(), p.y()}};
        drawing_ = true;
        if (artKind_ == ArtBrushes::Kind::Airbrush) { airPos_ = p; airPuff(); airTimer_ = startTimer(16); }
    } else if (tool_ == Tool::Shape) {
        base_ = im;
        origin_ = p;
        drawing_ = true;
        previewShape(p, e->modifiers() & Qt::ShiftModifier);
    } else {
        draw_gdi_line(s, p.x(), p.y(), p.x(), p.y(), color_);
        drawing_ = true;
        last_ = p;
    }
    update();
}

// Paint works at 96 dpi: 11 pt = 14.67 px. QImage defaults to 72 dpi, so the size is converted to pixels explicitly.
QFont Canvas::textPixelFont(double scale) const {
    QFont f = textFont_;
    const double pt = textFont_.pointSizeF() > 0 ? textFont_.pointSizeF() : textFont_.pixelSize() * 0.75;
    f.setPixelSize(std::max(1, int(std::lround(pt * 96.0 / 72.0 * scale))));
    return f;
}

void Canvas::placeTextEditor() {
    if (!textEdit_) return;
    const double s = double(viewSize().width()) / doc_->image().width();
    const QRect v(QPoint(int(textBox_.x() * s), int(textBox_.y() * s)), QSize(int(std::ceil(textBox_.width() * s)), int(std::ceil(textBox_.height() * s))));
    textEdit_->setGeometry(v.adjusted(-1, -1, 1, 1));  // 1 px dashed frame outside the box
    textEdit_->setFont(textPixelFont(s));
    const QColor c1 = QColor::fromRgb(color1_), c2 = QColor::fromRgb(color2_);
    textEdit_->setStyleSheet(QString("QPlainTextEdit { border: 1px dashed #3399ff; color: %1; background: %2; }")
                                 .arg(c1.name(), textOpaque_ ? c2.name() : QString("transparent")));
}

void Canvas::finishText() {
    if (!textEdit_) return;
    const QString t = textEdit_->toPlainText();
    textEdit_->deleteLater();
    textEdit_ = nullptr;
    if (!t.isEmpty()) commitText(textBox_, t);
    setFocus();
}

void Canvas::commitText(QRect box, const QString& text) {
    box = box.intersected(doc_->image().rect());
    if (box.isEmpty()) return;
    doc_->snapshot();
    QPainter p(&doc_->image());
    if (textOpaque_) p.fillRect(box, QColor::fromRgb(color2_));
    p.setClipRect(box);
    p.setPen(QColor::fromRgb(color1_));
    p.setFont(textPixelFont(1.0));
    p.drawText(box, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, text);
    p.end();
    update();
}

void Canvas::airPuff() {
    QImage& im = doc_->image();
    airbrush_puff(surface_of(im), airPos_.x(), airPos_.y(), ArtBrushes::length(ArtBrushes::Kind::Airbrush, artSize_), color_, airRng_);
    update();
}

void Canvas::timerEvent(QTimerEvent* e) {
    if (e->timerId() == airTimer_ && drawing_) airPuff(); else QWidget::timerEvent(e);
}

// Fixed marks measured from the oracle; other brushes (and Brush size 1) draw nothing on a click.
void Canvas::stampClick() {
    const artclick::Stamp* tab = artKind_ == ArtBrushes::Kind::Brush ? artclick::kBrush : artKind_ == ArtBrushes::Kind::Calligraphy1 ? artclick::kCal1
        : artKind_ == ArtBrushes::Kind::Calligraphy2 ? artclick::kCal2 : nullptr;
    if (!tab || !tab[artSize_].a) return;
    const artclick::Stamp& s = tab[artSize_];
    QImage& im = doc_->image();
    for (int y = 0; y < s.h; ++y)
        for (int x = 0; x < s.w; ++x) {
            const int px = path_[0].x + s.dx + x, py = path_[0].y + s.dy + y, a = s.a[y * s.w + x];
            if (!a || px < 0 || py < 0 || px >= im.width() || py >= im.height()) continue;
            QRgb* d = reinterpret_cast<QRgb*>(im.scanLine(py)) + px;
            auto mix = [&](int dst, int src) { return (src * a + dst * (255 - a) + 127) / 255; };
            *d = qRgb(mix(qRed(*d), qRed(color_)), mix(qGreen(*d), qGreen(color_)), mix(qBlue(*d), qBlue(color_)));
        }
    update();
}

bool Canvas::setArtBrush(ArtBrushes* brushes, ArtBrushes::Kind kind, int sizeIndex) {
    if (!brushes || !brushes->strip(kind, sizeIndex)) return false;
    brushes_ = brushes; artKind_ = kind; artSize_ = sizeIndex; tool_ = Tool::ArtBrush;
    return true;
}

// Source-over of the stroke colour with per-pixel alpha onto the picture, rounding to nearest.
void Canvas::previewArtStroke() {
    QImage& im = doc_->image();
    im = base_;
    const artbrush::Strip* strip = brushes_->strip(artKind_, artSize_);
    const int L = ArtBrushes::length(artKind_, artSize_);
    std::vector<artbrush::Pt> path = path_;
    if (const int ext = ArtBrushes::end_extension(artKind_, artSize_); ext > 0 && path.size() >= 2) {
        // extend the last segment's line by L/2 (Oil/Watercolor strokes overhang their last point)
        const auto &a = path[path.size() - 2], &b = path.back();
        const double len = std::hypot(double(b.x - a.x), double(b.y - a.y));
        path.push_back({int(std::lround(b.x + (b.x - a.x) / len * ext)), int(std::lround(b.y + (b.y - a.y) / len * ext))});
    }
    const artbrush::Plane pl = artKind_ == ArtBrushes::Kind::Brush ? artbrush::render_round(path, L)
        : ArtBrushes::isNib(artKind_) ? artbrush::render_nib(path, L, artKind_ == ArtBrushes::Kind::Calligraphy1)
        : artbrush::render_stroke(path, L, artbrush::strip_v_extent(*strip), artbrush::strip_sampler(*strip));
    const int cr = qRed(color_), cg = qGreen(color_), cb = qBlue(color_);
    for (int y = std::max(0, pl.y0); y < std::min(im.height(), pl.y0 + pl.h); ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(im.scanLine(y));
        for (int x = std::max(0, pl.x0); x < std::min(im.width(), pl.x0 + pl.w); ++x) {
            const int a = pl.at(x, y);
            if (!a) continue;
            const QRgb d = row[x];
            auto mix = [&](int c, int dc) { return (c * a + dc * (255 - a) + 127) / 255; };
            row[x] = qRgb(mix(cr, qRed(d)), mix(cg, qGreen(d)), mix(cb, qBlue(d)));
        }
    }
    update();
}

// Shift while dragging a shape (oracle jobs/fill1): a line snaps to the nearest multiple of 45 degrees, its length being the
// projection of the drag onto that direction (60,70 -> 65,65; 140,25 -> 140,0); every other shape becomes a square/circle with
// side min(|dx|, |dy|). Unknown: the exact angle thresholds between the snap directions (22.5 degrees assumed).
static QPoint constrained(shapes::Id id, QPoint o, QPoint to) {
    const int dx = to.x() - o.x(), dy = to.y() - o.y(), ax = std::abs(dx), ay = std::abs(dy), sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1;
    if (id != shapes::Id::Line) { const int m = std::min(ax, ay); return {o.x() + sx * m, o.y() + sy * m}; }
    if (ay * 1000 <= ax * 414) return {to.x(), o.y()};   // tan 22.5 deg
    if (ax * 1000 <= ay * 414) return {o.x(), to.y()};
    const int n = (ax + ay + 1) / 2;
    return {o.x() + sx * n, o.y() + sy * n};
}

void Canvas::previewShape(QPoint to, bool shift) {
    if (shift) to = constrained(shape_, origin_, to);
    QImage& im = doc_->image();
    im = base_;  // same size/format: a plain copy of the pre-drag picture
    const int x0 = std::min(origin_.x(), to.x()), x1 = std::max(origin_.x(), to.x());
    const int y0 = std::min(origin_.y(), to.y()), y1 = std::max(origin_.y(), to.y());
    if (fill_) shapes::fill_shape(surface_of(im), shape_, x0, y0, x1, y1, color2_);
    // A line has a direction (it runs from the press point to the pointer); every other shape only needs its normalised box.
    if (outline_ && shape_ == shapes::Id::Line) shapes::draw_outline(surface_of(im), shape_, origin_.x(), origin_.y(), to.x(), to.y(), color_, penWidth_);
    else if (outline_) shapes::draw_outline(surface_of(im), shape_, x0, y0, x1, y1, color_, penWidth_);
    update();
}

// Each mouse segment erases the convex hull of the two end squares (oracle jobs/er1: stamping a square at every Bresenham pixel is
// 100 pixels short on a 10-px diagonal; the hull matches), filled with fill_polygon's rule. A single click is one square.
void Canvas::stampEraser(QPoint a, QPoint b) {
    QImage& im = doc_->image();
    const int lo = eraserSide_ / 2, hi = eraserSide_ - lo;  // corner coordinates [p - lo, p + hi]
    std::vector<shapes::Pt> pts;
    for (QPoint q : {a, b}) for (int dx : {-lo, hi}) for (int dy : {-lo, hi}) pts.push_back({q.x() + dx, q.y() + dy});
    std::sort(pts.begin(), pts.end(), [](shapes::Pt p, shapes::Pt q) { return p.x != q.x ? p.x < q.x : p.y < q.y; });
    pts.erase(std::unique(pts.begin(), pts.end(), [](shapes::Pt p, shapes::Pt q) { return p.x == q.x && p.y == q.y; }), pts.end());
    auto cross = [](shapes::Pt o, shapes::Pt p, shapes::Pt q) { return long(p.x - o.x) * (q.y - o.y) - long(p.y - o.y) * (q.x - o.x); };
    std::vector<shapes::Pt> hull(2 * pts.size());
    size_t k = 0;
    for (size_t i = 0; i < pts.size(); ++i) { while (k >= 2 && cross(hull[k - 2], hull[k - 1], pts[i]) <= 0) --k; hull[k++] = pts[i]; }
    for (size_t i = pts.size() - 1, t = k + 1; i > 0; --i) { while (k >= t && cross(hull[k - 2], hull[k - 1], pts[i - 1]) <= 0) --k; hull[k++] = pts[i - 1]; }
    hull.resize(k - 1);
    shapes::fill_polygon(surface_of(im), hull, color2_ | 0xFF000000u);
    update();
}
void Canvas::previewCurve() {
    QImage& im = doc_->image();
    im = base_;
    auto P = [&](int i) { return shapes::Pt{curve_[i].x(), curve_[i].y()}; };
    if (outline_) shapes::draw_curve(surface_of(im), P(0), P(1), P(2), P(3), color_, penWidth_);
    update();
}
void Canvas::previewPolygon(bool closed) {
    QImage& im = doc_->image();
    im = base_;
    std::vector<shapes::Pt> v;
    for (const QPoint& q : poly_) v.push_back({q.x(), q.y()});
    if (fill_ && closed) shapes::fill_polygon(surface_of(im), v, color2_);
    if (outline_) shapes::draw_polygon(surface_of(im), v, closed, color_, penWidth_);
    update();
}
void Canvas::finishPolygon(bool close) {
    if (poly_.empty()) return;
    if (poly_.size() > 1) poly_.pop_back();  // the rubber-band vertex
    previewPolygon(close);
    poly_.clear();
    polyDragging_ = false;
    base_ = QImage();
}
// Enter keeps an open polygon (oracle: the unclosed polyline stays); Escape is NOT probed: it is assumed to cancel the polygon.
void Canvas::keyPressEvent(QKeyEvent* e) {
    if (poly_.empty()) { QWidget::keyPressEvent(e); return; }
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) finishPolygon(false);
    else if (e->key() == Qt::Key_Escape) { doc_->image() = base_; poly_.clear(); base_ = QImage(); update(); }
}
void Canvas::mouseDoubleClickEvent(QMouseEvent* e) {
    if (tool_ == Tool::Polygon && !poly_.empty()) {
        poly_.pop_back();  // the vertex added by the first click of the double click stays; drop its rubber-band copy
        poly_.push_back(poly_.back());
        finishPolygon(true);
        return;
    }
    mousePressEvent(e);
}

void Canvas::mouseMoveEvent(QMouseEvent* e) {
    hover_ = toPixel(e->position());
    emit cursorMoved(hover_);
    if (!drawing_) applyCursor(hover_);
    if (tool_ == Tool::Eraser) update();
    if (tool_ == Tool::Text) { if (drawing_) { textDrag_ = hover_; update(); } return; }  // box rubber band; never falls through to the pencil
    if (tool_ == Tool::Eraser && drawing_) { const QPoint p = toPixel(e->position()); stampEraser(last_, p); last_ = p; return; }
    if (tool_ == Tool::Curve && drawing_) {
        const QPoint p = toPixel(e->position());
        if (curveStage_ == 0) curve_[3] = curve_[1] = curve_[2] = p;
        else if (curveStage_ == 1) curve_[1] = curve_[2] = p;
        else curve_[2] = p;
        previewCurve();
        return;
    }
    if (tool_ == Tool::Polygon && !poly_.empty()) { poly_.back() = toPixel(e->position()); previewPolygon(false); return; }
    if (!drawing_) return;
    const QPoint p = toPixel(e->position());
    if (tool_ == Tool::Select || tool_ == Tool::FreeSelect) {
        if (moving_) { sel_.moveTopLeft(p - grab_); drawFloating(); }
        else if (selecting_ && tool_ == Tool::FreeSelect) {
            freePath_.push_back(QPoint(std::clamp(p.x(), 0, doc_->image().width() - 1), std::clamp(p.y(), 0, doc_->image().height() - 1)));
            QRect r(freePath_[0], freePath_[0]);
            for (const QPoint& q : freePath_) r = r.united(QRect(q, q));
            sel_ = r;
        }
        else if (selecting_) {
            const QPoint q(std::clamp(p.x(), 0, doc_->image().width() - 1), std::clamp(p.y(), 0, doc_->image().height() - 1));
            sel_ = QRect(QPoint(std::min(origin_.x(), q.x()), std::min(origin_.y(), q.y())), QPoint(std::max(origin_.x(), q.x()), std::max(origin_.y(), q.y())));
        }
        update();
        return;
    }
    if (tool_ == Tool::Shape) { previewShape(p, e->modifiers() & Qt::ShiftModifier); return; }
    if (tool_ == Tool::ArtBrush && artKind_ == ArtBrushes::Kind::Airbrush) { airPos_ = p; return; }
    if (tool_ == Tool::ArtBrush) {
        if (p.x() != path_.back().x || p.y() != path_.back().y) { path_.push_back({p.x(), p.y()}); previewArtStroke(); }
        return;
    }
    QImage& im = doc_->image();
    draw_gdi_line(surface_of(im), last_.x(), last_.y(), p.x(), p.y(), color_);
    last_ = p;
    update();
}

void Canvas::mouseReleaseEvent(QMouseEvent* e) {
    if (tool_ == Tool::Text) {
        if (!drawing_) return;
        drawing_ = false;
        QRect box = QRect(origin_, toPixel(e->position())).normalized();
        const QFontMetrics fm(textPixelFont(1.0));
        // shortcut: a click (or tiny drag) gets a one-line box 20 average characters wide; the original's default size is Unknown (probe with an oracle click).
        if (box.width() < 4 || box.height() < 4) box = QRect(origin_, QSize(20 * fm.averageCharWidth(), fm.lineSpacing() + 2));
        box = box.intersected(doc_->image().rect());
        if (box.isEmpty()) return;
        emit textBox(box);
        textBox_ = box;
        textEdit_ = new QPlainTextEdit(this);
        textEdit_->setFrameShape(QFrame::NoFrame);
        textEdit_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        textEdit_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        textEdit_->document()->setDocumentMargin(0);
        textEdit_->setCursor(Qt::IBeamCursor);
        connect(textEdit_, &QPlainTextEdit::textChanged, this, [this] {  // the box grows downwards to fit the wrapped text, never shrinks
            const QFontMetrics fm(textPixelFont(1.0));
            const int h = fm.boundingRect(QRect(0, 0, textBox_.width(), 1 << 20), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                                          textEdit_->toPlainText() + "x").height() + 2;
            if (h > textBox_.height()) { textBox_.setHeight(std::min(h, doc_->image().height() - textBox_.y())); placeTextEditor(); }
        });
        placeTextEditor();
        textEdit_->show();
        textEdit_->setFocus();
        return;
    }
    if (tool_ == Tool::Eraser) { drawing_ = false; return; }
    if (tool_ == Tool::Curve) {
        if (drawing_) { curveStage_ = std::min(3, curveStage_ + 1); drawing_ = false; if (curveStage_ == 3) base_ = QImage(); }
        return;
    }
    if (tool_ == Tool::Polygon) {
        if (polyDragging_ && poly_.size() == 2) poly_.push_back(poly_.back());  // first edge fixed; a rubber-band vertex follows
        polyDragging_ = false;
        return;
    }
    if (tool_ == Tool::ArtBrush && drawing_) {
        if (airTimer_) { killTimer(airTimer_); airTimer_ = 0; }
        else if (path_.size() == 1) stampClick();
    }
    if (selecting_ && tool_ == Tool::FreeSelect && freePath_.size() > 1) buildFreeMask();
    drawing_ = false;
    moving_ = selecting_ = false;
    base_ = QImage();
    path_.clear();
}

// --- selection ---------------------------------------------------------------------------------------------
void Canvas::selectRect(QRect r) {
    commitSelection();
    sel_ = r.intersected(doc_->image().rect());
    hasSel_ = !sel_.isEmpty();
    update();
}
void Canvas::selectAll() { selectRect(doc_->image().rect()); }

// Even-odd fill of the closed path with pixel-centre sampling (oracle jobs/sel4: equals the original's region to within one
// boundary pixel on the probed polygon; the tie rule of GDI's polygon region is Unknown).
void Canvas::buildFreeMask() {
    selMask_ = QImage(sel_.size(), QImage::Format_Grayscale8);
    selMask_.fill(0);
    const int n = int(freePath_.size());
    for (int y = sel_.top(); y <= sel_.bottom(); ++y) {
        const double yc = y + 0.5;
        std::vector<double> xs;
        for (int i = 0; i < n; ++i) {
            const QPoint a = freePath_[i], b = freePath_[(i + 1) % n];
            if ((a.y() <= yc && yc < b.y()) || (b.y() <= yc && yc < a.y())) xs.push_back(a.x() + (yc - a.y()) * (b.x() - a.x()) / double(b.y() - a.y()));
        }
        std::sort(xs.begin(), xs.end());
        for (size_t k = 0; k + 1 < xs.size(); k += 2)
            for (int x = sel_.left(); x <= sel_.right(); ++x)
                if (xs[k] <= x + 0.5 && x + 0.5 < xs[k + 1]) selMask_.scanLine(y - sel_.top())[x - sel_.left()] = 255;
    }
}
void Canvas::lift() {
    // Oracle (jobs/sel2, sel3): lifting an existing selection costs TWO undo steps (the first undo shows the same picture;
    // moves of the floating piece add none), while Paste, Cut and Delete cost one each.
    doc_->snapshot();
    doc_->snapshot();
    selImg_ = doc_->image().copy(sel_);
    selBase_ = doc_->image();
    if (selMask_.isNull()) {
        QPainter p(&selBase_);
        p.fillRect(sel_, QColor(color2_));
    } else {
        for (int y = 0; y < sel_.height(); ++y) for (int x = 0; x < sel_.width(); ++x)
            if (selMask_.constScanLine(y)[x]) selBase_.setPixel(sel_.x() + x, sel_.y() + y, color2_);
    }
    lifted_ = true;
    doc_->image() = selBase_;
}
void Canvas::drawFloating() {
    QImage& im = doc_->image();
    im = selBase_;
    if (transparent_ || !selMask_.isNull()) {  // oracle jobs/sel4: pixels equal to colour 2 let the picture show through
        for (int y = 0; y < selImg_.height(); ++y) {
            const int Y = sel_.y() + y;
            if (Y < 0 || Y >= im.height()) continue;
            for (int x = 0; x < selImg_.width(); ++x) {
                const int X = sel_.x() + x;
                const QRgb c = selImg_.pixel(x, y);
                if (!selMask_.isNull() && !selMask_.constScanLine(y)[x]) continue;
                if (X >= 0 && X < im.width() && !(transparent_ && (c & 0xffffff) == (color2_ & 0xffffff))) im.setPixel(X, Y, c);
            }
        }
    } else {
        QPainter p(&im);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.drawImage(sel_.topLeft(), selImg_);
    }
    update();
}
void Canvas::commitSelection() {
    hasSel_ = lifted_ = moving_ = selecting_ = false;
    selImg_ = selBase_ = selMask_ = QImage();
    update();
}
QImage Canvas::copySelection() const {
    if (!hasSel_) return {};
    return lifted_ ? selImg_ : doc_->image().copy(sel_);
}
void Canvas::deleteSelection() {
    if (!hasSel_) return;
    if (lifted_) doc_->image() = selBase_;  // floating pixels dropped; any hole is already filled
    else {
        doc_->snapshot();
        QPainter p(&doc_->image());
        p.fillRect(sel_, QColor(color2_));
    }
    commitSelection();
}
QImage Canvas::cutSelection() {
    const QImage c = copySelection();
    deleteSelection();
    return c;
}
void Canvas::paste(const QImage& im) {
    if (im.isNull()) return;
    commitSelection();
    doc_->snapshot();
    tool_ = Tool::Select;
    selImg_ = im.convertToFormat(doc_->image().format());
    selBase_ = doc_->image();
    sel_ = QRect(QPoint(0, 0), im.size());
    hasSel_ = lifted_ = true;
    drawFloating();
}
void Canvas::cropToSelection() {
    if (!hasSel_) return;
    const QImage part = copySelection();
    commitSelection();
    doc_->snapshot();
    doc_->image() = part;
    documentChanged();
}
void Canvas::flip(bool horizontal) {
    auto fn = horizontal ? imgops::flip_horizontal : imgops::flip_vertical;
    if (hasSel_) { if (!lifted_) lift(); selImg_ = fn(selImg_); drawFloating(); return; }
    doc_->snapshot();
    doc_->image() = fn(doc_->image());
    update();
}
void Canvas::rotate(int deg) {
    auto fn = deg == 90 ? imgops::rotate90_cw : deg == 270 ? imgops::rotate90_ccw : imgops::rotate180;
    if (hasSel_) {
        if (!lifted_) lift();
        selImg_ = fn(selImg_);
        sel_.setSize(selImg_.size());  // keeps the top-left corner; the original's anchor is not probed
        drawFloating();
        return;
    }
    doc_->snapshot();
    doc_->image() = fn(doc_->image());
    documentChanged();
}
void Canvas::invertColors() {
    if (hasSel_) { if (!lifted_) lift(); selImg_ = imgops::invert_colors(selImg_); drawFloating(); return; }
    doc_->snapshot();
    doc_->image() = imgops::invert_colors(doc_->image());
    update();
}
void Canvas::resizeSkew(double px, double py, double sh, double sv) {
    auto apply = [&](QImage im) {
        if (px != 100 || py != 100) im = imgops::resize_percent(im, px, py);
        if (sh != 0) im = imgops::skew_horizontal(im, sh, color2_);
        if (sv != 0) im = imgops::skew_vertical(im, sv, color2_);
        return im;
    };
    if (hasSel_) {
        if (!lifted_) lift();
        selImg_ = apply(selImg_);
        sel_.setSize(selImg_.size());
        drawFloating();
        return;
    }
    doc_->snapshot();
    doc_->image() = apply(doc_->image());
    documentChanged();
}
