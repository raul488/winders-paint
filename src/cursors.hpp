#pragma once
#include <QCursor>
#include <QImage>
#include <cstdint>
#include "pe_resources.hpp"

// Mouse cursors read at run time from the user's own mspaint.exe (RT_GROUP_CURSOR 9263..9298, docs/PLAN.md U12); nothing is shipped.
namespace cursors {
// Decodes the first image of cursor group `groupId`; `hotspot` receives the hot spot. Null image if the group is missing or malformed.
QImage decode(const PeFile& exe, uint32_t groupId, QPoint* hotspot = nullptr);
inline QCursor make(const PeFile& exe, uint32_t groupId) {
    QPoint hot;
    const QImage im = decode(exe, groupId, &hot);
    return im.isNull() ? QCursor(Qt::CrossCursor) : QCursor(QPixmap::fromImage(im), hot.x(), hot.y());
}
}  // namespace cursors
