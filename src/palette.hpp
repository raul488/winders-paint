#pragma once
#include <cstdint>

// Default colour palette of Windows 7 Paint (mspaint.exe 6.1.7600.16385), 2 rows x 10, row-major as shown
// in the ribbon, 0xRRGGBB. Recovered from the COLORREF immediates in the palette initialiser (continuation
// chunk after FUN_10000f128, file offset 0xe742..0xe8b3) and confirmed swatch-for-swatch against the oracle VM.
// The ribbon shows a third row of 10 custom-colour slots that start empty; their fill order, overflow
// behaviour and persistence are Unknown (docs/PLAN.md, U11).
inline constexpr int kPaletteColumns = 10;
inline constexpr uint32_t kDefaultPalette[2 * kPaletteColumns] = {
    0x000000, 0x7F7F7F, 0x880015, 0xED1C24, 0xFF7F27, 0xFFF200, 0x22B14C, 0x00A2E8, 0x3F48CC, 0xA349A4,
    0xFFFFFF, 0xC3C3C3, 0xB97A57, 0xFFAEC9, 0xFFC90E, 0xEFE4B0, 0xB5E61D, 0x99D9EA, 0x7092BE, 0xC8BFE7,
};
inline constexpr int kCustomColorSlots = 10;

// Swatch geometry measured from the oracle (ribbon at 96 DPI): a 20x20 cell = 1px #A0A0A0 border, 1px white,
// 16x16 colour; cells sit on a 22px pitch in 3 rows (2 default rows, then the custom row).
inline constexpr int kCellSize = 20, kCellPitch = 22, kPaletteRows = 3;
inline constexpr int kPaletteWidth = kPaletteColumns * kCellPitch - (kCellPitch - kCellSize);
inline constexpr int kPaletteHeight = kPaletteRows * kCellPitch - (kCellPitch - kCellSize);
// Index (row*10+col) of the cell containing (x,y) in palette-local pixels, or -1 for gaps/outside.
inline constexpr int palette_cell_at(int x, int y) {
    if (x < 0 || y < 0) return -1;
    int c = x / kCellPitch, r = y / kCellPitch;
    if (c >= kPaletteColumns || r >= kPaletteRows || x % kCellPitch >= kCellSize || y % kCellPitch >= kCellSize) return -1;
    return r * kPaletteColumns + c;
}
