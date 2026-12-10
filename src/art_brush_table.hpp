#pragma once
#include <cstddef>

// Which PNG resources of mspaint.exe the textured "art" brushes draw with, by brush key and size.
// Recovered from the table-building code at 0x10001e62c..0x10001f011 (docs/PLAN.md, U2): a
// std::map<int key, std::list<entry>> filled by FUN_100022750, entries of 0x78 bytes whose first
// fields are {min size, max size, strip image id, texture image id}. The ids are resource IDs
// inside the user's own exe (type IMAGE), not data we ship.
//
// Key -> brush, from comparing the strip images with strokes recorded in the Windows 7 oracle
// (visual match, not code): 6 Crayon (speckled strips), 7 Natural pencil (grainy), 8 Marker (flat grey),
// {2,3} Calligraphy 1/2 (near-identical narrow nib strips, one shared large strip) and {4,5} Oil/Watercolor
// (broad 188x67 bristle shapes). The order inside {2,3} and {4,5} is NOT yet determined.
// Unknown: how the strip is warped along the stroke and blended with the texture.
struct ArtBrushAsset {
    int key;
    int min_size, max_size;  // inclusive brush size range this entry serves
    int strip_id;            // PNG laid along the stroke
    int texture_id;          // tileable PNG
};

inline constexpr ArtBrushAsset kArtBrushAssets[] = {
    {2, 1, 15, 50102, 50098}, {3, 1, 15, 50151, 50098}, {4, 1, 15, 50144, 50146},
    {5, 1, 15, 50152, 50146}, {6, 1, 15, 50103, 50099}, {7, 1, 15, 50104, 50100},
    {2, 16, 50, 50095, 50098}, {3, 16, 50, 50095, 50098}, {4, 16, 50, 50145, 50146},
    {5, 16, 50, 50145, 50146}, {6, 16, 50, 50096, 50099}, {7, 16, 50, 50097, 50100},
    {8, 1, 50, 50106, 50105},
};

inline const ArtBrushAsset* find_art_brush_asset(int key, int size) {
    for (const auto& e : kArtBrushAssets)
        if (e.key == key && size >= e.min_size && size <= e.max_size) return &e;
    return nullptr;
}
