// Numbers below come from the byte-level decode in docs/PLAN.md (U1 status entry).
#include <cstdio>
#include <filesystem>
#include <map>
#include "pe_resources.hpp"
#include "ribbon_blob.hpp"

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

int main() {
    const std::string dir = std::string(SOURCE_DIR) + "/win7mspaint/";
    if (!std::filesystem::exists(dir + "mspaint.exe") || !std::filesystem::exists(dir + "en-US/mspaint.exe.mui")) {
        std::puts("SKIP: win7mspaint/ not present");
        return 77;
    }
    PeFile exe = PeFile::load(dir + "mspaint.exe");
    auto str = PeFile::load(dir + "en-US/mspaint.exe.mui").strings();
    const Resource* ui = nullptr;
    for (auto& r : exe.resources) if (r.type.name == "UIFILE") ui = &r;
    CHECK(ui);
    RibbonBlob rb = RibbonBlob::parse(exe.bytes.data() + ui->offset, ui->size);

    CHECK(rb.strings.size() == 11 && rb.strings[0] == "Small" && rb.strings[2] == "StandardItems");
    CHECK(rb.commands.size() == 114);           // equals the count field 0x72 in the section header
    CHECK(rb.commands.front().id == 20000 && rb.commands.back().id == 33000);
    size_t props = 0;
    std::map<int, size_t> by_tag;
    for (auto& c : rb.commands)
        for (auto& p : c.props) {
            ++props; ++by_tag[p.tag];
            if (p.tag != 5 && p.tag != 6) CHECK(str.count(p.value));  // every text property resolves in the .mui
        }
    CHECK(props == 812);
    CHECK(by_tag[5] == 380 && by_tag[6] == 196 && by_tag[7] == 88 && by_tag[8] == 70 && by_tag[9] == 67 && by_tag[2] == 11);

    // 20002 is "&New": keytip "N" (36202), tooltip "New (Ctrl+N)" (36001), 4 small + 4 large images
    const RibbonCommand* nw = nullptr;
    for (auto& c : rb.commands) if (c.id == 20002) nw = &c;
    CHECK(nw && str.at(20002) == u"&New" && nw->kind == 12 && nw->props.size() == 11);
    CHECK(nw->props[0].tag == 7 && str.at(nw->props[0].value) == u"N");
    CHECK(nw->props[1].tag == 8 && str.at(nw->props[1].value) == u"New (Ctrl+N)");
    CHECK(nw->props[3].value == 60001 && nw->props[3].dpi == 96 && nw->props[6].dpi == 192);

    CHECK(rb.view_offset == 0x1946 && rb.view_offset < rb.size);

    bool threw = false;
    try { RibbonBlob::parse(exe.bytes.data(), 40); } catch (const std::runtime_error&) { threw = true; }
    CHECK(threw);
    std::puts("OK");
}
