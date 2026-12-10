// File formats against the Windows 7 oracle (oracle/jobs/io2/result: one photo saved in every "Save as type") plus self-checks.
// Oracle files are gitignored; their absence skips only the oracle part.
#include <QBuffer>
#include <QFile>
#include <QImage>
#include <QImageReader>
#include <cstdio>
#include "image_io.hpp"
using imgio::Format;

static QByteArray slurp(const QString& p) { QFile f(p); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }
static QImage decode(const QByteArray& d) {
    QImage i; i.loadFromData(d);
    if (i.isNull()) i = imgio::decodeTiff(d);
    return i.convertToFormat(QImage::Format_RGB32);
}
static int diff(const QImage& a, const QImage& b) {
    if (a.isNull() || a.size() != b.size()) return -1;  // null/mismatched images never count as equal
    int n = 0;
    for (int y = 0; y < a.height(); ++y) for (int x = 0; x < a.width(); ++x) n += (a.pixel(x, y) & 0xFFFFFF) != (b.pixel(x, y) & 0xFFFFFF);
    return n;
}
int main() {
    int bad = 0;
    auto check = [&](const char* what, bool ok) { std::printf("%-40s %s\n", what, ok ? "ok" : "FAIL"); bad += !ok; };
    // --- self-checks (no oracle files) ---
    QImage t(37, 23, QImage::Format_RGB32);
    for (int y = 0; y < 23; ++y) for (int x = 0; x < 37; ++x) t.setPixel(x, y, qRgb(x * 7, y * 11, (x * y) & 255));
    for (Format f : {Format::MonoBmp, Format::Bmp16, Format::Bmp256, Format::Bmp24})
        check("bmp round trip (Qt reads our bytes)", diff(decode(imgio::encode(t, f)), imgio::reduce(t, f)) == 0);
    check("png round trip", diff(decode(imgio::encode(t, Format::Png)), t) == 0);
    check("tiff round trip", diff(decode(imgio::encode(t, Format::Tiff)), t) == 0);
    {
        QImage g(300, 200, QImage::Format_RGB32);  // enough pixels to fill the LZW table at least once
        for (int y = 0; y < 200; ++y) for (int x = 0; x < 300; ++x) g.setPixel(x, y, qRgb((x * 37 + y * 11) & 255, (x * 5 ^ y * 13) & 255, (x + y * 3) & 255));
        const QImage back = decode(imgio::encode(g, Format::Gif));
        int worst = 0;
        for (int y = 0; y < 200; ++y) for (int x = 0; x < 300; ++x)
            worst = std::max({worst, std::abs(qRed(back.pixel(x, y)) - qRed(g.pixel(x, y))), std::abs(qGreen(back.pixel(x, y)) - qGreen(g.pixel(x, y))), std::abs(qBlue(back.pixel(x, y)) - qBlue(g.pixel(x, y)))});
        check("gif decodes, within half a cube step", worst <= 26);
    }
    // --- oracle (jobs/io2) ---
    const QString d = QString(ORACLE_DIR) + "/jobs/io2/result/";
    const QByteArray b24 = slurp(d + "g_b24.bmp");
    if (b24.isEmpty()) { std::printf("oracle io2 files absent: skipped\n"); return bad != 0; }
    QImage src = decode(b24);
    src.setDotsPerMeterX(3780); src.setDotsPerMeterY(3780);  // the oracle opened a 96-dpi photo
    check("24-bit BMP bytes identical", imgio::encode(src, Format::Bmp24) == b24);
    check("256-colour BMP bytes identical", imgio::encode(src, Format::Bmp256) == slurp(d + "g_c256.bmp"));
    check("16-colour BMP bytes identical", imgio::encode(src, Format::Bmp16) == slurp(d + "g_c16.bmp"));
    check("monochrome BMP bytes identical", imgio::encode(src, Format::MonoBmp) == slurp(d + "g_mono.bmp"));
    check("JPEG decodes like the oracle's (q94, 4:2:0)", diff(decode(imgio::encode(src, Format::Jpeg)), decode(slurp(d + "g_jpg.jpg"))) == 0);
    check("TIFF pixels equal the oracle's", diff(decode(imgio::encode(src, Format::Tiff)), decode(slurp(d + "g_tif.tif"))) == 0);
    check("PNG pixels equal the oracle's", diff(decode(imgio::encode(src, Format::Png)), decode(slurp(d + "g_png.png"))) == 0);
    std::printf("%s\n", bad ? "FAIL" : "OK");
    return bad != 0;
}
