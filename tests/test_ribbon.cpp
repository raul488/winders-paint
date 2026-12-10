// Ribbon widget: fallback layout without assets, callbacks, exclusive tool highlight, contextual tab; with the user's exe, labels / tooltips / icons
// come from it (command id = label string id).
#include <QApplication>
#include <filesystem>
#include "ribbon.hpp"

#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    {   // no assets
        Ribbon r("/nonexistent/mspaint.exe");
        CHECK(!r.hasAssets());
        const int home = r.addTab(21000, "Home"), ctx = r.addTab(23001, "Text", true);
        CHECK(r.tabs()->count() == 2 && !r.tabs()->isTabVisible(ctx));
        auto* g = r.addGroup(home, 21300, "Tools");
        int pencil = 0, fill = 0;
        Ribbon::Btn a{21301, "Pencil", [&] { ++pencil; }}; a.tool = true;
        Ribbon::Btn b{21302, "Fill", [&] { ++fill; }}; b.tool = true;
        QToolButton *ta = r.add(g, a), *tb = r.add(g, b);
        CHECK(ta->text() == "Pencil" && ta->icon().isNull());
        ta->click(); CHECK(pencil == 1 && ta->isChecked() && !tb->isChecked());
        tb->click(); CHECK(fill == 1 && tb->isChecked() && !ta->isChecked());
        CHECK(r.button(21302) == tb);
        r.showContextual(ctx, true); CHECK(r.tabs()->isTabVisible(ctx) && r.tabs()->currentIndex() == ctx);
        r.showContextual(ctx, false); CHECK(!r.tabs()->isTabVisible(ctx) && r.tabs()->currentIndex() == home);
    }
    const std::string exe = std::string(SOURCE_DIR) + "/win7mspaint/mspaint.exe";
    if (!std::filesystem::exists(exe)) { std::puts("SKIP (assets part): exe absent"); return 0; }
    Ribbon r(exe);
    CHECK(r.hasAssets());
    for (uint32_t cmd : {21101u, 21201u, 21301u, 21306u, 21501u, 21601u}) {  // Paste, Select, Pencil, Magnifier, Shapes, Size
        CHECK(r.text(cmd, "?") != "?" && !r.text(cmd, "?").contains('&'));
        CHECK(!r.tip(cmd).isEmpty());
        CHECK(!r.icon(cmd, cmd != 21301 && cmd != 21306).isNull());  // the six tool icons have only the small image
    }
    CHECK(!r.icon(21400, false).isNull());  // Brushes group icon, reused for the gallery button
    return 0;
}
