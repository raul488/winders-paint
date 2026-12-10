#pragma once
#include <QRgb>
#include <QWidget>

// The 2x10 default swatches plus the 10 empty custom slots. Left click picks color 1, right click color 2
// (the original's tooltips; whether left click targets the "selected" box instead is Unknown).
class PaletteWidget : public QWidget {
    Q_OBJECT
public:
    explicit PaletteWidget(QWidget* parent = nullptr);
    // Custom slots stay empty: how Edit colors fills them is Unknown (U11/U13).
    QSize sizeHint() const override;
signals:
    void colorPicked(QRgb color, Qt::MouseButton button);
protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
};
