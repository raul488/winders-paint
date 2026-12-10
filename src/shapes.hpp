#pragma once
#include <vector>
#include "raster.hpp"

// Outline-only preset shapes (1px black outline, no fill), recovered from the Windows 7 oracle (docs/PLAN.md,
// "Shapes"). Every vertex is an integer percent of the dragged box; Windows rounds differently for big and
// small boxes:
//  - both sides >= kExactMinSide: vertices rounded to integers (round half up; vertices above 50% are
//    mirrored: S - round(S*(100-p)/100)) and drawn with draw_gdi_line. Exact for all 15 polygon shapes below
//    (oracle boxes 120x100, 97x83, 97x111, 96x83, 97x82).
//  - smaller boxes: vertices stay fractional (exact percent of the box) and each edge is rasterised through
//    the fractional points with ties rounding down. Approximate: 0-12 differing pixels per outline on the oracle
//    boxes 53x71 and 53x41 (a pixel flips where the edge passes within ~0.05 of a half). Cause unknown.
// The regime is per side, not by area: the draw routine tests scaleX >= 0.75 && scaleY >= 0.75 where scale = box side / 100
// (template size), so both sides must be >= 75 px. Matches the old threshold sweep (73 px small, 75 px integer at H = 83).
// Oval and Rounded rectangle (docs/PLAN.md "Phase 1, shapes round 3"): GDI+ Bezier paths flattened at 0.25 and drawn
// aliased by seg_line (float endpoints in pixel-corner coordinates, one pixel per integer major step). Rounded
// rectangle: exact on the oracle boxes 97x83 and 200x150 (both sides >= 75); with a side < 75 the path is built on the
// 100x100 template and scaled, approximate (3-79 of ~100-550 pixels differ). Oval is approximate everywhere (0-43
// differing pixels): GDI+'s own flatten vertices are not reproduced.
// Rounded-rectangular callout (near exact: 1-16 differing pixels), Oval callout and Heart (approximate, up to ~100-600 pixels at
// 200x150) are template piece lists decoded from the builders (docs/PLAN.md "Phase 1, shapes round 4"). Not recovered: Cloud
// callout (several arcs disagree with the oracle), Curve, Polygon.
namespace shapes {
enum class Id { Line, Rectangle, Triangle, RightTriangle, Diamond, Pentagon, Hexagon,
                RightArrow, LeftArrow, UpArrow, DownArrow, Star4, Star5, Star6, Lightning,
                Oval, RoundedRect, RoundedCallout, OvalCallout, Heart };  // Oval/RoundedRect are GDI+ paths (draw_outline only; vertices() is empty for them)
constexpr int kExactMinSide = 75;  // both sides >= 75 px: scale >= 0.75 on both axes (REA, FUN_100036d80/FUN_100037254)
struct Pt { int x, y; };
// Integer-mode vertices for the box (x0,y0)-(x1,y1), x0<=x1, y0<=y1.
std::vector<Pt> vertices(Id id, int x0, int y0, int x1, int y1);
// Interior fill (Fill menu "Solid color", filled with Color 2; oracle jobs/fill1): pixel centre inside the closed path, even-odd,
// so a rectangle covers [x0, x1) x [y0, y1). Draw it BEFORE the outline. Line has no interior.
void fill_shape(const Surface& s, Id id, int x0, int y0, int x1, int y1, uint32_t color);
// width > 1 (oracle jobs/sz1: 1, 3, 5, 8 px): Line = capsule, Rectangle = square-cornered bars, Oval / Rounded rectangle = distance to
// the flattened path; polygons and template shapes use the same distance rule on their closed path (round joins; triangle at 5 px
// verified in tests/test_pen_width, the other shapes are the same code path).
void draw_outline(const Surface& s, Id id, int x0, int y0, int x1, int y1, uint32_t color, int width = 1);
// Polygon tool (oracle jobs/curve1): 1px edges are draw_gdi_line between the clicked pixels (closing edge when closed); wider pens
// stroke the path with round joins; the interior (when filled) follows fill_shape's rule.
void draw_polygon(const Surface& s, const std::vector<Pt>& pts, bool closed, uint32_t color, int width = 1);
void fill_polygon(const Surface& s, const std::vector<Pt>& pts, uint32_t color);
// Curve tool (oracle jobs/curve1): a cubic Bezier from p0 to p3 whose control points are the two "bend" points (the first drag
// sets both, the second moves c2); rasterised like the other GDI+ paths (flatten 0.25 + seg_line); width > 1 uses the stroke rule.
void draw_curve(const Surface& s, Pt p0, Pt c1, Pt c2, Pt p3, uint32_t color, int width = 1);
}  // namespace shapes
