#include <QFile>
#include "document.hpp"

Document::Document(int w, int h) : img_(w, h, QImage::Format_RGB32) {
    img_.fill(Qt::white);
    img_.setDotsPerMeterX(0);  // a new picture saves as a BMP with 0 pixels per metre (oracle jobs/io1); loaded pictures keep their own
    img_.setDotsPerMeterY(0);
}

bool Document::load(const QString& path, QString* error) {
    QImage in;
    if (!in.load(path)) {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly)) in = imgio::decodeTiff(f.readAll());
    }
    if (in.isNull()) {
        if (error) *error = "cannot read picture: " + path;
        return false;
    }
    in = in.convertToFormat(QImage::Format_ARGB32);
    bool opaque = true;  // Paint saves PNG/TIFF with an all-255 alpha channel (oracle jobs/io2): that is a plain picture
    for (int y = 0; y < in.height() && opaque; ++y)
        for (int x = 0; x < in.width() && opaque; ++x) opaque = qAlpha(in.pixel(x, y)) == 255;
    img_ = opaque ? in.convertToFormat(QImage::Format_RGB32) : in;
    path_ = path;
    return true;
}

bool Document::save(const QString& path, imgio::Format format, QString* error) {
    const QByteArray data = imgio::encode(img_, format);
    QFile f(path);
    if (data.isEmpty() || !f.open(QIODevice::WriteOnly) || f.write(data) != data.size()) {
        if (error) *error = "cannot write picture: " + path;
        return false;
    }
    img_ = imgio::reduce(img_, format);
    path_ = path;
    return true;
}

void Document::snapshot() {
    undo_.push_back(img_);
    if (undo_.size() > kUndoDepth) undo_.erase(undo_.begin());
    redo_.clear();
}
bool Document::undo() {
    if (undo_.empty()) return false;
    redo_.push_back(img_);
    img_ = std::move(undo_.back());
    undo_.pop_back();
    return true;
}
bool Document::redo() {
    if (redo_.empty()) return false;
    undo_.push_back(img_);
    img_ = std::move(redo_.back());
    redo_.pop_back();
    return true;
}
