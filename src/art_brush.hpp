#pragma once
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

// Skeletal-stroke renderer for the Win7 Paint art brushes, written from the spec in docs/PLAN.md ("U2 stroke
// renderer"). Verified against the oracle for Marker (exact), and Crayon / Natural pencil (mean alpha error 1-3 of 255).
// Calligraphy, Oil, Watercolor are not matched yet.
namespace artbrush {
struct Pt { int x, y; };
// u runs along the stroke (pixels), v across it (0..V); returns the strip alpha 0..255 at that point.
using Sampler = std::function<float(float u, float v)>;
struct Plane {            // alpha plane covering [x0, x0+w) x [y0, y0+h); 0 = untouched
    int x0 = 0, y0 = 0, w = 0, h = 0;
    std::vector<uint8_t> a;
    uint8_t at(int x, int y) const {
        int xx = x - x0, yy = y - y0;
        return (xx < 0 || yy < 0 || xx >= w || yy >= h) ? 0 : a[size_t(yy) * w + xx];
    }
};
// Calligraphy pens: a straight nib at 45 degrees with vertical extent L, swept along the path (oracle fit, mean alpha
// error 0.7-0.9 for L = 3, 5, 8, 10). slash: true = "/" nib (Calligraphy 1), false = "\\" (Calligraphy 2).
Plane render_nib(const std::vector<Pt>& path, int L, bool slash);
// Plain Brush: round pen of diameter W (1, 3, 5, 8 for the four Size entries), antialiased, centred on the pixel
// centre (oracle fit).
Plane render_round(const std::vector<Pt>& path, int W);
// A strip's alpha plane (the G channel of the strip PNG, 0..255), row-major.
struct Strip {
    int w = 0, h = 0;
    std::vector<uint8_t> g;
};
// What the original does to the strip before laying it along the stroke (oracle fit, Crayon L=8/16/30; the
// original's FUN_10002c6b8 pre-scales with a GDI+ DrawImage when the brush is thinner than the strip): if L < h
// the strip is resampled to (round(w*L/h + 1)) x L with an antialiased triangle filter (8-bit between passes,
// like PIL's BILINEAR, which matched best; GDI+'s own kernel is not known). Otherwise it is used as is.
Strip prescale_strip(const Strip& src, int L);
// The same antialiased resample to an explicit size (used for the brushes whose table entry stretches the strip
// to a fixed bitmap width, e.g. 1200 px).
Strip resize_strip(const Strip& src, int ws, int hs);
// Bilinear in texel-index space (texel centres at integers, +1 neighbour clamped), as FUN_10002ef00 does.
Sampler strip_sampler(const Strip& s);
// The v extent to pass to render_stroke: rows span v = 0 .. h-1 across the L-pixel brush (matches the oracle:
// pixel row j samples v = j*(h-1)/L, no half-pixel offset).
inline double strip_v_extent(const Strip& s) { return s.h - 1; }
// Marker/Crayon/Oil: menu entries 1..4 of the Size gallery map to these widths (oracle, straight strokes).
inline constexpr int kWidthMarkerLike[4] = {8, 16, 30, 40};
// Points are the mouse positions Paint received; L is the stroke width in pixels, V the strip's v extent.
Plane render_stroke(const std::vector<Pt>& pts, double L, double V, const Sampler& strip);
}  // namespace artbrush
