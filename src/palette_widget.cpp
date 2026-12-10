#include "palette_widget.hpp"
#include <QMouseEvent>
#include <QPainter>
#include "palette.hpp"

PaletteWidget::PaletteWidget(QWidget* parent) : QWidget(parent) { setFixedSize(sizeHint()); }
QSize PaletteWidget::sizeHint() const { return {kPaletteWidth, kPaletteHeight}; }

void PaletteWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    for (int i = 0; i < kPaletteRows * kPaletteColumns; ++i) {
        const int x = (i % kPaletteColumns) * kCellPitch, y = (i / kPaletteColumns) * kCellPitch;
        if (i >= 2 * kPaletteColumns) {  // empty custom slot: border only, the ribbon gradient shows through (oracle z100)
            p.setPen(QColor(0xA0, 0xA0, 0xA0)); p.setBrush(QColor(255, 255, 255, 60));
            p.drawRect(x, y, kCellSize - 1, kCellSize - 1);
            continue;
        }
        p.fillRect(x, y, kCellSize, kCellSize, QColor(0xA0, 0xA0, 0xA0));
        p.fillRect(x + 1, y + 1, kCellSize - 2, kCellSize - 2, Qt::white);
        p.fillRect(x + 2, y + 2, kCellSize - 4, kCellSize - 4, QColor::fromRgb(kDefaultPalette[i]));
    }
}

void PaletteWidget::mousePressEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton && e->button() != Qt::RightButton) return;
    const QPoint pt = e->position().toPoint();
    const int i = palette_cell_at(pt.x(), pt.y());
    if (i >= 0 && i < 2 * kPaletteColumns) emit colorPicked(QColor::fromRgb(kDefaultPalette[i]).rgb(), e->button());
}
