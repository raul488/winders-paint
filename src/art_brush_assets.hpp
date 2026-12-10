#pragma once
#include <map>
#include <string>
#include <utility>
#include "art_brush.hpp"
#include "pe_resources.hpp"

// The art brushes we can reproduce, with the strips the original lays along the stroke. The strip bitmaps are
// Microsoft assets: they are read at run time from the user's own mspaint.exe (PNG resources of type IMAGE,
// docs/PLAN.md) and never shipped. Marker needs no file: its strip is the constant grey 192 (oracle).
// The brush table (recovered from the binary, docs/PLAN.md) has two strip layouts: Marker/Crayon/Natural pencil use
// the "caps" layout (the strip is scaled to the brush height, laid 1:1 along the stroke); Oil and Watercolor use a
// fixed 1200 px wide bitmap (strip stretched to 1200 x min(L, height)) and the stroke end is extended by L/2.
// Calligraphy 1/2 are geometric nibs (artbrush::render_nib), not strips. The plain Brush is a round pen (artbrush::render_round). The Airbrush is the rand() spray (raster.hpp airbrush_puff), ~1 puff per path pixel; its size mapping (6/14/20/24 =
// ink height - 1) and rate are inferred from ink counts, and the real rate depends on a timer, so it is not pixel-exact.
class ArtBrushes {
public:
    enum class Kind { Marker, Crayon, NaturalPencil, Oil, Watercolor, Calligraphy1, Calligraphy2, Brush, Airbrush };
    static constexpr int kSizes = 4;  // entries of the Size gallery
    // Brush length L in pixels for Size entry 0..3 (oracle): Marker/Crayon/Oil/Watercolor 8/16/30/40, Natural pencil 3/5/7/10.
    static int length(Kind k, int sizeIndex);
    static const char* name(Kind k);
    static bool isNib(Kind k) { return k == Kind::Calligraphy1 || k == Kind::Calligraphy2; }
    static bool isGeometric(Kind k) { return isNib(k) || k == Kind::Brush || k == Kind::Airbrush; }
    // Pixels the path is extended past its last point (oracle fit; 0 for the caps layout).
    static int end_extension(Kind k, int sizeIndex) { return (k == Kind::Oil || k == Kind::Watercolor) ? length(k, sizeIndex) / 2 : 0; }
    explicit ArtBrushes(const std::string& exePath = {});
    bool hasExe() const { return loaded_; }
    // Prescaled strip for the brush, or nullptr if its resource cannot be read (no exe, wrong exe).
    const artbrush::Strip* strip(Kind k, int sizeIndex);

private:
    PeFile pe_;
    bool loaded_ = false;
    std::map<std::pair<int, int>, artbrush::Strip> cache_;
};
