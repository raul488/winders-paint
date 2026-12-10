#include "image_io.hpp"
#include <QBuffer>
#include <QFileInfo>
#include <QImageWriter>
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>
#ifdef HAVE_TIFF
#include <tiffio.h>
#endif

namespace imgio {
namespace {
struct Rgb { int r, g, b; };
// The 256-entry palette of the oracle's 8-bit BMP: Windows static colours at both ends, a 3-3-2 cube (R fastest) between.
const std::array<Rgb, 256>& pal256() {
    static const std::array<Rgb, 256> p = [] {
        std::array<Rgb, 256> t{};
        for (int i = 0; i < 256; ++i) t[i] = {(i & 7) * 32, ((i >> 3) & 7) * 32, (i >> 6) * 64};
        const Rgb lo[10] = {{0, 0, 0}, {128, 0, 0}, {0, 128, 0}, {128, 128, 0}, {0, 0, 128}, {128, 0, 128}, {0, 128, 128}, {192, 192, 192}, {192, 220, 192}, {166, 202, 240}};
        const Rgb hi[10] = {{255, 251, 240}, {160, 160, 164}, {128, 128, 128}, {255, 0, 0}, {0, 255, 0}, {255, 255, 0}, {0, 0, 255}, {255, 0, 255}, {0, 255, 255}, {255, 255, 255}};
        std::copy(lo, lo + 10, t.begin());
        std::copy(hi, hi + 10, t.begin() + 246);
        return t;
    }();
    return p;
}
const std::array<Rgb, 16>& pal16() {
    static const std::array<Rgb, 16> p = {{{0, 0, 0}, {128, 0, 0}, {0, 128, 0}, {128, 128, 0}, {0, 0, 128}, {128, 0, 128}, {0, 128, 128}, {128, 128, 128},
                                           {192, 192, 192}, {255, 0, 0}, {0, 255, 0}, {255, 255, 0}, {0, 0, 255}, {255, 0, 255}, {0, 255, 255}, {255, 255, 255}}};
    return p;
}
template <size_t N> int nearest(const std::array<Rgb, N>& pal, int r, int g, int b) {
    int best = 0, bd = 1 << 30;
    for (size_t i = 0; i < N; ++i) {
        const int d = (r - pal[i].r) * (r - pal[i].r) + (g - pal[i].g) * (g - pal[i].g) + (b - pal[i].b) * (b - pal[i].b);
        if (d < bd) { bd = d; best = int(i); }
    }
    return best;
}
int index_of(Format f, QRgb c) {
    const int r = qRed(c), g = qGreen(c), b = qBlue(c);
    switch (f) {
    case Format::MonoBmp: return r + g + b >= 383;
    case Format::Bmp16: return nearest(pal16(), r, g, b);
    default: return nearest(pal256(), (r & 0xF8) + 4, (g & 0xF8) + 4, (b & 0xF8) + 4);
    }
}
Rgb color_of(Format f, int i) { return f == Format::MonoBmp ? Rgb{i * 255, i * 255, i * 255} : f == Format::Bmp16 ? pal16()[i] : pal256()[i]; }

void put32(QByteArray& a, uint32_t v) { for (int i = 0; i < 4; ++i) a.append(char(v >> (8 * i))); }
void put16(QByteArray& a, uint16_t v) { a.append(char(v)); a.append(char(v >> 8)); }

QByteArray bmp(const QImage& im, Format f) {
    const int w = im.width(), h = im.height();
    const int bpp = f == Format::MonoBmp ? 1 : f == Format::Bmp16 ? 4 : f == Format::Bmp256 ? 8 : 24;
    const int nPal = bpp <= 8 ? 1 << bpp : 0, stride = ((w * bpp + 31) / 32) * 4;
    QByteArray a;
    a.append("BM"); put32(a, 54 + 4 * nPal + stride * h); put32(a, 0); put32(a, 54 + 4 * nPal);
    put32(a, 40); put32(a, w); put32(a, h); put16(a, 1); put16(a, bpp); put32(a, 0); put32(a, stride * h); put32(a, im.dotsPerMeterX()); put32(a, im.dotsPerMeterY()); put32(a, 0); put32(a, 0);
    for (int i = 0; i < nPal; ++i) { const Rgb c = color_of(f, i); a.append(char(c.b)); a.append(char(c.g)); a.append(char(c.r)); a.append(char(0)); }
    QByteArray row(stride, 0);
    for (int y = h - 1; y >= 0; --y) {
        row.fill(0);
        const QRgb* s = reinterpret_cast<const QRgb*>(im.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            if (bpp == 24) { row[3 * x] = char(qBlue(s[x])); row[3 * x + 1] = char(qGreen(s[x])); row[3 * x + 2] = char(qRed(s[x])); }
            else {
                const int v = index_of(f, s[x]);
                if (bpp == 8) row[x] = char(v);
                else if (bpp == 4) row[x / 2] = char(row[x / 2] | (x % 2 ? v : v << 4));
                else row[x / 8] = char(row[x / 8] | (v << (7 - x % 8)));
            }
        }
        a.append(row);
    }
    return a;
}

// GIF89a as the oracle writes it: global 256-entry table (6x7x6 cube, R slowest, G in 7 levels of 42.5, then 4 black entries),
// graphic control extension with transparent index 252, one image, LZW minimum code size 8, clear code first.
QByteArray gif(const QImage& im) {
    static const int lv6[6] = {0, 51, 102, 153, 204, 255}, lv7[7] = {0, 43, 85, 128, 170, 213, 255};
    const int w = im.width(), h = im.height();
    QByteArray a("GIF89a");
    put16(a, w); put16(a, h); a.append(char(0xF7)); a.append(char(0)); a.append(char(0));
    for (int i = 0; i < 256; ++i) {
        if (i < 252) { a.append(char(lv6[i / 42])); a.append(char(lv7[(i / 6) % 7])); a.append(char(lv6[i % 6])); } else a.append(QByteArray(3, 0));
    }
    a.append("\x21\xF9\x04\x01\x00\x00\xFC\x00", 8);
    a.append(char(0x2C)); put16(a, 0); put16(a, 0); put16(a, w); put16(a, h); a.append(char(0));
    a.append(char(8));
    std::vector<int> px(size_t(w) * h);
    for (int y = 0; y < h; ++y) {
        const QRgb* s = reinterpret_cast<const QRgb*>(im.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            auto level = [](int v, const int* lv, int n) { int b = 0; for (int i = 1; i < n; ++i) if (std::abs(v - lv[i]) < std::abs(v - lv[b])) b = i; return b; };
            px[size_t(y) * w + x] = level(qRed(s[x]), lv6, 6) * 42 + level(qGreen(s[x]), lv7, 7) * 6 + level(qBlue(s[x]), lv6, 6);
        }
    }
    QByteArray bits; uint32_t acc = 0; int nacc = 0, size = 9, next = 258;
    auto putCode = [&](int code) { acc |= uint32_t(code) << nacc; nacc += size; while (nacc >= 8) { bits.append(char(acc & 255)); acc >>= 8; nacc -= 8; } };
    std::vector<int> dict(1 << 20, -1);  // key = prefix * 256 + byte
    putCode(256);
    int prefix = px[0];
    for (size_t i = 1; i < px.size(); ++i) {
        const int key = prefix * 256 + px[i];
        if (dict[key] >= 0) { prefix = dict[key]; continue; }
        putCode(prefix);
        if (next < 4096) { dict[key] = next++; if (next > (1 << size) && size < 12) ++size; }
        else { putCode(256); std::fill(dict.begin(), dict.end(), -1); next = 258; size = 9; }
        prefix = px[i];
    }
    putCode(prefix); putCode(257);
    if (nacc) bits.append(char(acc & 255));
    for (int p = 0; p < bits.size(); p += 255) { const int n = std::min(255, int(bits.size()) - p); a.append(char(n)); a.append(bits.mid(p, n)); }
    a.append(char(0)); a.append(char(0x3B));
    return a;
}

QByteArray viaQt(const QImage& im, const char* fmt, int quality, int compression) {
    QByteArray out; QBuffer buf(&out); buf.open(QIODevice::WriteOnly);
    QImageWriter w(&buf, fmt);
    if (quality >= 0) w.setQuality(quality);
    if (compression >= 0) w.setCompression(compression);
    return w.write(im) ? out : QByteArray();
}

#ifdef HAVE_TIFF
// libtiff over a QByteArray. Tags as the oracle writes them: RGBA 8888 (unassociated alpha), LZW with the horizontal predictor,
// 4 rows per strip, ~96 dpi, one image.
struct Mem { QByteArray* a; qint64 pos = 0; };
tsize_t mread(thandle_t h, tdata_t p, tsize_t n) { auto* m = static_cast<Mem*>(h); n = std::min<qint64>(n, m->a->size() - m->pos); if (n <= 0) return 0; memcpy(p, m->a->constData() + m->pos, n); m->pos += n; return n; }
tsize_t mwrite(thandle_t h, tdata_t p, tsize_t n) { auto* m = static_cast<Mem*>(h); if (m->pos + n > m->a->size()) m->a->resize(m->pos + n); memcpy(m->a->data() + m->pos, p, n); m->pos += n; return n; }
toff_t mseek(thandle_t h, toff_t off, int whence) { auto* m = static_cast<Mem*>(h); m->pos = whence == SEEK_SET ? off : whence == SEEK_CUR ? m->pos + off : m->a->size() + off; return m->pos; }
int mclose(thandle_t) { return 0; }
toff_t msize(thandle_t h) { return static_cast<Mem*>(h)->a->size(); }
int mmap(thandle_t, tdata_t*, toff_t*) { return 0; }
void munmap_(thandle_t, tdata_t, toff_t) {}
QByteArray tiff(const QImage& src) {
    const QImage im = src.convertToFormat(QImage::Format_RGBA8888);
    QByteArray out; Mem m{&out};
    TIFF* t = TIFFClientOpen("mem", "wm", &m, mread, mwrite, mseek, mclose, msize, mmap, munmap_);
    if (!t) return {};
    const uint16_t extra[1] = {EXTRASAMPLE_UNASSALPHA};
    TIFFSetField(t, TIFFTAG_IMAGEWIDTH, uint32_t(im.width())); TIFFSetField(t, TIFFTAG_IMAGELENGTH, uint32_t(im.height()));
    TIFFSetField(t, TIFFTAG_BITSPERSAMPLE, 8); TIFFSetField(t, TIFFTAG_SAMPLESPERPIXEL, 4); TIFFSetField(t, TIFFTAG_EXTRASAMPLES, 1, extra);
    TIFFSetField(t, TIFFTAG_PHOTOMETRIC, PHOTOMETRIC_RGB); TIFFSetField(t, TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
    TIFFSetField(t, TIFFTAG_COMPRESSION, COMPRESSION_LZW); TIFFSetField(t, TIFFTAG_PREDICTOR, 2);
    TIFFSetField(t, TIFFTAG_ROWSPERSTRIP, 4); TIFFSetField(t, TIFFTAG_XRESOLUTION, 96.012); TIFFSetField(t, TIFFTAG_YRESOLUTION, 96.012);
    TIFFSetField(t, TIFFTAG_RESOLUTIONUNIT, RESUNIT_INCH);
    bool ok = true;
    for (int y = 0; y < im.height() && ok; ++y) ok = TIFFWriteScanline(t, const_cast<uchar*>(im.constScanLine(y)), uint32_t(y), 0) >= 0;
    TIFFClose(t);
    return ok ? out : QByteArray();
}
#endif
}  // namespace

Format fromExtension(const QString& path) {
    const QString e = QFileInfo(path).suffix().toLower();
    if (e == "bmp" || e == "dib") return Format::Bmp24;
    if (e == "jpg" || e == "jpeg" || e == "jpe" || e == "jfif") return Format::Jpeg;
    if (e == "gif") return Format::Gif;
    if (e == "tif" || e == "tiff") return Format::Tiff;
    return Format::Png;
}

QImage reduce(const QImage& im, Format f) {
    if (f != Format::MonoBmp && f != Format::Bmp16 && f != Format::Bmp256) return im;
    QImage out = im.convertToFormat(QImage::Format_RGB32);
    for (int y = 0; y < out.height(); ++y) {
        QRgb* s = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < out.width(); ++x) { const Rgb c = color_of(f, index_of(f, s[x])); s[x] = qRgb(c.r, c.g, c.b); }
    }
    return out;
}

QByteArray encode(const QImage& im, Format f) {
    switch (f) {
    case Format::MonoBmp: case Format::Bmp16: case Format::Bmp256: case Format::Bmp24: return bmp(im.convertToFormat(QImage::Format_RGB32), f);
    case Format::Gif: return gif(im.convertToFormat(QImage::Format_RGB32));
    case Format::Jpeg: return viaQt(im.convertToFormat(QImage::Format_RGB32), "jpeg", 94, -1);
#ifdef HAVE_TIFF
    case Format::Tiff: return tiff(im);
#else
    case Format::Tiff: return {};  // no TIFF support in this build
#endif
    default: return viaQt(im.convertToFormat(QImage::Format_ARGB32), "png", -1, -1);
    }
}
QImage decodeTiff(const QByteArray& data) {
#ifdef HAVE_TIFF
    TIFFSetWarningHandler(nullptr);  // photos carry many private tags
    QByteArray copy = data; Mem m{&copy};
    TIFF* t = TIFFClientOpen("mem", "rm", &m, mread, mwrite, mseek, mclose, msize, mmap, munmap_);
    if (!t) return {};
    uint32_t w = 0, h = 0;
    TIFFGetField(t, TIFFTAG_IMAGEWIDTH, &w); TIFFGetField(t, TIFFTAG_IMAGELENGTH, &h);
    QImage im(int(w), int(h), QImage::Format_RGBA8888);
    const bool ok = w && h && TIFFReadRGBAImageOriented(t, w, h, reinterpret_cast<uint32_t*>(im.bits()), ORIENTATION_TOPLEFT, 0);
    TIFFClose(t);
    // libtiff hands out ABGR words = RGBA bytes on little endian, which is exactly Format_RGBA8888
    return ok ? im.convertToFormat(QImage::Format_ARGB32) : QImage();
#else
    Q_UNUSED(data); return {};
#endif
}
}  // namespace imgio
