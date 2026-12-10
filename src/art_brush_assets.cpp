#include "art_brush_assets.hpp"
#include <QImage>
#include <algorithm>
#include "art_brush_table.hpp"

namespace {
// Table keys (docs/PLAN.md): Oil uses 2 (3 is a near-identical twin), Watercolor 4 (5 twin).
int table_key(ArtBrushes::Kind k) {
    switch (k) {
        case ArtBrushes::Kind::Oil: return 2;
        case ArtBrushes::Kind::Watercolor: return 4;
        case ArtBrushes::Kind::Crayon: return 6;
        case ArtBrushes::Kind::NaturalPencil: return 7;
        default: return 8;
    }
}
}  // namespace

int ArtBrushes::length(Kind k, int i) {
    static constexpr int kMarkerLike[kSizes] = {8, 16, 30, 40}, kPencil[kSizes] = {3, 5, 7, 10};
    static constexpr int kNib[kSizes] = {3, 5, 8, 10}, kRound[kSizes] = {1, 3, 5, 8}, kSpray[kSizes] = {2, 8, 14, 23};  // airbrush_puff size argument (3w-1 for w = 1/3/5/8): disc diameters 4/8/14/24 (oracle brushes2/3)
    return k == Kind::NaturalPencil ? kPencil[i] : isNib(k) ? kNib[i] : k == Kind::Brush ? kRound[i] : k == Kind::Airbrush ? kSpray[i] : kMarkerLike[i];
}
const char* ArtBrushes::name(Kind k) {
    switch (k) {
        case Kind::Marker: return "Marker";
        case Kind::Crayon: return "Crayon";
        case Kind::NaturalPencil: return "Natural pencil";
        case Kind::Oil: return "Oil brush";
        case Kind::Brush: return "Brush";
        case Kind::Airbrush: return "Airbrush";
        case Kind::Calligraphy1: return "Calligraphy brush 1";
        case Kind::Calligraphy2: return "Calligraphy brush 2";
        default: return "Watercolor brush";
    }
}

ArtBrushes::ArtBrushes(const std::string& exePath) {
    if (exePath.empty()) return;
    try { pe_ = PeFile::load(exePath); loaded_ = true; } catch (const std::exception&) { loaded_ = false; }
}

const artbrush::Strip* ArtBrushes::strip(Kind k, int sizeIndex) {
    const auto key = std::make_pair(int(k), sizeIndex);
    if (auto it = cache_.find(key); it != cache_.end()) return &it->second;
    const int L = length(k, sizeIndex);
    artbrush::Strip raw;
    if (isGeometric(k)) {
        raw = {1, 1, {255}};  // placeholder so the canvas can select the brush; render_nib ignores it
        return &cache_.emplace(key, raw).first->second;
    }
    if (k == Kind::Marker) {
        raw = {2, 2, std::vector<uint8_t>(4, 192)};
    } else {
        const auto* asset = find_art_brush_asset(table_key(k), L);
        if (!loaded_ || !asset) return nullptr;
        for (const auto& r : pe_.resources) {
            if (r.type.name != "IMAGE" || !r.name.name.empty() || int(r.name.id) != asset->strip_id) continue;
            QImage im;
            if (!im.loadFromData(pe_.bytes.data() + r.offset, int(r.size))) return nullptr;
            im = im.convertToFormat(QImage::Format_RGBA8888);
            raw.w = im.width(); raw.h = im.height();
            for (int y = 0; y < raw.h; ++y) for (int x = 0; x < raw.w; ++x) raw.g.push_back(uint8_t(qGreen(im.pixel(x, y))));
            break;
        }
        if (raw.g.empty()) return nullptr;
    }
    const bool stretched = k == Kind::Oil || k == Kind::Watercolor;
    return &cache_.emplace(key, stretched ? artbrush::resize_strip(raw, 1200, std::min(L, raw.h)) : artbrush::prescale_strip(raw, L)).first->second;
}
