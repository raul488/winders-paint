#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>

// Our own raster routines on a 32-bit 0x??RRGGBB buffer (docs/PLAN.md section 5, "libgdiraster").
// No Qt, no Win32. Behaviour here is self-consistent but NOT yet calibrated against real GDI
// output: that needs the Windows 7 oracle VM (plan section 6).
struct Surface {
    uint32_t* px = nullptr;
    int w = 0, h = 0;
    int stride = 0;  // pixels per row
    uint32_t* at(int x, int y) const { return px + size_t(y) * size_t(stride) + size_t(x); }
    bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h; }
};

// One-pixel line, both end points included, clipped to the surface.
// Plain Bresenham, NOT what Paint's tools use: the Pencil (and shapes) follow draw_gdi_line below.
void draw_line(const Surface& s, int x0, int y0, int x1, int y1, uint32_t color);

// The generator behind msvcrt's rand(): the original airbrush calls it directly (E-AIR in docs/PLAN.md),
// and mspaint.exe imports no srand, so the sequence starts from the CRT default seed 1.
struct MsvcrtRand {
    uint32_t seed = 1;
    int next() { seed = seed * 214013u + 2531011u; return int((seed >> 16) & 0x7FFF); }
};

// One airbrush "puff" as the original does it (decompiled routine at 0x100057a1c): 10 single pixels,
// each at a random point in a disc. diameter = max(4, (size + 1) & ~1), radius = diameter / 2;
// x and y offsets are rand() % (diameter + 1) - radius, redrawn until dx*dx + dy*dy <= radius*radius.
// Unknown: which UI brush size maps to `size`, and how often puffs are fired while the button is held.
void airbrush_puff(const Surface& s, int cx, int cy, int size, uint32_t color, MsvcrtRand& rng);

// Flood fill of the 4-connected region of identical RGB (alpha ignored) around (x, y).
// Returns the number of pixels changed; 0 if (x, y) is outside or already the target color.
// Original: ExtFloodFill(hdc, x, y, <color of the clicked pixel>, FLOODFILLSURFACE) at 0x100031ff0, so the
// match is exact (no tolerance) and GDI decides the neighbourhood.
// 4-connectivity verified against the oracle (jobs/fl1, tests/test_flood: 0 differing pixels through 1px diagonal outlines).
size_t flood_fill(const Surface& s, int x, int y, uint32_t color);

// GDI-style 1px line, both end points included, independent of drawing direction. Recovered from the oracle
// (docs/PLAN.md "Shapes, round 1"): an x-major edge is walked from its smaller-x end, a y-major edge from its
// smaller-y end, and an exact half-pixel tie keeps the pixel nearer that origin:
//   offset(i) = (2*minor*i + major - 1) / (2*major).
// Verified for polygon edges with slopes 5:6, 1:2, 5:12 and axis-aligned edges; whether Paint's Pencil/Brush
// LineTo follows the same rule is NOT verified (draw_line above is still plain Bresenham).
void draw_gdi_line(const Surface& s, int x0, int y0, int x1, int y1, uint32_t color);

// The pixels draw_gdi_line sets, in drawing order (x-major from the smaller x, y-major from the smaller y); no clipping.
void gdi_line_points(int x0, int y0, int x1, int y1, const std::function<void(int, int)>& put);
