// Dumps resources from the USER'S OWN mspaint.exe / .mui into a directory.
// Nothing here is distributed; the output stays on the user's machine.
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include "pe_resources.hpp"
#include "sha256.hpp"

namespace fs = std::filesystem;

// SHA-256 of the Windows 7 RTM 6.1.7600.16385 files this port targets (docs/PLAN.md section 1).
static const char* kKnown[] = {
    "ff923c051ae380bf30d749ebe9cf310ccab6572d84eb81b76fb1012bcbdf557f",  // mspaint.exe
    "688c9c7990053c5e67e378850b5d85e2631af1493c24d4c4e8c90e956c44718a",  // en-US/mspaint.exe.mui
};

static const char* type_dir(const ResId& t) {
    if (!t.name.empty()) return nullptr;
    switch (t.id) {
        case RT_CURSOR: return "cursor"; case RT_BITMAP: return "bitmap"; case RT_ICON: return "icon";
        case RT_MENU: return "menu"; case RT_DIALOG: return "dialog"; case RT_STRING: return "string";
        case RT_ACCELERATOR: return "accelerator"; case RT_GROUP_CURSOR: return "group_cursor";
        case RT_GROUP_ICON: return "group_icon"; case RT_VERSION: return "version";
        case RT_HTML: return "html"; case RT_MANIFEST: return "manifest";
    }
    return nullptr;
}

int main(int argc, char** argv) {
    bool force = false;
    std::vector<const char*> args;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--force")) force = true;
        else args.push_back(argv[i]);
    }
    if (args.size() != 2) {
        std::fprintf(stderr, "usage: extract_assets [--force] <mspaint.exe|.mui> <out-dir>\n");
        return 2;
    }
    try {
        PeFile pe = PeFile::load(args[0]);
        const std::string hash = sha256_hex(pe.bytes);
        bool known = false;
        for (auto k : kKnown) known |= hash == k;
        if (!known && !force) {
            std::fprintf(stderr, "refusing: sha256 %s is not the targeted Windows 7 RTM build (use --force)\n", hash.c_str());
            return 1;
        }
        size_t n = 0;
        for (const auto& r : pe.resources) {
            const char* td = type_dir(r.type);
            std::string dir = td ? td : "type_" + r.type.str();
            fs::path d = fs::path(args[1]) / dir;
            fs::create_directories(d);
            const uint8_t* p = pe.bytes.data() + r.offset;
            std::vector<uint8_t> payload(p, p + r.size);
            std::string ext = ".bin";
            if (r.type.name.empty() && r.type.id == RT_BITMAP) { payload = dib_to_bmp(p, r.size); ext = ".bmp"; }
            else if (r.size > 8 && !std::memcmp(p, "\x89PNG", 4)) ext = ".png";
            else if (r.type.name.empty() && r.type.id == RT_MANIFEST) ext = ".xml";
            std::string fname = r.name.str() + "_" + std::to_string(r.lang) + ext;
            std::ofstream(d / fname, std::ios::binary).write(reinterpret_cast<const char*>(payload.data()), std::streamsize(payload.size()));
            ++n;
        }
        std::printf("%zu resources written to %s (sha256 %s)\n", n, args[1], hash.c_str());
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
}
