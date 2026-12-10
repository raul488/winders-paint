// Checks the parser against numbers REA observed (docs/PLAN.md E2/E3).
// Skips (exit 77) when the user's Windows 7 files are not present.
#include <cstdio>
#include <filesystem>
#include <map>
#include "pe_resources.hpp"
#include "sha256.hpp"

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

int main() {
    // SHA-256 known answer ("abc")
    CHECK(sha256_hex({'a', 'b', 'c'}) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

    const std::string dir = std::string(SOURCE_DIR) + "/win7mspaint/";
    if (!std::filesystem::exists(dir + "mspaint.exe") || !std::filesystem::exists(dir + "en-US/mspaint.exe.mui")) {
        std::puts("SKIP: win7mspaint/ not present");
        return 77;
    }

    PeFile exe = PeFile::load(dir + "mspaint.exe");
    CHECK(sha256_hex(exe.bytes) == "ff923c051ae380bf30d749ebe9cf310ccab6572d84eb81b76fb1012bcbdf557f");
    CHECK(exe.resources.size() == 1087);  // REA E2 coverage.resources
    std::map<std::string, size_t> by_type;
    for (auto& r : exe.resources) ++by_type[r.type.str()];
    CHECK(by_type["2"] == 802);       // bitmaps
    CHECK(by_type["3"] == 152);       // icons
    CHECK(by_type["IMAGE"] == 16);    // PNGs
    CHECK(by_type["UIFILE"] == 1);    // compiled ribbon
    for (auto& r : exe.resources)
        if (r.type.name == "UIFILE") {
            CHECK(r.name.name == "MSPAINT_RIBBON" && r.size == 14648);
            CHECK(std::string(reinterpret_cast<const char*>(&exe.bytes[r.offset + 9]), 7) == "SCBin89");
        }

    PeFile mui = PeFile::load(dir + "en-US/mspaint.exe.mui");
    auto s = mui.strings();
    CHECK(s.size() == 545);           // decoded earlier into docs/evidence/mui_strings.txt
    CHECK(s.at(20002) == u"&New");
    CHECK(s.at(50417) == u"Segoe UI");

    // DIB -> BMP wrapper: 859 is a 24-bit 624x16 bitmap (no palette)
    for (auto& r : exe.resources)
        if (r.type.id == RT_BITMAP && r.type.name.empty() && r.name.id == 859) {
            auto bmp = dib_to_bmp(exe.bytes.data() + r.offset, r.size);
            CHECK(bmp[0] == 'B' && bmp[10] == 54 && bmp.size() == r.size + 14);
        }

    bool threw = false;
    try { PeFile::parse({1, 2, 3}); } catch (const std::runtime_error&) { threw = true; }
    CHECK(threw);
    std::puts("OK");
}
