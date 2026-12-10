#include "ribbon.hpp"
#include <QApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QStackedLayout>
#include <QWidgetAction>
#include <cstring>
#include <filesystem>

// Colours measured on the oracle screenshot (oracle/jobs/zoom2/result/z100.png, Windows 7 Basic theme, 96 dpi).
namespace {
const QColor kTabStrip(223, 233, 245), kBodyTop(247, 251, 255), kBodyBottom(220, 230, 244), kBodyHighlight(229, 240, 251), kBodyBorder(159, 174, 194),
    kTopBorder(186, 201, 219), kSeparatorTop(175, 192, 213), kSeparatorBottom(165, 183, 208), kCaption(115, 131, 153), kFrame(176, 190, 210),
    kCheckedBorder(194, 155, 41), kCheckedTop(254, 219, 158), kCheckedBottom(255, 205, 111), kHotBorder(219, 206, 153), kHotTop(255, 251, 232),
    kHotBottom(255, 231, 162), kText(21, 66, 139);
constexpr int kBodyHeight = 92;  // y 133..224 inclusive of the bottom border
constexpr int kCaptionHeight = 16;

QString strip(QString s) { return s.remove('&'); }

void paintState(QPainter& p, QRectF r, bool checked, bool hot) {
    if (!checked && !hot) return;
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, checked ? kCheckedTop : kHotTop);
    g.setColorAt(1, checked ? kCheckedBottom : kHotBottom);
    p.setPen(checked ? kCheckedBorder : kHotBorder);
    p.setBrush(g);
    p.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), 2, 2);
}

void arrow(QPainter& p, QPointF c, QColor col) {  // the small drop-down triangle (5 x 3 px)
    QPainterPath t;
    t.moveTo(c.x() - 2.5, c.y() - 1.5); t.lineTo(c.x() + 2.5, c.y() - 1.5); t.lineTo(c.x(), c.y() + 1.5); t.closeSubpath();
    p.fillPath(t, col);
}

// Large: icon centred at the top, label (one or two lines) below, drop-down arrow under the label. Small: icon, label, arrow in a row.
class RButton : public QToolButton {
public:
    bool large = false, split = false;  // split: the icon part runs the command, the label/arrow part opens the menu (Paste, Select)
    using QToolButton::QToolButton;
    QSize sizeHint() const override {
        const QFontMetrics fm(font());
        if (large) {
            const QStringList l = lines();
            int w = 32;
            for (const QString& s : l) w = std::max(w, fm.horizontalAdvance(s));
            return {w + 8, 66};
        }
        if (toolButtonStyle() == Qt::ToolButtonIconOnly) return {22, 22};
        return {4 + (icon().isNull() ? 0 : 20) + fm.horizontalAdvance(text()) + (menu() ? 12 : 4), 22};
    }
protected:
    QStringList lines() const {  // labels with a space break into two lines when they are wider than an icon (oracle: "Color / 1", "Edit / colors")
        const QString t = text();
        const int sp = t.lastIndexOf(' ');
        if (sp > 0) return {t.left(sp), t.mid(sp + 1)};
        return {t};
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool hot = underMouse() && isEnabled();
        paintState(p, rect(), isChecked() || isDown(), hot);
        const QIcon::Mode mode = isEnabled() ? QIcon::Normal : QIcon::Disabled;
        const QColor fg = isEnabled() ? kText : QColor(141, 141, 141);
        p.setPen(fg);
        if (large) {
            if (!icon().isNull()) p.drawPixmap((width() - 32) / 2, 3, icon().pixmap(32, 32, mode));
            const QStringList l = lines();
            int y = 38;
            for (const QString& s : l) { p.drawText(QRect(0, y, width(), 14), Qt::AlignHCenter | Qt::AlignTop, s); y += 13; }
            if (menu()) arrow(p, QPointF(width() / 2.0, y + 5), fg);
            return;
        }
        int x = 3;
        if (!icon().isNull()) {
            const int s = toolButtonStyle() == Qt::ToolButtonIconOnly ? (width() - 16) / 2 : x;
            p.drawPixmap(s, (height() - 16) / 2, icon().pixmap(16, 16, mode));
            x += 20;
        }
        if (toolButtonStyle() != Qt::ToolButtonIconOnly) {
            p.drawText(QRect(x, 0, width() - x, height()), Qt::AlignVCenter | Qt::AlignLeft, text());
            if (menu()) arrow(p, QPointF(x + QFontMetrics(font()).horizontalAdvance(text()) + 6, height() / 2.0), fg);
        }
    }
    void mousePressEvent(QMouseEvent* e) override {
        if (split && menu() && e->position().y() >= 37) { showMenu(); return; }
        QToolButton::mousePressEvent(e);
    }
    void enterEvent(QEnterEvent* e) override { update(); QToolButton::enterEvent(e); }
    void leaveEvent(QEvent* e) override { update(); QToolButton::leaveEvent(e); }
};

class Body : public QWidget {  // ribbon body: vertical gradient, highlight row and bottom border
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        QLinearGradient g(0, 0, 0, 67);
        g.setColorAt(0, kBodyTop); g.setColorAt(1, kBodyBottom);
        p.fillRect(rect(), g);
        p.fillRect(0, 0, width(), 1, kTopBorder);
        p.fillRect(0, height() - 3, width(), 1, kBodyHighlight);
        p.fillRect(0, height() - 2, width(), 2, kBodyBorder);
    }
};

class Group : public QWidget {  // caption at the bottom, 1 px separator on the right that fades out at both ends
public:
    QString caption;
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setPen(kCaption);
        p.drawText(QRect(0, height() - kCaptionHeight - 2, width() - 1, kCaptionHeight), Qt::AlignCenter, caption);
        QLinearGradient g(0, 4, 0, height() - 4);
        g.setColorAt(0, QColor(kSeparatorTop.red(), kSeparatorTop.green(), kSeparatorTop.blue(), 0));
        g.setColorAt(0.1, kSeparatorTop); g.setColorAt(0.9, kSeparatorBottom);
        g.setColorAt(1, QColor(kSeparatorBottom.red(), kSeparatorBottom.green(), kSeparatorBottom.blue(), 0));
        p.fillRect(width() - 1, 4, 1, height() - 8, g);
    }
};

class Framed : public QWidget {  // bordered strip of icon buttons (Tools group)
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(kFrame);
        p.setBrush(QColor(255, 255, 255, 90));
        p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 2, 2);
    }
};

// Grid of image cells; `first` is the first visible row (in-ribbon scrolling), rows = visible rows (0 = all).
class Grid : public QWidget {
public:
    std::vector<Ribbon::Item> items;
    int columns = 1, rows = 0, first = 0, hot = -1, selected = -1;
    QSize cell{20, 20};
    std::function<void()> afterClick;
    int totalRows() const { return (int(items.size()) + columns - 1) / columns; }
    QSize sizeHint() const override { return {columns * cell.width() + 2, (rows ? rows : totalRows()) * cell.height() + 2}; }
    QSize minimumSizeHint() const override { return sizeHint(); }
    int at(QPoint pt) const {
        const int c = (pt.x() - 1) / cell.width(), r = (pt.y() - 1) / cell.height() + first;
        const int i = r * columns + c;
        return c >= 0 && c < columns && pt.x() >= 1 && pt.y() >= 1 && i < int(items.size()) ? i : -1;
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(kFrame);
        p.setBrush(Qt::white);
        p.drawRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));
        const int nrows = rows ? rows : totalRows();
        for (int r = 0; r < nrows; ++r)
            for (int c = 0; c < columns; ++c) {
                const int i = (r + first) * columns + c;
                if (i >= int(items.size())) break;
                const QRect cr(1 + c * cell.width(), 1 + r * cell.height(), cell.width(), cell.height());
                paintState(p, cr.adjusted(1, 1, -1, -1), i == selected, i == hot);
                const QIcon& ic = items[i].icon;
                if (ic.isNull()) { p.setPen(kText); p.drawText(cr, Qt::AlignCenter, items[i].tip); continue; }
                const QSize s = ic.availableSizes().isEmpty() ? cell - QSize(4, 4) : ic.availableSizes().first();
                p.drawPixmap(cr.x() + (cell.width() - s.width()) / 2, cr.y() + (cell.height() - s.height()) / 2, ic.pixmap(s));
            }
    }
    void mouseMoveEvent(QMouseEvent* e) override { const int h = at(e->position().toPoint()); if (h != hot) { hot = h; setToolTip(h >= 0 ? items[h].tip : QString()); update(); } }
    void leaveEvent(QEvent*) override { hot = -1; update(); }
    void mouseReleaseEvent(QMouseEvent* e) override {
        const int i = at(e->position().toPoint());
        if (i < 0) return;
        selected = i;
        update();
        if (items[i].fn) items[i].fn();
        if (afterClick) afterClick();
    }
public:
    explicit Grid(QWidget* parent = nullptr) : QWidget(parent) { setMouseTracking(true); }
};

class ScrollButton : public QToolButton {  // the gallery's up / down / more column (14 px wide)
public:
    int kind = 0;  // 0 up, 1 down, 2 more
    using QToolButton::QToolButton;
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(kFrame);
        QLinearGradient g(0, 0, 0, height());
        g.setColorAt(0, underMouse() ? kHotTop : QColor(250, 252, 255)); g.setColorAt(1, underMouse() ? kHotBottom : QColor(221, 231, 244));
        p.setBrush(g);
        p.drawRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));
        const QColor fg = isEnabled() ? QColor(80, 90, 110) : QColor(170, 175, 185);
        const QPointF c(width() / 2.0, height() / 2.0);
        if (kind == 1 || kind == 2) arrow(p, c + QPointF(0, kind == 2 ? 2 : 0), fg);
        if (kind == 2) p.fillRect(QRectF(c.x() - 2.5, c.y() - 3, 5, 1), fg);
        if (kind == 0) { QPainterPath t; t.moveTo(c.x() - 2.5, c.y() + 1.5); t.lineTo(c.x() + 2.5, c.y() + 1.5); t.lineTo(c.x(), c.y() - 1.5); t.closeSubpath(); p.fillPath(t, fg); }
    }
};

class AppButton : public QToolButton {  // blue application-menu button left of the tabs (oracle: 55 x 22, white page + arrow)
public:
    using QToolButton::QToolButton;
    QSize sizeHint() const override { return {56, 23}; }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QLinearGradient g(0, 0, 0, height());
        g.setColorAt(0, underMouse() ? QColor(92, 146, 219) : QColor(72, 134, 195)); g.setColorAt(0.45, QColor(26, 65, 136)); g.setColorAt(1, QColor(64, 154, 207));
        QPainterPath path;
        path.addRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, 4), 3, 3);
        p.fillPath(path, g);
        p.setPen(QColor(22, 54, 110)); p.drawPath(path);
        const QRectF page(17, 6, 11, 11);
        p.fillRect(page, Qt::white);
        p.setPen(QColor(26, 65, 136));
        for (int i = 0; i < 3; ++i) p.drawLine(QPointF(page.left() + 3, page.top() + 3.5 + 2 * i), QPointF(page.right() - 2, page.top() + 3.5 + 2 * i));
        arrow(p, QPointF(36, 12), Qt::white);
    }
};

class HelpButton : public QToolButton {  // round blue "?" at the right end of the tab row
public:
    using QToolButton::QToolButton;
    QSize sizeHint() const override { return {20, 20}; }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QRadialGradient g(QPointF(8, 7), 10);
        g.setColorAt(0, QColor(120, 180, 240)); g.setColorAt(1, QColor(20, 90, 180));
        p.setBrush(g); p.setPen(QColor(10, 60, 140));
        p.drawEllipse(QRectF(2.5, 2.5, 15, 15));
        p.setPen(Qt::white);
        QFont f = font(); f.setBold(true); p.setFont(f);
        p.drawText(QRectF(2.5, 2.5, 15, 15), Qt::AlignCenter, "?");
    }
};
}  // namespace

Ribbon::Ribbon(const std::string& exePath, QWidget* parent) : QWidget(parent), bar_(new QTabBar), tools_(new QButtonGroup(this)) {
    tools_->setExclusive(true);
    try {
        exe_ = PeFile::load(exePath);
        const std::filesystem::path p(exePath);
        const PeFile mui = PeFile::load((p.parent_path() / "en-US" / (p.filename().string() + ".mui")).string());
        for (const auto& [id, s] : mui.strings()) labels_[id] = QString::fromStdU16String(s);
        for (const Resource& r : exe_.resources)
            if (r.type.name == "UIFILE") {
                for (const RibbonCommand& c : RibbonBlob::parse(exe_.bytes.data() + r.offset, r.size).commands) cmds_[c.id] = c;
                break;
            }
    } catch (const std::exception&) { labels_.clear(); cmds_.clear(); }  // no assets: fallbacks only
    QFont f("Segoe UI", 9);  // the original's UI font; any sans fallback when it is not installed
    setFont(f);
    setAutoFillBackground(true);
    QPalette pal = palette();
    pal.setColor(QPalette::Window, kTabStrip);
    setPalette(pal);
    bar_->setDrawBase(false);
    bar_->setExpanding(false);
    bar_->setUsesScrollButtons(false);  // the bar is always sized to its tabs (contextual Text tab included)
    bar_->setStyleSheet("QTabBar::tab { padding: 3px 17px 4px 17px; margin-left: 2px; color: #15428b; background: transparent; border: 1px solid transparent; }"
                        "QTabBar::tab:hover { border-color: #b9cbe3; border-bottom: none; border-top-left-radius: 3px; border-top-right-radius: 3px; }"
                        "QTabBar::tab:selected { background: qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 #ffffff, stop:1 #f7fbff); border: 1px solid #bacde5;"
                        " border-bottom: none; border-top-left-radius: 3px; border-top-right-radius: 3px; }");
    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);
    tabRow_ = new QHBoxLayout;
    tabRow_->setContentsMargins(0, 2, 4, 0);
    tabRow_->setSpacing(0);
    tabRow_->addWidget(bar_, 0, Qt::AlignBottom);
    tabRow_->addStretch();
    auto* help = new HelpButton;
    help->setToolTip("Help");
    tabRow_->addWidget(help, 0, Qt::AlignVCenter);
    lay->addLayout(tabRow_);
    body_ = new Body;
    body_->setFixedHeight(kBodyHeight);
    new QStackedLayout(body_);
    lay->addWidget(body_);
    connect(bar_, &QTabBar::currentChanged, this, [this](int i) { if (i >= 0 && i < int(pages_.size())) static_cast<QStackedLayout*>(body_->layout())->setCurrentIndex(i); });
}

void Ribbon::setApplicationMenu(QMenu* menu) {
    auto* b = new AppButton;
    b->setMenu(menu);
    b->setPopupMode(QToolButton::InstantPopup);
    b->setToolTip(text(20000, "Paint"));
    tabRow_->insertWidget(0, b, 0, Qt::AlignBottom);
}

QString Ribbon::text(uint32_t cmd, const QString& fallback) const {
    auto i = labels_.find(cmd);
    return i == labels_.end() ? fallback : strip(i->second);
}

QString Ribbon::tip(uint32_t cmd) const {
    auto c = cmds_.find(cmd);
    if (c == cmds_.end()) return {};
    QString title, desc;
    for (const RibbonProp& p : c->second.props) {
        auto s = labels_.find(p.value);
        if (s == labels_.end()) continue;
        if (p.tag == 8) title = s->second; else if (p.tag == 9) desc = s->second;
    }
    return desc.isEmpty() ? title : title + "\n" + desc;
}

QImage Ribbon::bitmap(uint32_t id) const {
    auto hit = bmpCache_.find(id);
    if (hit != bmpCache_.end()) return hit->second;
    QImage im;
    for (const Resource& r : exe_.resources) {
        if (!r.type.name.empty() || r.type.id != RT_BITMAP || !r.name.name.empty() || r.name.id != id || r.size < 40) continue;
        const uint8_t* d = &exe_.bytes[r.offset];
        int32_t w, h; uint16_t bpp; std::memcpy(&w, d + 4, 4); std::memcpy(&h, d + 8, 4); std::memcpy(&bpp, d + 14, 2);
        if (bpp != 32 || w <= 0 || h == 0 || size_t(w) * std::abs(h) * 4 + 40 > r.size) break;  // ribbon images are 32-bit BGRA
        im = QImage(w, std::abs(h), QImage::Format_ARGB32);
        for (int y = 0; y < im.height(); ++y) std::memcpy(im.scanLine(y), d + 40 + size_t(h > 0 ? im.height() - 1 - y : y) * w * 4, size_t(w) * 4);
        break;
    }
    const_cast<Ribbon*>(this)->bmpCache_[id] = im;
    return im;
}

QIcon Ribbon::bitmapIcon(uint32_t id) const {
    const QImage im = bitmap(id);
    return im.isNull() ? QIcon() : QIcon(QPixmap::fromImage(im));
}

QIcon Ribbon::icon(uint32_t cmd, bool large) const {
    auto c = cmds_.find(cmd);
    if (c == cmds_.end()) return {};
    const int want = qApp->primaryScreen() ? int(qApp->primaryScreen()->logicalDotsPerInch()) : 96;
    uint32_t best = 0; int bestDpi = 0;
    for (const RibbonProp& p : c->second.props) {
        if (p.tag != (large ? 6 : 5)) continue;
        if (!best || (std::abs(int(p.dpi) - want) < std::abs(bestDpi - want))) { best = p.value; bestDpi = p.dpi; }
    }
    if (!best && large) return icon(cmd, false);  // commands without a large image
    return best ? bitmapIcon(best) : QIcon();
}

int Ribbon::addTab(uint32_t cmd, const QString& fallback, bool contextual) {
    auto* page = new QWidget;
    auto* row = new QHBoxLayout(page);
    row->setContentsMargins(3, 2, 3, 0);
    row->setSpacing(0);
    row->addStretch();
    pages_.push_back(page);
    static_cast<QStackedLayout*>(body_->layout())->addWidget(page);
    const int i = bar_->addTab(text(cmd, fallback));
    if (contextual) bar_->setTabVisible(i, false);
    bar_->setFixedWidth(bar_->sizeHint().width());
    return i;
}

QHBoxLayout* Ribbon::addGroup(int tab, uint32_t cmd, const QString& fallback, int width) {
    auto* g = new Group;
    g->caption = text(cmd, fallback);
    if (width) g->setFixedWidth(width);
    auto* v = new QVBoxLayout(g);
    v->setContentsMargins(3, 1, 4, kCaptionHeight + 1);
    v->setSpacing(0);
    auto* content = new QHBoxLayout;
    content->setSpacing(2);
    v->addLayout(content, 1);
    auto* row = static_cast<QHBoxLayout*>(pages_[tab]->layout());
    row->insertWidget(row->count() - 1, g);
    return content;
}

QVBoxLayout* Ribbon::addColumn(QHBoxLayout* group) {
    auto* col = new QVBoxLayout;
    col->setSpacing(0);
    group->addLayout(col);
    return col;
}

QHBoxLayout* Ribbon::addFramedRow(QVBoxLayout* column) {
    auto* f = new Framed;
    auto* row = new QHBoxLayout(f);
    row->setContentsMargins(1, 1, 1, 1);
    row->setSpacing(0);
    column->addWidget(f, 0, Qt::AlignLeft);
    column->addSpacing(2);
    return row;
}

QToolButton* Ribbon::add(QBoxLayout* into, const Btn& b) {
    auto* t = new RButton;
    t->large = b.large;
    const QString label = text(b.cmd, b.fallback), tp = tip(b.cmd);
    t->setText(label);
    t->setToolTip(tp.isEmpty() ? label : tp);
    t->setIcon(icon(b.iconCmd ? b.iconCmd : b.cmd, b.large));
    t->setToolButtonStyle(b.iconOnly && !t->icon().isNull() ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
    t->setCheckable(b.checkable || b.tool);
    if (b.menu) { t->setMenu(b.menu); t->setPopupMode(b.fn && b.large ? QToolButton::DelayedPopup : QToolButton::InstantPopup); t->split = b.fn && b.large; }
    if (b.tool) tools_->addButton(t);
    if (b.fn) {
        if (t->isCheckable() && !b.tool) connect(t, &QToolButton::toggled, this, [fn = b.fn](bool) { fn(); });
        else if (!b.menu || t->split) connect(t, &QToolButton::clicked, this, [fn = b.fn] { fn(); });
    }
    if (b.cmd) buttons_[b.cmd] = t;
    t->setFixedSize(t->sizeHint());
    into->addWidget(t, 0, b.large ? Qt::AlignTop : Qt::AlignLeft);
    return t;
}

QWidget* Ribbon::addGallery(QBoxLayout* into, std::vector<Item> items, int columns, int rows, QSize cell) {
    auto* box = new QWidget;
    auto* h = new QHBoxLayout(box);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(0);
    auto* grid = new Grid;
    grid->items = items; grid->columns = columns; grid->rows = rows; grid->cell = cell;
    grid->setFixedSize(grid->sizeHint());
    h->addWidget(grid);
    auto* col = new QVBoxLayout;
    col->setSpacing(0);
    h->addLayout(col);
    ScrollButton* sb[3];
    for (int k = 0; k < 3; ++k) { sb[k] = new ScrollButton; sb[k]->kind = k; sb[k]->setFixedSize(14, grid->height() / 3 + (k == 2 ? grid->height() % 3 : 0)); col->addWidget(sb[k]); }
    auto sync = [grid, sb] { sb[0]->setEnabled(grid->first > 0); sb[1]->setEnabled(grid->first + grid->rows < grid->totalRows()); grid->update(); };
    connect(sb[0], &QToolButton::clicked, this, [grid, sync] { grid->first = std::max(0, grid->first - 1); sync(); });
    connect(sb[1], &QToolButton::clicked, this, [grid, sync] { grid->first = std::min(grid->totalRows() - grid->rows, grid->first + 1); sync(); });
    QMenu* more = galleryMenu(items, columns, cell);
    connect(sb[2], &QToolButton::clicked, this, [sb, more] { more->popup(sb[2]->mapToGlobal(QPoint(sb[2]->width() - more->sizeHint().width(), sb[2]->height()))); });
    sync();
    into->addWidget(box, 0, Qt::AlignTop);
    return box;
}

QMenu* Ribbon::galleryMenu(std::vector<Item> items, int columns, QSize cell) {
    auto* menu = new QMenu(this);
    auto* grid = new Grid;
    grid->items = std::move(items); grid->columns = columns; grid->cell = cell;
    grid->setFixedSize(grid->sizeHint());
    grid->afterClick = [menu] { menu->close(); };
    auto* wa = new QWidgetAction(menu);
    wa->setDefaultWidget(grid);
    menu->addAction(wa);
    return menu;
}

void Ribbon::showContextual(int tab, bool on) {
    bar_->setTabVisible(tab, on);
    bar_->setFixedWidth(bar_->sizeHint().width());  // the bar does not resize itself when a tab is shown or hidden
    if (on) bar_->setCurrentIndex(tab); else if (bar_->currentIndex() == tab) bar_->setCurrentIndex(0);
}
