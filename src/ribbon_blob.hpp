#pragma once
#include <cstdint>
#include <string>
#include <vector>

// Parser for the compiled ribbon resource (UIFILE/MSPAINT_RIBBON, magic "SCBin89").
// Format recovered by reading the bytes of the user's own file; see docs/PLAN.md U1.
// Decoded: header, string table, and the command section. NOT decoded: the view/layout
// section that follows (`view_offset` .. end).
struct RibbonProp {
    // tag meanings are inferred from the strings they point at (docs/PLAN.md status log):
    // 2 Description, 5 SmallImage, 6 LargeImage, 7 Keytip, 8 TooltipTitle, 9 TooltipDescription
    uint8_t tag = 0;
    uint32_t value = 0;  // string-table ID (2,7,8,9) or bitmap resource ID (5,6)
    uint16_t dpi = 0;    // only for tags 5 and 6
};

struct RibbonCommand {
    uint32_t id = 0;    // also the string-table ID of its label
    uint8_t kind = 0;   // meaning Unknown (U1): numeric code kept as found
    bool has_flag = false;  // the optional 0x01 byte + repeated id was present
    std::vector<RibbonProp> props;
};

struct RibbonBlob {
    std::vector<std::string> strings;   // "Small", "MajorItems", ... (token table)
    std::vector<RibbonCommand> commands;
    size_t view_offset = 0;             // first byte after the command section
    size_t size = 0;

    // Throws std::runtime_error when the bytes do not follow the recovered grammar.
    static RibbonBlob parse(const uint8_t* data, size_t size);
};
