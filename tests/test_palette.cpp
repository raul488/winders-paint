// Every default palette colour must occur as a COLORREF (bytes R,G,B,0) in mspaint.exe's code (skips without it).
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include "palette.hpp"
#include "pe_resources.hpp"

int main() {
    static_assert(sizeof(kDefaultPalette) / sizeof(kDefaultPalette[0]) == 20);
    // hit-testing: swatch interiors map to cells, the 2px gutters and the outside to -1
    static_assert(palette_cell_at(0, 0) == 0 && palette_cell_at(19, 19) == 0 && palette_cell_at(20, 0) == -1);
    static_assert(palette_cell_at(22, 22) == 11 && palette_cell_at(9 * 22 + 5, 2 * 22 + 5) == 29);
    static_assert(palette_cell_at(kPaletteWidth, 0) == -1 && palette_cell_at(0, kPaletteHeight) == -1 && palette_cell_at(-1, 0) == -1);
    const std::string exe = std::string(SOURCE_DIR) + "/win7mspaint/mspaint.exe";
    if (!std::filesystem::exists(exe)) { std::puts("SKIP: win7mspaint/ not present"); return 77; }
    PeFile pe = PeFile::load(exe);
    int bad = 0;
    for (uint32_t c : kDefaultPalette) {
        if (c == 0) continue;  // black is a zeroed slot, not an immediate
        const uint8_t pat[4] = {uint8_t(c >> 16), uint8_t(c >> 8), uint8_t(c), 0};
        if (std::search(pe.bytes.begin(), pe.bytes.end(), pat, pat + 4) == pe.bytes.end()) { std::fprintf(stderr, "missing #%06X\n", c); ++bad; }
    }
    std::puts(bad ? "FAIL" : "OK");
    return bad;
}
