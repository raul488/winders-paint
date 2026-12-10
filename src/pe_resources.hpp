#pragma once
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

// Reads the resource tree of a PE32/PE32+ file. Our own parser: no Win32 involved.
struct ResId {
    uint32_t id = 0;       // valid when name is empty
    std::string name;      // set for named entries (UTF-8)
    std::string str() const { return name.empty() ? std::to_string(id) : name; }
};

struct Resource {
    ResId type, name;
    uint16_t lang = 0;
    size_t offset = 0;  // file offset of the payload
    size_t size = 0;
};

enum ResType : uint32_t {
    RT_CURSOR = 1, RT_BITMAP = 2, RT_ICON = 3, RT_MENU = 4, RT_DIALOG = 5, RT_STRING = 6,
    RT_ACCELERATOR = 9, RT_GROUP_CURSOR = 12, RT_GROUP_ICON = 14, RT_VERSION = 16, RT_HTML = 23,
    RT_MANIFEST = 24
};

struct PeFile {
    std::vector<uint8_t> bytes;
    std::vector<Resource> resources;

    // Throws std::runtime_error on malformed input.
    static PeFile load(const std::string& path);
    static PeFile parse(std::vector<uint8_t> bytes);

    // Decode every RT_STRING block into id -> text.
    std::map<uint32_t, std::u16string> strings() const;
};

// Wrap a bitmap resource (a bare DIB) into a .bmp file image.
std::vector<uint8_t> dib_to_bmp(const uint8_t* dib, size_t size);
