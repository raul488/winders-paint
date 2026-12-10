#include "cursors.hpp"
#include <algorithm>
#include <cstring>

namespace {
const Resource* find(const PeFile& exe, uint32_t type, uint32_t id) {
    for (const Resource& r : exe.resources) if (r.type.name.empty() && r.type.id == type && r.name.name.empty() && r.name.id == id) return &r;
    return nullptr;
}
template <class T> T rd(const uint8_t* p) { T v; std::memcpy(&v, p, sizeof v); return v; }  // little-endian host assumed (x86/ARM Linux)
}  // namespace

QImage cursors::decode(const PeFile& exe, uint32_t groupId, QPoint* hotspot) {
    const Resource* g = find(exe, RT_GROUP_CURSOR, groupId);
    if (!g || g->size < 6 + 14 || rd<uint16_t>(&exe.bytes[g->offset + 4]) < 1) return {};
    const Resource* c = find(exe, RT_CURSOR, rd<uint16_t>(&exe.bytes[g->offset + 6 + 12]));
    if (!c || c->size < 4 + 40) return {};
    const uint8_t* d = &exe.bytes[c->offset];
    if (hotspot) *hotspot = QPoint(rd<uint16_t>(d), rd<uint16_t>(d + 2));
    const uint8_t* h = d + 4;
    const int w = rd<int32_t>(h + 4), hh = rd<int32_t>(h + 8) / 2, bpp = rd<uint16_t>(h + 14);
    uint32_t colors = rd<uint32_t>(h + 32);
    if (w <= 0 || hh <= 0 || w > 256 || hh > 256 || (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 24 && bpp != 32)) return {};
    if (bpp <= 8 && !colors) colors = 1u << bpp;
    const size_t palOff = rd<uint32_t>(h), xorRow = ((size_t(w) * bpp + 31) / 32) * 4, andRow = ((size_t(w) + 31) / 32) * 4;
    const size_t xorOff = 4 + palOff + (bpp <= 8 ? colors * 4 : 0), andOff = xorOff + xorRow * hh;
    if (andOff + andRow * hh > c->size) return {};
    QImage im(w, hh, QImage::Format_ARGB32);
    bool anyAlpha = false;
    if (bpp == 32) for (int y = 0; y < hh && !anyAlpha; ++y) for (int x = 0; x < w; ++x) if (d[xorOff + y * xorRow + x * 4 + 3]) { anyAlpha = true; break; }
    for (int y = 0; y < hh; ++y) {
        const uint8_t* xr = d + xorOff + size_t(hh - 1 - y) * xorRow;
        const uint8_t* ar = d + andOff + size_t(hh - 1 - y) * andRow;
        for (int x = 0; x < w; ++x) {
            const bool mask = ar[x / 8] >> (7 - x % 8) & 1;
            QRgb px;
            if (bpp == 32) px = qRgba(xr[x * 4 + 2], xr[x * 4 + 1], xr[x * 4], anyAlpha ? xr[x * 4 + 3] : (mask ? 0 : 255));
            else if (bpp == 24) px = qRgba(xr[x * 3 + 2], xr[x * 3 + 1], xr[x * 3], mask ? 0 : 255);
            else {
                const int idx = bpp == 8 ? xr[x] : bpp == 4 ? (xr[x / 2] >> (x % 2 ? 0 : 4) & 15) : (xr[x / 8] >> (7 - x % 8) & 1);
                const uint8_t* pal = d + 4 + palOff + idx * 4;
                // shortcut: AND=1 with a set XOR bit means "invert the screen"; drawn as opaque white (a cursor image cannot invert), upgrade if a tool needs it
                px = qRgba(pal[2], pal[1], pal[0], mask && idx == 0 ? 0 : 255);
            }
            im.setPixel(x, y, px);
        }
    }
    return im;
}
