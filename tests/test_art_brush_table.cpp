// Checks the recovered brush table against the real PNG resources (skips without win7mspaint/).
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <set>
#include "art_brush_table.hpp"
#include "pe_resources.hpp"

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

int main() {
    // lookup logic needs no files
    CHECK(find_art_brush_asset(2, 1)->strip_id == 50102 && find_art_brush_asset(2, 15)->strip_id == 50102);
    CHECK(find_art_brush_asset(2, 16)->strip_id == 50095 && find_art_brush_asset(2, 50)->strip_id == 50095);
    CHECK(!find_art_brush_asset(2, 0) && !find_art_brush_asset(2, 51) && !find_art_brush_asset(1, 5) && !find_art_brush_asset(9, 5));
    CHECK(find_art_brush_asset(8, 1) && find_art_brush_asset(8, 50) && !find_art_brush_asset(8, 51));
    for (int key = 2; key <= 7; ++key)   // keys 2..7 cover 1..50 with no gap and no overlap
        for (int s = 1; s <= 50; ++s) { int n = 0; for (auto& e : kArtBrushAssets) n += e.key == key && s >= e.min_size && s <= e.max_size; CHECK(n == 1); }

    const std::string exe = std::string(SOURCE_DIR) + "/win7mspaint/mspaint.exe";
    if (!std::filesystem::exists(exe)) { std::puts("SKIP: win7mspaint/ not present"); return 77; }
    PeFile pe = PeFile::load(exe);
    std::map<int, std::pair<unsigned, unsigned>> png;  // id -> w,h
    for (auto& r : pe.resources)
        if (r.type.name == "IMAGE" && r.size > 24 && !std::memcmp(&pe.bytes[r.offset], "\x89PNG", 4)) {
            const uint8_t* p = &pe.bytes[r.offset + 16];
            png[int(r.name.id)] = {unsigned(p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]), unsigned(p[4] << 24 | p[5] << 16 | p[6] << 8 | p[7])};
        }
    CHECK(png.size() == 16);
    for (auto& e : kArtBrushAssets) {
        CHECK(png.count(e.strip_id) && png.count(e.texture_id));
        const auto st = png[e.strip_id], tx = png[e.texture_id];
        CHECK(st.first > st.second);                       // a strip is wider than tall
        CHECK(e.texture_id == 50105 ? tx == std::make_pair(150u, 119u) : tx == std::make_pair(512u, 512u));  // tileable textures
    }
    // widths the code stores next to the entry (+0x2c) equal the strip widths
    CHECK(png[50103].first == 478 && png[50096].first == 577 && png[50097].first == 201 && png[50106].first == 201);
    // small-size strips are 10 px tall (key 2/3), large-size ones taller
    CHECK(png[50102].second == 10 && png[50151].second == 10 && png[50095].second == 28);
    std::puts("OK");
}
