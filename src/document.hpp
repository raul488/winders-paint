#pragma once
#include <QImage>
#include <QString>
#include <vector>
#include "image_io.hpp"

// The picture being edited. 32-bit BGRA in memory, like the Win7 original's DIB section (docs/PLAN.md section 5).
class Document {
public:
    // Default size is a placeholder: the real Paint default is Unknown (U7, settings BMPWidth/BMPHeight).
    // 768x480 is what the oracle shows at 1280x800; how the original derives it from the screen is Unknown (U7).
    explicit Document(int w = 768, int h = 480);
    bool load(const QString& path, QString* error = nullptr);
    bool save(const QString& path, QString* error = nullptr) { return save(path, imgio::fromExtension(path), error); }
    // Paint takes the format from the dialog's "Save as type", never from the typed extension (oracle jobs/io1). The reduced
    // BMP types also reduce the picture being edited (observed); other types leave it alone.
    bool save(const QString& path, imgio::Format format, QString* error = nullptr);
    const QImage& image() const { return img_; }
    QImage& image() { return img_; }
    const QString& path() const { return path_; }
    // Undo/redo: snapshots of the whole picture. Call snapshot() BEFORE a change. The original keeps 50 steps (oracle jobs/undo1:
    // 120 pencil dots, 150 undos left 70; redo brought all 50 back).
    static constexpr size_t kUndoDepth = 50;
    void snapshot();
    bool undo();
    bool redo();
    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }

private:
    QImage img_;
    QString path_;
    std::vector<QImage> undo_, redo_;
};
