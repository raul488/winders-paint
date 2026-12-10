// Prints the decoded command section of the user's mspaint.exe ribbon as JSON.
// usage: dump_ribbon <mspaint.exe> [<mspaint.exe.mui>]   (the .mui supplies label text)
#include <cstdio>
#include <string>
#include "pe_resources.hpp"
#include "ribbon_blob.hpp"

static std::string utf8(const std::u16string& s) {
    std::string o;
    for (char16_t c : s) {
        if (c < 0x80) o += char(c);
        else if (c < 0x800) { o += char(0xC0 | c >> 6); o += char(0x80 | (c & 0x3F)); }
        else { o += char(0xE0 | c >> 12); o += char(0x80 | ((c >> 6) & 0x3F)); o += char(0x80 | (c & 0x3F)); }
    }
    return o;
}
static std::string jstr(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += char(c); }
        else if (c == '\n') o += "\\n";
        else if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += char(c);
    }
    return o + "\"";
}

int main(int argc, char** argv) {
    if (argc < 2) { std::fprintf(stderr, "usage: dump_ribbon <mspaint.exe> [<mspaint.exe.mui>]\n"); return 2; }
    try {
        PeFile exe = PeFile::load(argv[1]);
        std::map<uint32_t, std::u16string> str;
        if (argc > 2) str = PeFile::load(argv[2]).strings();
        for (const auto& r : exe.resources) {
            if (r.type.name != "UIFILE") continue;
            RibbonBlob rb = RibbonBlob::parse(exe.bytes.data() + r.offset, r.size);
            auto text = [&](uint32_t id) { auto i = str.find(id); return i == str.end() ? std::string() : utf8(i->second); };
            std::printf("{\"view_offset\":%zu,\"size\":%zu,\"commands\":[\n", rb.view_offset, rb.size);
            for (size_t i = 0; i < rb.commands.size(); ++i) {
                const auto& c = rb.commands[i];
                std::printf("{\"id\":%u,\"kind\":%u,\"label\":%s,\"props\":[", c.id, c.kind, jstr(text(c.id)).c_str());
                for (size_t j = 0; j < c.props.size(); ++j) {
                    const auto& p = c.props[j];
                    std::printf("%s{\"tag\":%u,\"value\":%u", j ? "," : "", p.tag, p.value);
                    if (p.dpi) std::printf(",\"dpi\":%u", p.dpi); else std::printf(",\"text\":%s", jstr(text(p.value)).c_str());
                    std::printf("}");
                }
                std::printf("]}%s\n", i + 1 < rb.commands.size() ? "," : "");
            }
            std::printf("]}\n");
            return 0;
        }
        std::fprintf(stderr, "no UIFILE resource found\n");
        return 1;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
}
