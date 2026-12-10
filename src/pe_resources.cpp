#include "pe_resources.hpp"
#include <cstring>
#include <fstream>

namespace {
struct Reader {
    const std::vector<uint8_t>& b;
    template <class T> T at(size_t off) const {
        if (off > b.size() || sizeof(T) > b.size() - off) throw std::runtime_error("PE: read out of range");
        T v;
        std::memcpy(&v, b.data() + off, sizeof v);  // little-endian host assumed (x86/ARM Linux)
        return v;
    }
};

std::string utf16_to_utf8(const std::u16string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        uint32_t c = s[i];
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < s.size()) c = 0x10000 + ((c - 0xD800) << 10) + (s[++i] - 0xDC00);
        if (c < 0x80) o += char(c);
        else if (c < 0x800) { o += char(0xC0 | c >> 6); o += char(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) { o += char(0xE0 | c >> 12); o += char(0x80 | ((c >> 6) & 0x3F)); o += char(0x80 | (c & 0x3F)); }
        else { o += char(0xF0 | c >> 18); o += char(0x80 | ((c >> 12) & 0x3F)); o += char(0x80 | ((c >> 6) & 0x3F)); o += char(0x80 | (c & 0x3F)); }
    }
    return o;
}
}  // namespace

PeFile PeFile::load(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("cannot open " + path);
    std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return parse(std::move(b));
}

PeFile PeFile::parse(std::vector<uint8_t> bytes) {
    PeFile pe;
    pe.bytes = std::move(bytes);
    Reader r{pe.bytes};
    if (r.at<uint16_t>(0) != 0x5A4D) throw std::runtime_error("PE: missing MZ");
    const size_t nt = r.at<uint32_t>(0x3C);
    if (r.at<uint32_t>(nt) != 0x00004550) throw std::runtime_error("PE: missing PE signature");
    const size_t nsec = r.at<uint16_t>(nt + 6);
    const size_t optsize = r.at<uint16_t>(nt + 20);
    const size_t opt = nt + 24;
    const uint16_t magic = r.at<uint16_t>(opt);
    const size_t dd = opt + (magic == 0x20B ? 112 : magic == 0x10B ? 96 : throw std::runtime_error("PE: bad optional header"));
    const uint32_t res_rva = r.at<uint32_t>(dd + 2 * 8);
    if (!res_rva) return pe;  // no resources

    const size_t sec = opt + optsize;
    auto rva_to_off = [&](uint32_t rva) -> size_t {
        for (size_t i = 0; i < nsec; ++i) {
            const size_t s = sec + i * 40;
            const uint32_t va = r.at<uint32_t>(s + 12), vsz = r.at<uint32_t>(s + 8), raw = r.at<uint32_t>(s + 20), rsz = r.at<uint32_t>(s + 16);
            if (rva >= va && rva < va + (vsz > rsz ? vsz : rsz)) return raw + (rva - va);
        }
        throw std::runtime_error("PE: RVA not in any section");
    };
    const size_t base = rva_to_off(res_rva);

    auto read_id = [&](uint32_t v) {
        ResId id;
        if (v & 0x80000000u) {
            const size_t p = base + (v & 0x7FFFFFFFu);
            const uint16_t n = r.at<uint16_t>(p);
            std::u16string s(n, u'\0');
            for (uint16_t i = 0; i < n; ++i) s[i] = r.at<uint16_t>(p + 2 + 2 * i);
            id.name = utf16_to_utf8(s);
        } else {
            id.id = v;
        }
        return id;
    };
    struct Entry { uint32_t name, off; };
    auto entries = [&](size_t dir) {
        std::vector<Entry> v;
        const size_t n = size_t(r.at<uint16_t>(dir + 12)) + r.at<uint16_t>(dir + 14);
        if (n > 65536) throw std::runtime_error("PE: resource directory too large");
        for (size_t i = 0; i < n; ++i) v.push_back({r.at<uint32_t>(dir + 16 + 8 * i), r.at<uint32_t>(dir + 20 + 8 * i)});
        return v;
    };
    // type -> name -> language -> data entry
    for (auto t : entries(base)) {
        if (!(t.off & 0x80000000u)) continue;
        for (auto n : entries(base + (t.off & 0x7FFFFFFFu))) {
            if (!(n.off & 0x80000000u)) continue;
            for (auto l : entries(base + (n.off & 0x7FFFFFFFu))) {
                if (l.off & 0x80000000u) continue;
                const size_t de = base + l.off;
                Resource res;
                res.type = read_id(t.name);
                res.name = read_id(n.name);
                res.lang = uint16_t(l.name);
                res.size = r.at<uint32_t>(de + 4);
                res.offset = rva_to_off(r.at<uint32_t>(de));
                if (res.offset > pe.bytes.size() || res.size > pe.bytes.size() - res.offset)
                    throw std::runtime_error("PE: resource payload out of range");
                pe.resources.push_back(std::move(res));
            }
        }
    }
    return pe;
}

std::map<uint32_t, std::u16string> PeFile::strings() const {
    std::map<uint32_t, std::u16string> out;
    for (const auto& res : resources) {
        if (res.type.name.size() || res.type.id != RT_STRING) continue;
        size_t p = res.offset;
        const size_t end = res.offset + res.size;
        for (uint32_t i = 0; i < 16; ++i) {
            if (p + 2 > end) break;
            uint16_t len;
            std::memcpy(&len, bytes.data() + p, 2);
            p += 2;
            if (size_t(len) * 2 > end - p) throw std::runtime_error("PE: bad string table");
            if (len) {
                std::u16string s(len, u'\0');
                std::memcpy(s.data(), bytes.data() + p, size_t(len) * 2);
                out[(res.name.id - 1) * 16 + i] = std::move(s);
            }
            p += size_t(len) * 2;
        }
    }
    return out;
}

std::vector<uint8_t> dib_to_bmp(const uint8_t* dib, size_t size) {
    if (size < 40) throw std::runtime_error("DIB too small");
    auto u32 = [&](size_t o) { uint32_t v; std::memcpy(&v, dib + o, 4); return v; };
    uint16_t bpp;
    std::memcpy(&bpp, dib + 14, 2);
    const uint32_t hdr = u32(0), comp = u32(16), used = u32(32);
    const uint32_t colors = used ? used : (bpp <= 8 ? 1u << bpp : 0);
    const uint32_t masks = (comp == 3 && hdr == 40) ? 12 : 0;
    const uint32_t off = 14 + hdr + masks + colors * 4;
    std::vector<uint8_t> out(14 + size);
    out[0] = 'B'; out[1] = 'M';
    const uint32_t total = uint32_t(out.size());
    std::memcpy(&out[2], &total, 4);
    std::memcpy(&out[10], &off, 4);
    std::memcpy(&out[14], dib, size);
    return out;
}
