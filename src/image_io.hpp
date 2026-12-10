#pragma once
#include <QByteArray>
#include <QImage>

// Save-as formats of the Win7 Paint "Save as type" list, in the original's order (oracle jobs/io1, io2; docs/PLAN.md "Phase 5").
namespace imgio {
enum class Format { MonoBmp, Bmp16, Bmp256, Bmp24, Jpeg, Gif, Tiff, Png };
// Format from a file name's extension (.bmp = 24-bit); Png when unknown.
Format fromExtension(const QString& path);
// The picture as it looks after saving: the three reduced BMP types replace the document's colours (observed: everything saved
// after a monochrome save is black and white). Other formats return `im` unchanged.
//  mono : white iff r+g+b >= 383 (nearest of black/white).  16 colours: nearest of the 16 VGA colours (Euclid, first wins).
//  256  : the colour is first cut to the centre of its 5-bit cell ((c & 0xF8) + 4), then nearest of the 256 palette entries
//         (Euclid, first index wins): exact on 45998 distinct source colours.
QImage reduce(const QImage& im, Format f);
// Encoded bytes; empty on failure. JPEG = libjpeg quality 94, 4:2:0 (decoded pixels identical to the oracle's); TIFF = LZW ARGB; PNG = ARGB;
// BMP = BITMAPINFOHEADER, bottom-up, pixels per metre from the picture (0 for a new one, 3780 after opening a 96-dpi file), palette sizes 2/16/256; GIF = 89a, 6x7x6 cube palette, transparent index 252.
// shortcut: GIF colours are the plain nearest cube entry; the original dithers (algorithm Unknown, U8).
QByteArray encode(const QImage& im, Format f);
// TIFF reader for Document::load (this Qt build ships no TIFF plugin); null image on failure or when built without libtiff.
QImage decodeTiff(const QByteArray& data);
}  // namespace imgio
