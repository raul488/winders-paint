#include "ribbon_blob.hpp"
#include <cstring>
#include <stdexcept>

namespace {
struct Cur {
    const uint8_t* d;
    size_t n, p;
    void need(size_t k) const { if (k > n - p) throw std::runtime_error("ribbon: truncated"); }
    uint8_t u8() { need(1); return d[p++]; }
    uint16_t u16() { need(2); uint16_t v = uint16_t(d[p] | d[p + 1] << 8); p += 2; return v; }
    uint32_t u32() { need(4); uint32_t v = d[p] | d[p + 1] << 8 | d[p + 2] << 16 | uint32_t(d[p + 3]) << 24; p += 4; return v; }
    uint32_t peek32() const { return p + 4 <= n ? (d[p] | d[p + 1] << 8 | d[p + 2] << 16 | uint32_t(d[p + 3]) << 24) : 0xFFFFFFFFu; }
};

bool looks_like_id(uint32_t v) { return v >= 20000 && v < 65536; }

bool read_prop(Cur& c, RibbonProp& out) {
    if (c.p >= c.n) return false;
    const uint8_t t = c.d[c.p];
    if (t == 2 || t == 7 || t == 8 || t == 9) {
        if (c.n - c.p < 5) return false;
        Cur q = c; q.p++;
        const uint32_t v = q.u32();
        if (v < 1000 || v >= 65536) return false;  // not a string-table ID
        out = {t, v, 0};
        c = q;
        return true;
    }
    if (t == 5 || t == 6) {
        if (c.n - c.p < 7) return false;
        Cur q = c; q.p++;
        const uint32_t v = q.u32();
        const uint16_t dpi = q.u16();
        if (v >= 65536 || (dpi != 96 && dpi != 120 && dpi != 144 && dpi != 192)) return false;
        out = {t, v, dpi};
        c = q;
        return true;
    }
    return false;
}
}  // namespace

RibbonBlob RibbonBlob::parse(const uint8_t* data, size_t size) {
    RibbonBlob rb;
    rb.size = size;
    if (size < 25 || std::memcmp(data + 9, "SCBin89", 7) != 0) throw std::runtime_error("ribbon: bad magic");
    Cur c{data, size, 16};
    c.u32();  // 0x273 in Paint's file; meaning Unknown
    c.u32();  // 1; meaning Unknown
    const uint8_t nstr = c.u8();
    for (uint8_t i = 0; i < nstr; ++i) {
        if (c.u8() != 1) throw std::runtime_error("ribbon: string entry tag");
        const uint16_t len = c.u16();
        c.need(len);
        rb.strings.emplace_back(reinterpret_cast<const char*>(data + c.p), len);
        c.p += len;
    }
    if (c.u8() != 0x0f) throw std::runtime_error("ribbon: command section tag");
    const uint32_t count = c.u32();
    for (uint32_t i = 0; i < count; ++i) {
        RibbonCommand cmd;
        cmd.id = c.u32();
        if (!looks_like_id(cmd.id)) throw std::runtime_error("ribbon: bad command id");
        cmd.kind = c.u8();
        if (c.p < c.n && c.d[c.p] == 1) {
            c.p++;
            if (c.u32() != cmd.id) throw std::runtime_error("ribbon: repeated id mismatch");
            cmd.has_flag = true;
        }
        for (RibbonProp pr; read_prop(c, pr);) cmd.props.push_back(pr);
        rb.commands.push_back(std::move(cmd));
    }
    rb.view_offset = c.p;
    return rb;
}
