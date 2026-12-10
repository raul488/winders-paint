#include <array>
#include <algorithm>
// Marker strokes vs the Windows 7 oracle (oracle/jobs/fit/result/b6.png). Skips if the capture is absent.
#include <QImage>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <filesystem>
#include "art_brush.hpp"
#include "art_brush_table.hpp"
#include "pe_resources.hpp"

namespace {
// G channel of the PNG resource `id` (type IMAGE) from the user's own exe.
artbrush::Strip load_strip(const PeFile& pe, int id) {
    for (const auto& r : pe.resources)
        if (r.type.name == "IMAGE" && r.name.name.empty() && int(r.name.id) == id) {
            QImage im; im.loadFromData(pe.bytes.data() + r.offset, int(r.size));
            im = im.convertToFormat(QImage::Format_RGBA8888);
            artbrush::Strip s{im.width(), im.height(), {}};
            for (int y = 0; y < s.h; ++y) for (int x = 0; x < s.w; ++x) s.g.push_back(uint8_t(qGreen(im.pixel(x, y))));
            return s;
        }
    return {};
}
}  // namespace

int main() {
    const std::string png = std::string(ORACLE_DIR) + "/jobs/fit/result/b6.png";
    if (!std::filesystem::exists(png)) { std::puts("SKIP: oracle capture absent"); return 77; }
    QImage im(QString::fromStdString(png)); im = im.convertToFormat(QImage::Format_RGB32);
    int bad = 0;
    for (int s = 0; s < 4; ++s) {
        const int L = artbrush::kWidthMarkerLike[s], x0 = 170 + 175 * s;
        auto strip = [](float, float) { return 192.f; };
        // straight stroke: exactly 150 x L pixels of ink, nothing outside
        std::vector<artbrush::Pt> line; for (int t = 0; t <= 50; ++t) line.push_back({x0 + 3 * t, 450});
        auto pl = artbrush::render_stroke(line, L, L, strip);
        int ink = 0, diff = 0;
        for (int y = 450 - 30; y < 450 + 30; ++y)
            for (int x = x0 - 20; x < x0 + 170; ++x) {
                bool o = qRed(im.pixel(x, y)) < 250, p = pl.at(x, y) > 0; ink += p; diff += o != p;
            }
        std::printf("straight L=%d ink=%d diff=%d\n", L, ink, diff);
        if (diff != 0 || ink != 150 * L) ++bad;
        // wavy stroke: within 3% of the oracle's ink
        std::vector<artbrush::Pt> wav{{x0, 300}}; for (int t = 1; t <= 50; ++t) wav.push_back({x0 + 3 * t, int(std::lround(300 + 12 * std::sin(t / 6.0)))});
        auto pw = artbrush::render_stroke(wav, L, L, strip);
        int oink = 0, wdiff = 0;
        for (int y = 300 - 40; y < 300 + 40; ++y)
            for (int x = x0 - 12; x < x0 + 162; ++x) {
                bool o = qRed(im.pixel(x, y)) < 250, p = pw.at(x, y) > 0; oink += o; wdiff += o != p;
            }
        std::printf("wavy L=%d oracle=%d diff=%d (%.1f%%)\n", L, oink, wdiff, 100.0 * wdiff / oink);
        if (wdiff * 100 > oink * 3) ++bad;
    }
    // Textured tint strips (Crayon key 6, Natural pencil key 7): strip pre-scaled to the brush, laid 1:1 along a
    // straight stroke; oracle alpha = 255 - red (black on white). Mean absolute alpha error over a 60-row window
    // around the stroke (so it includes the empty margin): measured 0.6-2.3 (Crayon) and 0.8-2.7 (Natural pencil,
    // L = 3, 5, 7, 10 = Size entry + 2; L=5 vs 6 is not separable at the second size).
    const std::string exe = std::string(SOURCE_DIR) + "/win7mspaint/mspaint.exe";
    // Oil (key 2, b4) and Watercolor (key 4, b8): strip stretched to 1200 x min(L, h), stroke end extended by L/2;
    // measured 1.3-6.0 (Oil) and 1.5-3.8 (Watercolor). The large-size strips are taller than L, so they show the
    // lower-resolution fit; tolerance is loose.
    const struct { const char* name; int file, key, L[4]; double tol; bool wide; } brushes[] = {
        {"crayon", 5, 6, {8, 16, 30, 40}, 4.0, false}, {"natural pencil", 7, 7, {3, 5, 7, 10}, 3.0, false},
        {"oil", 4, 2, {8, 16, 30, 40}, 7.0, true}, {"watercolor", 8, 4, {8, 16, 30, 40}, 5.0, true}};
    for (const auto& br : brushes) {
        const std::string cpng = std::string(ORACLE_DIR) + "/jobs/fit/result/b" + std::to_string(br.file) + ".png";
        if (!std::filesystem::exists(exe) || !std::filesystem::exists(cpng)) { std::printf("%s: SKIP (exe or capture absent)\n", br.name); continue; }
        const PeFile pe = PeFile::load(exe);
        QImage cim(QString::fromStdString(cpng)); cim = cim.convertToFormat(QImage::Format_RGB32);
        for (int s = 0; s < 4; ++s) {
            const int L = br.L[s], x0 = 170 + 175 * s;
            const auto* asset = find_art_brush_asset(br.key, L);
            artbrush::Strip raw = load_strip(pe, asset->strip_id),
                strip = br.wide ? artbrush::resize_strip(raw, 1200, std::min(L, raw.h)) : artbrush::prescale_strip(raw, L);
            std::vector<artbrush::Pt> line; for (int t = 0; t <= 50; ++t) line.push_back({x0 + 3 * t, 450});
            if (br.wide) line.push_back({x0 + 150 + L / 2, 450});
            auto pl = artbrush::render_stroke(line, L, artbrush::strip_v_extent(strip), artbrush::strip_sampler(strip));
            long sum = 0; int n = 0;
            for (int y = 420; y < 480; ++y)
                for (int x = x0 - 5; x < x0 + 160; ++x) { sum += std::abs((255 - qRed(cim.pixel(x, y))) - int(pl.at(x, y))); ++n; }
            const double mean = double(sum) / n;
            std::printf("%s L=%d strip %dx%d -> %dx%d mean alpha err %.2f\n", br.name, L, raw.w, raw.h, strip.w, strip.h, mean);
            if (mean > br.tol) ++bad;
        }
    }
    // Calligraphy 1 (b1) / 2 (b2): 45-degree nib, vertical extent L = 3, 5, 8, 10; measured 0.7-0.9 mean alpha error.
    for (int b = 1; b <= 2; ++b) {
        const std::string cpng = std::string(ORACLE_DIR) + "/jobs/fit/result/b" + std::to_string(b) + ".png";
        if (!std::filesystem::exists(cpng)) { std::puts("calligraphy: SKIP (capture absent)"); continue; }
        QImage cim(QString::fromStdString(cpng)); cim = cim.convertToFormat(QImage::Format_RGB32);
        for (int s = 0; s < 4; ++s) {
            const int L = std::array<int, 4>{3, 5, 8, 10}[s], x0 = 170 + 175 * s;
            std::vector<artbrush::Pt> line; for (int t = 0; t <= 50; ++t) line.push_back({x0 + 3 * t, 450});
            auto pl = artbrush::render_nib(line, L, b == 1);
            long sum = 0; int n = 0;
            for (int y = 420; y < 480; ++y)
                for (int x = x0 - 10; x < x0 + 160; ++x) { sum += std::abs((255 - qRed(cim.pixel(x, y))) - int(pl.at(x, y))); ++n; }
            const double mean = double(sum) / n;
            std::printf("calligraphy %d L=%d mean alpha err %.2f\n", b, L, mean);
            if (mean > 2.0) ++bad;
        }
    }
    // Plain Brush (b0): round pen, diameter W per Size entry.
    if (const std::string cpng = std::string(ORACLE_DIR) + "/jobs/fit/result/b0.png"; std::filesystem::exists(cpng)) {
        QImage cim(QString::fromStdString(cpng)); cim = cim.convertToFormat(QImage::Format_RGB32);
        for (int s = 0; s < 4; ++s) {
            const int x0 = 170 + 175 * s;
            const int W = std::array<int, 4>{1, 3, 5, 8}[s];
            {
                std::vector<artbrush::Pt> line; for (int t = 0; t <= 50; ++t) line.push_back({x0 + 3 * t, 450});
                auto pl = artbrush::render_round(line, W);
                long sum = 0; int n = 0;
                for (int y = 420; y < 480; ++y)
                    for (int x = x0 - 10; x < x0 + 160; ++x) { sum += std::abs((255 - qRed(cim.pixel(x, y))) - int(pl.at(x, y))); ++n; }
                const double mean = double(sum) / n;
                std::printf("brush W=%d mean alpha err %.3f\n", W, mean);
                if (mean > 0.5) ++bad;
            }
        }
    }
    std::puts(bad ? "FAIL" : "OK");
    return bad;
}
