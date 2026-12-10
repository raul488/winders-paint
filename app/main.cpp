#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QMainWindow>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollArea>
#include <QStatusBar>
#include <QStyle>
#include <QTimer>
#include <functional>
#include "canvas.hpp"
#include "palette_widget.hpp"
#include "ribbon.hpp"

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    Document doc;
    QMainWindow win;
    auto* canvas = new Canvas(&doc);
    // The user's own exe: MSPAINT_EXE, else win7mspaint/mspaint.exe in the working directory or in a parent of the executable (build/ inside the repo).
    std::string exePath = qEnvironmentVariableIsSet("MSPAINT_EXE") ? qgetenv("MSPAINT_EXE").toStdString() : std::string("win7mspaint/mspaint.exe");
    if (!qEnvironmentVariableIsSet("MSPAINT_EXE"))
        for (const QString& dir : {QString("."), QCoreApplication::applicationDirPath() + "/..", QCoreApplication::applicationDirPath() + "/../.."})
            if (QFileInfo::exists(dir + "/win7mspaint/mspaint.exe")) { exePath = (dir + "/win7mspaint/mspaint.exe").toStdString(); break; }
    try { canvas->loadCursors(PeFile::load(exePath)); } catch (const std::exception&) {}  // no exe: stock cursors
    auto* ribbon = new Ribbon(exePath);  // labels/tooltips/icons from the user's own exe; plain fallbacks without it
    auto* scroll = new QScrollArea;
    scroll->setWidget(canvas);
    scroll->setBackgroundRole(QPalette::Dark);
    auto* central = new QWidget;
    auto* page = new QVBoxLayout(central);
    page->setContentsMargins(0, 0, 0, 0);
    page->setSpacing(0);
    auto* topRow = new QHBoxLayout;
    topRow->setContentsMargins(4, 2, 4, 0);
    page->addLayout(topRow);
    page->addWidget(ribbon);
    page->addWidget(scroll, 1);
    win.setCentralWidget(central);
    // Color 1 / Color 2 boxes plus the palette (Colors group of the Home tab).
    auto* palette = new PaletteWidget;
    // Oracle (jobs/sel4): Color 1 / Color 2 are selectable boxes; a left click on a swatch sets the SELECTED box (Color 1 at start;
    // after clicking the Color 2 box it sets Color 2). A right click on a swatch did nothing in the oracle runs (mouse_event
    // RIGHTDOWN/UP): Unknown whether that is the original's behaviour or the injection, so right click here sets Color 2.
    QRgb c1 = qRgb(0, 0, 0), c2 = qRgb(255, 255, 255);
    int selected = 0;
    QToolButton* colorBtn[2] = {nullptr, nullptr};
    auto paintBoxes = [&] {  // Color 1 / Color 2 large buttons, the framed swatch is the icon (oracle z100: Color 1 ~30 px, Color 2 ~22 px)
        for (int i = 0; i < 2; ++i) {
            if (!colorBtn[i]) continue;
            QPixmap pm(32, 32);
            pm.fill(Qt::transparent);
            QPainter p(&pm);
            const int s = i == 0 ? 30 : 22, o = (32 - s) / 2;
            p.fillRect(o, o, s, s, QColor(128, 128, 128));
            p.fillRect(o + 1, o + 1, s - 2, s - 2, Qt::white);
            p.fillRect(o + 2, o + 2, s - 4, s - 4, QColor::fromRgb(i ? c2 : c1));
            p.end();
            colorBtn[i]->setIcon(pm);
            colorBtn[i]->setChecked(i == selected);
        }
    };
    QObject::connect(palette, &PaletteWidget::colorPicked, [&](QRgb c, Qt::MouseButton b) {
        (b == Qt::LeftButton && selected == 0 ? c1 : c2) = c;
        canvas->setColors(c1, c2); paintBoxes();
    });
    QObject::connect(canvas, &Canvas::colorPicked, [&](QRgb c, Qt::MouseButton b) {
        (b == Qt::LeftButton ? c1 : c2) = c; canvas->setColors(c1, c2); paintBoxes();
    });
    win.setWindowTitle("Paint");

    auto refresh = [&] {
        canvas->documentChanged();
        win.setWindowTitle((doc.path().isEmpty() ? QString("Untitled") : QFileInfo(doc.path()).fileName()) + " - Paint");
    };
    auto commitAndRun = [&](auto fn) { canvas->finishText(); canvas->commitSelection(); fn(); };
    auto fail = [&](const QString& msg) { QMessageBox::warning(&win, "Paint", msg); };
    auto T = [&](uint32_t id, const char* fallback) { return ribbon->text(id, fallback); };

    // Shortcuts come from the original's accelerator table (docs/PLAN.md section 3). The menus below are the ribbon's drop-downs and the
    // application menu; their actions are also added to the window so the shortcuts work without a menu bar.
    auto* file = new QMenu(&win);
    file->addAction(T(20002, "&New"), QKeySequence::New, [&] { doc = Document(); refresh(); });
    file->addAction(T(20003, "&Open"), QKeySequence::Open, [&] {
        QString err, p = QFileDialog::getOpenFileName(&win, "Open", {}, "Pictures (*.png *.bmp *.jpg *.jpeg *.gif *.tif *.tiff);;All files (*)");
        if (!p.isEmpty()) { if (doc.load(p, &err)) refresh(); else fail(err); }
    });
    // "Save as type" list in the original's order (oracle jobs/io2); the chosen type, not the typed extension, decides the format.
    struct Type { const char* label; const char* ext; imgio::Format fmt; };
    static const Type kTypes[] = {{"Monochrome Bitmap (*.bmp;*.dib)", "bmp", imgio::Format::MonoBmp}, {"16 Color Bitmap (*.bmp;*.dib)", "bmp", imgio::Format::Bmp16},
                                  {"256 Color Bitmap (*.bmp;*.dib)", "bmp", imgio::Format::Bmp256}, {"24-bit Bitmap (*.bmp;*.dib)", "bmp", imgio::Format::Bmp24},
                                  {"JPEG (*.jpg;*.jpeg;*.jpe;*.jfif)", "jpg", imgio::Format::Jpeg}, {"GIF (*.gif)", "gif", imgio::Format::Gif},
                                  {"TIFF (*.tif;*.tiff)", "tif", imgio::Format::Tiff}, {"PNG (*.png)", "png", imgio::Format::Png}};
    QAction* saveAs = file->addAction(T(20005, "Save &as"), QKeySequence(Qt::Key_F12), [&] {
        canvas->finishText();
        QStringList filters;
        for (const Type& t : kTypes) filters << t.label;
        QString err, chosen = kTypes[7].label, p = QFileDialog::getSaveFileName(&win, "Save As", doc.path(), filters.join(";;"), &chosen);
        if (p.isEmpty()) return;
        const Type* ty = &kTypes[7];
        for (const Type& t : kTypes) if (chosen == t.label) ty = &t;
        if (QFileInfo(p).suffix().isEmpty()) p += QString(".") + ty->ext;
        if (doc.save(p, ty->fmt, &err)) refresh(); else fail(err);
    });
    QAction* save = file->addAction(T(20004, "&Save"), QKeySequence::Save, [&] {
        canvas->finishText();
        QString err;
        if (doc.path().isEmpty()) saveAs->trigger(); else if (doc.save(doc.path(), &err)) refresh(); else fail(err);
    });
    file->addAction(T(20028, "E&xit"), QKeySequence::Quit, [&] { win.close(); });

    auto* edit = new QMenu(&win);
    QAction* undo = edit->addAction("&Undo", QKeySequence::Undo, [&] { commitAndRun([&] { doc.undo(); refresh(); }); });
    QAction* redo = edit->addAction("&Redo", QKeySequence(Qt::CTRL | Qt::Key_Y), [&] { commitAndRun([&] { doc.redo(); refresh(); }); });
    QAction* cut = edit->addAction(T(21104, "Cu&t"), QKeySequence::Cut, [&] { QApplication::clipboard()->setImage(canvas->cutSelection()); });
    QAction* copy = edit->addAction(T(21105, "&Copy"), QKeySequence::Copy, [&] { if (canvas->hasSelection()) QApplication::clipboard()->setImage(canvas->copySelection()); });
    QAction* paste = edit->addAction(T(21101, "&Paste"), QKeySequence::Paste, [&] { canvas->paste(QApplication::clipboard()->image()); });

    // Tool state: the Size menu drives the pen width, the eraser side and the art-brush size together; `current` re-applies the active tool.
    static const int kWidths[4] = {1, 3, 5, 8}, kEraser[4] = {4, 6, 8, 10};  // oracle jobs/sz1, jobs/er1
    int sizeIdx = 1;                                                           // default Size entry: 3 px (oracle)
    std::function<void()> current;
    int textTab = -1;
    QToolButton *outlineBtn = nullptr, *fillBtn = nullptr;
    std::function<void()> rebuildSize;  // set with the Size button below
    auto select = [&](uint32_t cmd, std::function<void()> fn, bool text = false, bool shape = false) {
        canvas->finishText();  // picking any tool commits an open text box
        current = fn;
        fn();
        if (QToolButton* b = ribbon->button(cmd)) b->setChecked(true);
        ribbon->showContextual(textTab, text);
        if (outlineBtn) { outlineBtn->setEnabled(shape); fillBtn->setEnabled(shape); }
        if (!ribbon->button(cmd)) ribbon->clearTool();  // shapes gallery: no tool button stays highlighted
        if (rebuildSize) rebuildSize();  // oracle jobs/fill1: greyed out without a shape tool
        canvas->setFocus();
    };

    // Select menu / Image group
    auto* selectMenu = new QMenu(&win);
    selectMenu->addAction(T(21203, "&Rectangular selection"), [&] { select(21201, [&] { canvas->setTool(Canvas::Tool::Select); }); });
    selectMenu->addAction(T(21204, "&Free-form selection"), [&] { select(21201, [&] { canvas->setTool(Canvas::Tool::FreeSelect); }); });
    QAction* selAll = selectMenu->addAction(T(21205, "Select &all"), QKeySequence::SelectAll, [&] { select(21201, [&] { canvas->setTool(Canvas::Tool::Select); }); canvas->selectAll(); });
    selectMenu->addAction(T(21206, "&Invert selection"))->setEnabled(false);  // Unknown, not implemented (docs/PLAN.md Phase 2 leftovers)
    QAction* del = selectMenu->addAction(T(21207, "&Delete"), QKeySequence::Delete, [&] { canvas->deleteSelection(); });
    auto* transparent = selectMenu->addAction(T(21208, "&Transparent selection"));
    transparent->setCheckable(true);
    QObject::connect(transparent, &QAction::toggled, [&](bool on) { canvas->setTransparentSelection(on); });
    QAction* crop = new QAction(T(21211, "C&rop"), &win);
    QObject::connect(crop, &QAction::triggered, [&] { canvas->cropToSelection(); });
    crop->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_X));
    QAction* resize = new QAction(T(21212, "Re&size"), &win);
    resize->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_W));
    QObject::connect(resize, &QAction::triggered, [&] {
        QDialog dlg(&win);
        dlg.setWindowTitle("Resize and Skew");
        QFormLayout form(&dlg);
        auto spin = [&](const char* label, double lo, double hi, double v) {
            auto* s = new QDoubleSpinBox; s->setRange(lo, hi); s->setDecimals(0); s->setValue(v); form.addRow(label, s); return s; };
        auto *rh = spin("Resize horizontal (%)", 1, 500, 100), *rv = spin("Resize vertical (%)", 1, 500, 100),
             *sh = spin("Skew horizontal (degrees)", -89, 89, 0), *sv = spin("Skew vertical (degrees)", -89, 89, 0);
        QDialogButtonBox box(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        form.addRow(&box);
        QObject::connect(&box, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        QObject::connect(&box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        if (dlg.exec() == QDialog::Accepted) canvas->resizeSkew(rh->value(), rv->value(), sh->value(), sv->value());
    });
    auto* rotateMenu = new QMenu(&win);
    rotateMenu->addAction(T(21214, "Rotate &right 90°"), [&] { canvas->rotate(90); });
    rotateMenu->addAction(T(21215, "Rotate &left 90°"), [&] { canvas->rotate(270); });
    rotateMenu->addAction(T(21216, "Ro&tate 180°"), [&] { canvas->rotate(180); });
    rotateMenu->addAction(T(21217, "Flip &vertical"), [&] { canvas->flip(false); });
    rotateMenu->addAction(T(21218, "Flip &horizontal"), [&] { canvas->flip(true); });
    QAction* invert = new QAction("&Invert colors", &win);  // no ribbon button in the original's Home tab; keeps the accelerator
    invert->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_I));
    QObject::connect(invert, &QAction::triggered, [&] { canvas->invertColors(); });

    // Brushes and Shapes menus. Art brush strips come from the user's own mspaint.exe (MSPAINT_EXE, else ./win7mspaint/mspaint.exe).
    static ArtBrushes brushes(exePath);
    // Brushes drop-down gallery: 4 x 3 cells of 40 px with the 32 px images 40304 + 10 k (k = gallery order; view section of the compiled
    // ribbon: item 32 x 32, 4 columns). The large button shows the selected brush's image.
    static const ArtBrushes::Kind kBrushes[9] = {ArtBrushes::Kind::Brush, ArtBrushes::Kind::Calligraphy1, ArtBrushes::Kind::Calligraphy2, ArtBrushes::Kind::Airbrush,
        ArtBrushes::Kind::Oil, ArtBrushes::Kind::Crayon, ArtBrushes::Kind::Marker, ArtBrushes::Kind::NaturalPencil, ArtBrushes::Kind::Watercolor};
    ArtBrushes::Kind curKind = ArtBrushes::Kind::Brush;
    std::vector<Ribbon::Item> brushItems;
    for (int k = 0; k < 9; ++k)
        brushItems.push_back({ribbon->bitmapIcon(40304 + 10 * k), ArtBrushes::name(kBrushes[k]), [&, k] {
            curKind = kBrushes[k];
            if (QToolButton* b = ribbon->button(21401); b && !ribbon->bitmapIcon(40304 + 10 * k).isNull()) b->setIcon(ribbon->bitmapIcon(40304 + 10 * k));
            select(21401, [&, k] {
                if (!canvas->setArtBrush(&brushes, kBrushes[k], sizeIdx)) QMessageBox::warning(&win, "Paint", "This brush needs the strip images from your own mspaint.exe (set MSPAINT_EXE).");
            });
        }});
    QMenu* brushMenu = ribbon->galleryMenu(brushItems, 4, QSize(40, 40));
    // Shapes in-ribbon gallery, order of the oracle screenshot (6 columns, 3 visible rows; the 4th row's order is inferred); image = 16 px bitmap
    // 40701 + 10 * r, r = the resource order (line, curve, polygon, rounded rect, rect, oval, triangle, right triangle, diamond, pentagon,
    // hexagon, oval callout, cloud callout, rounded callout, 4/5/6-point star, heart, lightning, left/right/up/down arrow).
    struct ShapeItem { const char* name; int res; std::function<void()> set; };
    const ShapeItem kShapeItems[] = {
        {"Line", 0, [&] { canvas->setShape(shapes::Id::Line); }}, {"Curve", 1, [&] { canvas->setCurveTool(); }},
        {"Oval", 5, [&] { canvas->setShape(shapes::Id::Oval); }}, {"Rectangle", 4, [&] { canvas->setShape(shapes::Id::Rectangle); }},
        {"Rounded rectangle", 3, [&] { canvas->setShape(shapes::Id::RoundedRect); }}, {"Polygon", 2, [&] { canvas->setPolygonTool(); }},
        {"Triangle", 6, [&] { canvas->setShape(shapes::Id::Triangle); }}, {"Right triangle", 7, [&] { canvas->setShape(shapes::Id::RightTriangle); }},
        {"Diamond", 8, [&] { canvas->setShape(shapes::Id::Diamond); }}, {"Pentagon", 9, [&] { canvas->setShape(shapes::Id::Pentagon); }},
        {"Hexagon", 10, [&] { canvas->setShape(shapes::Id::Hexagon); }}, {"Right arrow", 20, [&] { canvas->setShape(shapes::Id::RightArrow); }},
        {"Left arrow", 19, [&] { canvas->setShape(shapes::Id::LeftArrow); }}, {"Up arrow", 21, [&] { canvas->setShape(shapes::Id::UpArrow); }},
        {"Down arrow", 22, [&] { canvas->setShape(shapes::Id::DownArrow); }}, {"4-point star", 14, [&] { canvas->setShape(shapes::Id::Star4); }},
        {"5-point star", 15, [&] { canvas->setShape(shapes::Id::Star5); }}, {"6-point star", 16, [&] { canvas->setShape(shapes::Id::Star6); }},
        {"Rounded rectangular callout", 13, [&] { canvas->setShape(shapes::Id::RoundedCallout); }}, {"Oval callout", 11, [&] { canvas->setShape(shapes::Id::OvalCallout); }},
        {"Cloud callout", 12, nullptr},  // not implemented (docs/PLAN.md Phase 1 leftovers)
        {"Heart", 17, [&] { canvas->setShape(shapes::Id::Heart); }}, {"Lightning", 18, [&] { canvas->setShape(shapes::Id::Lightning); }}};
    std::vector<Ribbon::Item> shapeItems;
    for (const ShapeItem& s : kShapeItems)
        shapeItems.push_back({ribbon->bitmapIcon(40701 + 10 * s.res), s.name, s.set ? std::function<void()>([&, set = s.set] { select(0, set, false, true); }) : nullptr});
    auto* outlineMenu = new QMenu(&win);
    auto* outlineGroup = new QActionGroup(outlineMenu);
    // Items as built by the exe's gallery loader (FUN_100077b00, REA 2026-12-09): label strings 50301..50307 / 50351..50357, icons 41001 /
    // 41011 (outline) or 41021 / 41031 (fill), then Crayon 41061, Marker 41071, Oil 41051, Natural pencil 41081, Watercolor 41041 (shared by
    // both menus). The five brush styles are not implemented (docs/PLAN.md Phase 1).
    for (auto [label, on] : {std::pair{"No outline", false}, std::pair{"Solid color", true}}) {
        QAction* a = outlineMenu->addAction(ribbon->bitmapIcon(on ? 41011 : 41001), label, [&, on = on] { canvas->setShapeOutline(on); });
        a->setCheckable(true); a->setChecked(on); outlineGroup->addAction(a);
    }
    auto* fillMenu = new QMenu(&win);
    auto* fillGroup = new QActionGroup(fillMenu);
    for (auto [label, on] : {std::pair{"No fill", false}, std::pair{"Solid color (Color 2)", true}}) {
        QAction* a = fillMenu->addAction(ribbon->bitmapIcon(on ? 41031 : 41021), label, [&, on = on] { canvas->setShapeFill(on); });
        a->setCheckable(true); a->setChecked(!on); fillGroup->addAction(a);
    }
    for (QMenu* menu : {outlineMenu, fillMenu})
        for (auto [label, id, str] : {std::tuple{"Crayon", 41061u, 50303u}, std::tuple{"Marker", 41071u, 50304u}, std::tuple{"Oil", 41051u, 50305u},
                                      std::tuple{"Natural pencil", 41081u, 50306u}, std::tuple{"Watercolor", 41041u, 50307u}})
            menu->addAction(ribbon->bitmapIcon(id), T(str, label))->setEnabled(false);
    // Size drop-down gallery: one column of the 100 x 44 line images 40200 + px (40201..40206, 40208, 40210, 40216, 40224, 40230, 40240); the
    // entries follow the tool (pen 1/3/5/8, eraser 4/6/8/10, brush lengths). Disabled for tools without a size (oracle: greyed with Fill).
    QToolButton* sizeBtn = nullptr;
    rebuildSize = [&] {
        if (!sizeBtn) return;
        const Canvas::Tool t = canvas->tool();
        int px[4];
        for (int i = 0; i < 4; ++i) px[i] = t == Canvas::Tool::Eraser ? kEraser[i] : t == Canvas::Tool::ArtBrush ? ArtBrushes::length(curKind, i) : kWidths[i];
        std::vector<Ribbon::Item> items;
        for (int i = 0; i < 4; ++i)
            items.push_back({ribbon->bitmapIcon(40200 + px[i]), QString("%1px").arg(px[i]), [&, i] { sizeIdx = i; canvas->setPenWidth(kWidths[i]); if (current) current(); }});
        QMenu* old = sizeBtn->menu();
        sizeBtn->setMenu(ribbon->galleryMenu(items, 1, QSize(104, 48)));
        if (old) old->deleteLater();
        sizeBtn->setEnabled(t == Canvas::Tool::Eraser || t == Canvas::Tool::ArtBrush || t == Canvas::Tool::Shape || t == Canvas::Tool::Curve || t == Canvas::Tool::Polygon);
    };
    canvas->setPenWidth(kWidths[sizeIdx]);

    QAction* zoomIn = new QAction(T(22101, "Zoom in"), &win);
    zoomIn->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_PageUp));
    QObject::connect(zoomIn, &QAction::triggered, [&] { canvas->zoomIn(); });
    QAction* zoomOut = new QAction(T(22102, "Zoom out"), &win);
    zoomOut->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_PageDown));
    QObject::connect(zoomOut, &QAction::triggered, [&] { canvas->zoomOut(); });
    for (QAction* a : {saveAs, save, undo, redo, cut, copy, paste, selAll, del, crop, resize, invert, zoomIn, zoomOut}) win.addAction(a);
    win.addActions(file->actions());

    // ---- ribbon: application button + quick access toolbar ----
    ribbon->setApplicationMenu(file);
    for (auto [act, cmd, icon] : {std::tuple{save, 20004u, QStyle::SP_DialogSaveButton}, std::tuple{undo, 31001u, QStyle::SP_ArrowBack}, std::tuple{redo, 31002u, QStyle::SP_ArrowForward}}) {
        auto* b = new QToolButton;  // quick access toolbar: Save, Undo (31001), Redo (31002) with the exe's 16 px images
        b->setDefaultAction(act);
        const QIcon ic = ribbon->icon(cmd, false);
        b->setIcon(ic.isNull() ? app.style()->standardIcon(icon) : ic);
        b->setToolButtonStyle(Qt::ToolButtonIconOnly);
        b->setAutoRaise(true);
        topRow->addWidget(b);
    }
    topRow->addStretch();

    using B = Ribbon::Btn;
    const int home = ribbon->addTab(21000, "Home");
    const int viewTab = ribbon->addTab(22000, "View");
    textTab = ribbon->addTab(23001, "Text", true);
    {   // Home › Clipboard
        auto* g = ribbon->addGroup(home, 21100, "Clipboard", 105);  // group widths measured on the oracle (z100.png)
        auto* pasteMenu = new QMenu(&win);
        pasteMenu->addAction(ribbon->icon(21102, false), T(21102, "Paste"), [&] { paste->trigger(); });
        pasteMenu->addAction(ribbon->icon(21103, false), T(21103, "Paste from"))->setEnabled(false);  // not implemented
        B pb{21101, "Paste", [&] { paste->trigger(); }, true}; pb.menu = pasteMenu;
        ribbon->add(g, pb);
        auto* col = ribbon->addColumn(g);
        ribbon->add(col, B{21104, "Cut", [&] { cut->trigger(); }});
        ribbon->add(col, B{21105, "Copy", [&] { copy->trigger(); }});
    }
    {   // Home › Image
        auto* g = ribbon->addGroup(home, 21200, "Image", 122);
        B s{21201, "Select", [&] { select(21201, [&] { canvas->setTool(Canvas::Tool::Select); }); }, true}; s.menu = selectMenu; s.tool = true;
        ribbon->add(g, s);
        auto* col = ribbon->addColumn(g);
        ribbon->add(col, B{21211, "Crop", [&] { crop->trigger(); }});
        ribbon->add(col, B{21212, "Resize", [&] { resize->trigger(); }});
        B r{21213, "Rotate"}; r.menu = rotateMenu;
        ribbon->add(col, r);
    }
    {   // Home › Tools (two rows of three icons)
        auto* g = ribbon->addGroup(home, 21300, "Tools", 80);
        auto* col = ribbon->addColumn(g);
        col->addSpacing(4);
        auto* r1 = ribbon->addFramedRow(col); auto* r2 = ribbon->addFramedRow(col);
        col->addStretch();
        auto tool = [&](QBoxLayout* row, uint32_t cmd, const char* fb, std::function<void()> fn, bool text = false) {
            B b{cmd, fb, [&, cmd, fn, text] { select(cmd, fn, text); }}; b.iconOnly = true; b.tool = true; ribbon->add(row, b); };
        tool(r1, 21301, "Pencil", [&] { canvas->setTool(Canvas::Tool::Pencil); });
        tool(r1, 21302, "Fill with color", [&] { canvas->setTool(Canvas::Tool::Fill); });
        tool(r1, 21303, "Text", [&] { canvas->setTextTool(); }, true);
        tool(r2, 21304, "Eraser", [&] { canvas->setEraserTool(kEraser[sizeIdx]); });
        tool(r2, 21305, "Color picker", [&] { canvas->setPickerTool(); });
        tool(r2, 21306, "Magnifier", [&] { canvas->setMagnifierTool(); });
        (void)r1; (void)r2;
    }
    {   // Home › Brushes, Shapes, Size
        auto* g = ribbon->addGroup(home, 21400, "Brushes", 57);
        B b{21401, "Brushes", {}, true}; b.menu = brushMenu; b.tool = true; b.iconCmd = 21400;
        QToolButton* bb = ribbon->add(g, b);
        if (!ribbon->bitmapIcon(40304).isNull()) bb->setIcon(ribbon->bitmapIcon(40304));  // the selected brush's image (Brush at start)
        auto* sg = ribbon->addGroup(home, 21500, "Shapes", 226);
        ribbon->addGallery(sg, shapeItems, 6, 3, QSize(20, 20));
        auto* col = ribbon->addColumn(sg);
        B o{21502, "Outline"}; o.menu = outlineMenu;
        outlineBtn = ribbon->add(col, o);
        B f{21503, "Fill"}; f.menu = fillMenu;
        fillBtn = ribbon->add(col, f);
        col->addStretch();
        outlineBtn->setEnabled(false); fillBtn->setEnabled(false);
        auto* zg = ribbon->addGroup(home, 21600, "Size", 53);
        B z{21601, "Size", {}, true}; z.menu = new QMenu(&win);
        sizeBtn = ribbon->add(zg, z);
        rebuildSize();
    }
    {   // Home › Colors
        auto* g = ribbon->addGroup(home, 21700, "Colors", 357);
        for (int i = 0; i < 2; ++i) {
            B cb{uint32_t(21702 + i), i ? "Color 2" : "Color 1", [&, i] { selected = i; paintBoxes(); }, true};
            cb.checkable = true;
            colorBtn[i] = ribbon->add(g, cb);
            colorBtn[i]->setCheckable(true);
            QObject::disconnect(colorBtn[i], &QToolButton::toggled, nullptr, nullptr);
            QObject::connect(colorBtn[i], &QToolButton::clicked, [&, i] { selected = i; paintBoxes(); });
        }
        paintBoxes();
        g->addWidget(palette, 0, Qt::AlignTop);
        ribbon->add(g, B{21704, "Edit colors", [&] {
            const QColor c = QColorDialog::getColor(QColor::fromRgb(selected ? c2 : c1), &win);
            if (c.isValid()) { (selected ? c2 : c1) = c.rgb(); canvas->setColors(c1, c2); paintBoxes(); }
        }, true});
    }
    {   // View
        auto* zg = ribbon->addGroup(viewTab, 22100, "Zoom");
        ribbon->add(zg, B{22101, "Zoom in", [&] { zoomIn->trigger(); }, true});
        ribbon->add(zg, B{22102, "Zoom out", [&] { zoomOut->trigger(); }, true});
        ribbon->add(zg, B{22103, "100%", [&] { canvas->setZoom(1); }, true});
        auto* sg = ribbon->addGroup(viewTab, 22200, "Show or hide");
        auto* col = ribbon->addColumn(sg);
        ribbon->add(col, B{22201, "Rulers"})->setEnabled(false);      // not implemented (Unknown layout)
        ribbon->add(col, B{22202, "Gridlines"})->setEnabled(false);
        B sb{22203, "Status bar", [&] { win.statusBar()->setVisible(ribbon->button(22203)->isChecked()); }}; sb.checkable = true;
        ribbon->add(col, sb)->setChecked(true);
        auto* dg = ribbon->addGroup(viewTab, 22300, "Display");
        ribbon->add(dg, B{22303, "Thumbnail", {}, true})->setEnabled(false);
        B fs{22304, "Full screen", [&] { if (win.isFullScreen()) win.showNormal(); else win.showFullScreen(); }, true};
        ribbon->add(dg, fs);
    }
    {   // Text Tools › Text: font and background (oracle jobs/text1: defaults Calibri 11, Transparent)
        auto* fg = ribbon->addGroup(textTab, 23100, "Font", 150);  // oracle text1 widths
        auto* col = ribbon->addColumn(fg);
        auto* family = new QFontComboBox; family->setCurrentFont(QFont("Calibri"));
        auto* pts = new QComboBox; for (int s : {8, 9, 10, 11, 12, 14, 16, 18, 20, 22, 24, 26, 28, 36, 48, 72}) pts->addItem(QString::number(s));
        pts->setCurrentText("11");
        // oracle text1: family box 138 px, size box 44 px, then a framed strip of B / I / U / abc (drawn by the Windows font control, no exe icons)
        family->setFixedWidth(138); pts->setFixedWidth(44);
        auto* styleRow = new QHBoxLayout;
        styleRow->setSpacing(4);
        col->addSpacing(4); col->addWidget(family); col->addLayout(styleRow); col->addStretch();
        styleRow->addWidget(pts);
        auto* styleCol = new QVBoxLayout; styleCol->setContentsMargins(0, 0, 0, 0);
        styleRow->addLayout(styleCol);
        auto* frame = ribbon->addFramedRow(styleCol);
        QToolButton* sty[4];
        const char* names[4] = {"B", "I", "U", "abc"};
        for (int i = 0; i < 4; ++i) {
            B b{0, names[i]}; b.checkable = true; b.iconOnly = true; sty[i] = ribbon->add(frame, b);
            QFont f("Times New Roman", 10); f.setBold(i == 0); f.setItalic(i == 1); f.setUnderline(i == 2); f.setStrikeOut(i == 3);
            sty[i]->setFont(f); sty[i]->setText(names[i]);
        }
        styleRow->addStretch();
        auto* bg = ribbon->addGroup(textTab, 23200, "Background", 97);
        auto* bcol = ribbon->addColumn(bg);
        B op{23201, "Opaque"}; op.checkable = true; B tr{23202, "Transparent"}; tr.checkable = true;
        QToolButton* opaque = ribbon->add(bcol, op); QToolButton* transp = ribbon->add(bcol, tr);
        transp->setChecked(true);
        auto apply = [&, family, pts, sty, opaque] {
            QFont f = family->currentFont();
            f.setPointSize(pts->currentText().toInt()); f.setBold(sty[0]->isChecked()); f.setItalic(sty[1]->isChecked());
            f.setUnderline(sty[2]->isChecked()); f.setStrikeOut(sty[3]->isChecked());
            canvas->setTextOptions(f, opaque->isChecked());
        };
        QObject::connect(family, &QFontComboBox::currentFontChanged, apply);
        QObject::connect(pts, &QComboBox::currentTextChanged, apply);
        for (QToolButton* b : sty) QObject::connect(b, &QToolButton::toggled, apply);
        QObject::connect(opaque, &QToolButton::toggled, [&, transp, apply](bool on) { transp->setChecked(!on); apply(); });
        QObject::connect(transp, &QToolButton::toggled, [opaque](bool on) { opaque->setChecked(!on); });
        apply();
    }

    // ---- status bar: pointer, selection size, picture size, zoom ----
    auto* posLabel = new QLabel, *selLabel = new QLabel, *sizeLabel = new QLabel, *zoomLabel = new QLabel;
    for (QLabel* l : {posLabel, selLabel, sizeLabel}) { l->setMinimumWidth(110); win.statusBar()->addWidget(l); }
    win.statusBar()->addPermanentWidget(zoomLabel);
    auto status = [&] {
        for (auto [act, cmd] : {std::pair{cut, 21104u}, std::pair{copy, 21105u}, std::pair{crop, 21211u}}) {  // greyed without a selection (oracle z100)
            act->setEnabled(canvas->hasSelection());
            if (QToolButton* b = ribbon->button(cmd)) b->setEnabled(canvas->hasSelection());
        }
        sizeLabel->setText(QString("%1 × %2px").arg(doc.image().width()).arg(doc.image().height()));
        selLabel->setText(canvas->hasSelection() ? QString("%1 × %2px").arg(canvas->selection().width()).arg(canvas->selection().height()) : QString());
        const int z = canvas->zoom();
        zoomLabel->setText(z >= 1 ? QString("%1%").arg(100 * z) : QString("%1%").arg(100.0 / (1 << (1 - z)), 0, 'g'));
    };
    QObject::connect(canvas, &Canvas::viewChanged, status);
    QObject::connect(canvas, &Canvas::cursorMoved, [&](QPoint p) {
        posLabel->setText(p.x() < 0 ? QString() : QString("%1, %2px").arg(p.x()).arg(p.y()));
        status();
    });
    status();

    brushItems[0].fn();  // Paint starts with the Brush (oracle: Brushes highlighted on a fresh start, jobs/zoom1 up01)

    if (argc > 1) { QString err; if (doc.load(argv[1], &err)) refresh(); else fail(err); }
    win.resize(1100, 760);
    win.show();
    // Headless screenshot for docs/CI: MSPAINT_SHOT=out.png saves the window after it has painted, then exits.
    if (const QByteArray shot = qgetenv("MSPAINT_SHOT"); !shot.isEmpty())
        QTimer::singleShot(500, [&, shot] { win.grab().save(QString::fromLocal8Bit(shot)); app.quit(); });
    return app.exec();
}
