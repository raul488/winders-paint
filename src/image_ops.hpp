#pragma once
#include <QImage>
#include <QRect>

// Whole-picture / selection transforms of the Image menu (docs/PLAN.md "Phase 2"). Pure pixel permutations and
// per-pixel maps, so they are exact by construction. Stretch/skew (resampling) is not here: it needs oracle data.
namespace imgops {
QImage flip_horizontal(const QImage& im);
QImage flip_vertical(const QImage& im);
QImage rotate90_cw(const QImage& im);   // "Rotate right 90"
QImage rotate90_ccw(const QImage& im);  // "Rotate left 90"
QImage rotate180(const QImage& im);
QImage invert_colors(const QImage& im); // RGB -> 255 - RGB, alpha kept
QImage crop(const QImage& im, QRect r);  // r clipped to the picture; empty result if nothing is left
// Resize and Skew dialog, Skew part (REA FUN_100069c88 + oracle jobs sel2/sk1; docs/PLAN.md "Phase 2"): nearest-neighbour strip shifts,
// WHOLE-degree angles (1..89, the original only takes integers), exposed corners filled with `fill`. With offset(n) = round(n*tan a):
// angles in degrees (-89..89), exposed corners filled with `fill`. With t = tan|angle| and S = round(t * extent):
//   skew_horizontal: width W + offset(H); row y moves right by offset(H-1-y) for angle > 0, by S - offset(H-1-y) for < 0.
//   skew_vertical:   height H + offset(W); column x moves down by offset(W+1-x) for angle > 0, S - offset(W+1-x) for < 0.
// (S = the growth; the "+1" in the vertical formula comes from the original's loop starting one column left of the picture.)
QImage skew_horizontal(const QImage& im, double degrees, QRgb fill);
QImage skew_vertical(const QImage& im, double degrees, QRgb fill);
// Resize part: new size = ceil(size * percent / 100) (oracle: 33% of 768x480 -> 254x159). Pixels follow oracle job rs2 (docs/PLAN.md "Phase 2,
// Resize kernel"): enlargement = exact nearest, reduction = sharpened area average (+-1 on some pixels).
QImage resize_to(const QImage& im, int width, int height);
QImage resize_percent(const QImage& im, double percentX, double percentY);
}  // namespace imgops
