#pragma once
#include <QBoxLayout>
#include <QButtonGroup>
#include <QIcon>
#include <QMenu>
#include <QTabBar>
#include <QToolButton>
#include <QWidget>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "pe_resources.hpp"
#include "ribbon_blob.hpp"

// Ribbon container drawn after the Windows 7 oracle (jobs/zoom2 z100.png): body gradient, group separators and captions, large buttons with
// the label and drop-down arrow under the icon, orange hover/checked states, in-ribbon and drop-down galleries. Labels, tooltips and icons
// come from the user's own mspaint.exe + en-US .mui at run time (command id = label string id; tooltip title/description and 96..192 dpi
// bitmap ids from the compiled ribbon, docs/PLAN.md U1); gallery images are bitmap resources addressed directly (bitmapIcon). Without the
// files the fallback texts passed by the caller are used and buttons have no icon. The theme bitmaps (uiribbon.dll, U3) are not used: the
// chrome is painted with colours measured from the oracle screenshot.
class Ribbon : public QWidget {
    Q_OBJECT
public:
    explicit Ribbon(const std::string& exePath, QWidget* parent = nullptr);
    bool hasAssets() const { return !labels_.empty(); }
    QString text(uint32_t cmd, const QString& fallback) const;  // '&' mnemonics removed
    QString tip(uint32_t cmd) const;                             // "title\ndescription", empty without assets
    QIcon icon(uint32_t cmd, bool large) const;
    QIcon bitmapIcon(uint32_t bitmapId) const;                   // a 32-bit bitmap resource of the exe; null without it

    struct Btn {
        uint32_t cmd = 0;
        QString fallback;
        std::function<void()> fn;      // clicked (for checkable buttons: toggled, argument ignored)
        bool large = false, iconOnly = false, checkable = false;
        bool tool = false;             // member of the exclusive tool group (also keeps one tool highlighted)
        QMenu* menu = nullptr;         // drop-down; with a menu the click itself only opens it
        uint32_t iconCmd = 0;          // take the icon from another command (the Brushes gallery has none of its own; its group 21400 does)
    };
    struct Item { QIcon icon; QString tip; std::function<void()> fn; };
    int addTab(uint32_t cmd, const QString& fallback, bool contextual = false);  // returns the tab index
    QHBoxLayout* addGroup(int tab, uint32_t cmd, const QString& fallback, int width = 0);  // content row; width = oracle group width (px)
    QVBoxLayout* addColumn(QHBoxLayout* group);
    QHBoxLayout* addFramedRow(QVBoxLayout* column);              // a bordered strip of icon buttons (Tools group)
    QToolButton* add(QBoxLayout* into, const Btn& b);
    // In-ribbon gallery: `rows` visible rows of `columns` cells, scroll up/down and a "more" button that drops the whole grid down.
    QWidget* addGallery(QBoxLayout* into, std::vector<Item> items, int columns, int rows, QSize cell);
    // Drop-down gallery for a button's menu (Brushes 4 x 3, Size 1 column).
    QMenu* galleryMenu(std::vector<Item> items, int columns, QSize cell);
    void setApplicationMenu(QMenu* menu);
    void clearTool() { tools_->setExclusive(false); for (QAbstractButton* b : tools_->buttons()) b->setChecked(false); tools_->setExclusive(true); }
    QTabBar* tabs() { return bar_; }
    void showContextual(int tab, bool on);                                       // shows/hides a contextual tab, selecting it when shown
    QToolButton* button(uint32_t cmd) const { auto i = buttons_.find(cmd); return i == buttons_.end() ? nullptr : i->second; }

private:
    QTabBar* bar_;
    QHBoxLayout* tabRow_ = nullptr;
    QWidget* body_ = nullptr;
    std::vector<QWidget*> pages_;
    QButtonGroup* tools_;
    std::map<uint32_t, QToolButton*> buttons_;
    PeFile exe_;
    std::map<uint32_t, QString> labels_;
    std::map<uint32_t, RibbonCommand> cmds_;
    std::map<uint32_t, QImage> bmpCache_;
    QImage bitmap(uint32_t id) const;
};
