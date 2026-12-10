#pragma once
#include <QFont>
#include <QPlainTextEdit>
#include <QPointer>
#include <QWidget>
#include <QRgb>
#include "document.hpp"
#include "art_brush_assets.hpp"
#include "shapes.hpp"
#include "pe_resources.hpp"
#include <array>
#include <optional>
#include "raster.hpp"
#include <vector>

// Draws the document at an integer zoom with no smoothing, so 100% is pixel-exact.
class Canvas : public QWidget {
    Q_OBJECT
public:
    explicit Canvas(Document* doc, QWidget* parent = nullptr);
    int zoom() const { return zoom_; }
    void setZoom(int z);           // level, clamped to [kMinZoom, kMaxZoom]: -2/-1/0 = 12.5/25/50 %, 1..8 = 100..800 %
    void zoomIn() { setZoom(zoom_ + 1); }
    void zoomOut() { setZoom(zoom_ - 1); }
    enum class Tool { Pencil, Fill, Shape, ArtBrush, Select, FreeSelect, Picker, Polygon, Curve, Eraser, Magnifier, Text };
    void setTool(Tool t) { tool_ = t; }
    // Shape tool: press-drag-release outlines the box between the two points with color 1 (left) or color 2 (right).
    // shortcut: the shape commits on release; the original keeps it editable (move/resize handles) until another
    // tool is picked, which has not been probed yet. Outline is 1px, no fill (other sizes/fill modes Unknown).
    // Art brush tool (Marker, Crayon, Natural pencil): the whole stroke is re-rendered from the mouse path on every
    // move over the picture as it was at press, then composited in the stroke colour (left = colour 1, right =
    // colour 2). `brushes` must outlive the canvas. Returns false (tool unchanged) if the brush's strip cannot be
    // loaded. A click without movement: Brush (sizes 2-4) and Calligraphy leave a fixed stamp, the other brushes draw nothing (oracle jobs/brushes2).
    bool setArtBrush(ArtBrushes* brushes, ArtBrushes::Kind kind, int sizeIndex);
    void setPenWidth(int w) { penWidth_ = w; }
    // Shape Outline / Fill menus (oracle jobs/fill1): "Solid color" fill always uses Color 2, with or without outline.
    // Polygon tool (oracle jobs/curve1): drag the first edge, click each further vertex; a double click or a click on the first vertex
    // closes it, finishPolygon(false) (Enter) keeps it open. A rubber-band edge follows the mouse meanwhile.
    void setPolygonTool() { tool_ = Tool::Polygon; }
    void finishPolygon(bool close);
    // Curve tool (oracle jobs/curve1): drag a line, then up to two bends (press anywhere; the drag end is the control point:
    // the first bend sets c1 = c2, the second moves c2). A press after both bends starts a new line (ASSUMED; Unknown).
    // Eraser (oracle jobs/er1): a square of side 4/6/8/10 (the four Size entries) stamped, centred so that it covers
    // [p - side/2, p + side/2 - 1], at every pixel of the GDI line between mouse samples; paints Color 2.
    void setEraserTool(int side = 8) { tool_ = Tool::Eraser; eraserSide_ = side; }
    // Colour picker (oracle jobs/er1): one click picks the exact pixel into Color 1 (left) / Color 2 and the previous tool comes back.
    void setPickerTool() { if (tool_ != Tool::Picker) prevTool_ = tool_; tool_ = Tool::Picker; }
    void setCurveTool() { tool_ = Tool::Curve; }
    // Magnifier (oracle jobs/zoom2): each left click steps the zoom in one level, a drag does the same (no region zoom); right click
    // zooms out (ASSUMED, right button not injectable). Scroll position after a click is not modelled (Unknown).
    // Text tool (oracle jobs/text1): a drag picks the box (both corner pixels included: 200..520 -> 321 wide) and opens an in-place editor
    // over it (dashed frame, follows the zoom); a click outside the box or finishText() (tool change) calls commitText: Color 1 text from the box's top-left corner, wrapped and clipped to the box; "Opaque" first fills the box
    // with Color 2, "Transparent" (the default) leaves the picture; one undo step. Default font Calibri 11. Glyphs: the original draws
    // ClearType Calibri, which cannot be matched without the font (Unknown); Qt grayscale AA is used. Point sizes are taken at 96 dpi.
    // shortcut: the box cannot be moved or resized after the drag, and the editor's wrapping is Qt's; probe the original's handles if needed.
    void setTextTool() { tool_ = Tool::Text; }
    void setTextOptions(const QFont& f, bool opaque) { textFont_ = f; textOpaque_ = opaque; placeTextEditor(); }
    void finishText();  // commits the open text box, if any
    bool textEditing() const { return textEdit_; }
    void commitText(QRect box, const QString& text);
    // Mouse cursors (oracle jobs/cur1: GetCursorInfo of each tool compared with the exe's cursor groups, pixel-exact): Pencil 9273, Fill 9271,
    // Picker 9269, Magnifier 9275, Text 9293, Brush family 9265 (dotted cross), Airbrush 9285 (spray can), Select / shapes / Curve / Polygon 9267
    // (thin cross), inside a selection 9263 (move arrows), Eraser: no cursor (blank; the original draws its own square, here a 1 px outline,
    // shape Unknown). Resize-handle cursors (9283 vertical seen on the canvas/text-box bottom edge) are not used yet: no handles. The groups are
    // read from the user's own exe; without it Qt's stock cursors are used.
    void loadCursors(const PeFile& exe);
    void setMagnifierTool() { tool_ = Tool::Magnifier; }
    bool polygonActive() const { return !poly_.empty(); }
    void setShapeOutline(bool on) { outline_ = on; }
    void setShapeFill(bool solid) { fill_ = solid; }
    void setShape(shapes::Id id) { shape_ = id; tool_ = Tool::Shape; }
    Tool tool() const { return tool_; }
    void setColors(QRgb c1, QRgb c2) { color1_ = c1; color2_ = c2; placeTextEditor(); }
    // Rectangular selection (docs/PLAN.md "Phase 2"). Drag with the Select tool to choose a rectangle; dragging inside it
    // lifts the contents (the hole is filled with colour 2) and moves them; the move commits when anything else is done.
    // Behaviour is modelled on Paint's documented use; each point is to be confirmed against the oracle (see PLAN.md).
    // Transparent selection (Select menu): pixels of the floating piece equal to colour 2 are not drawn over the picture.
    void setTransparentSelection(bool on) { transparent_ = on; if (hasSel_ && lifted_) drawFloating(); }
    bool transparentSelection() const { return transparent_; }
    bool hasSelection() const { return hasSel_; }
    QRect selection() const { return sel_; }
    void selectAll();
    void selectRect(QRect r);               // clipped to the picture
    void deleteSelection();                 // fills the selection with colour 2
    QImage copySelection() const;           // contents (floating part if lifted); null without selection
    QImage cutSelection();
    void paste(const QImage& im);           // floating selection at the top-left of the picture, Select tool active
    void cropToSelection();
    void commitSelection();                 // drop the selection frame, keeping the floating pixels
    // Image menu: act on the selection if there is one, otherwise on the whole picture (with an undo snapshot).
    void flip(bool horizontal);
    void rotate(int degreesClockwise);      // 90, 180 or 270
    void invertColors();
    // Resize and Skew dialog: percentages (100 = unchanged) and skew angles in degrees. Applied to the selection if there is
    // one, else the picture; order resize -> horizontal skew -> vertical skew is an assumption (both together not probed).
    // Pixels are not exact for resizes (see image_ops.hpp); skews are.
    void resizeSkew(double percentX, double percentY, double skewH, double skewV);
    void documentChanged();        // call after the image size or content changed
    // Original zoom steps (oracle jobs/zoom1, Ctrl+PgUp/PgDn): 12.5, 25, 50, 100, 200, 300, ... 800 %, clamped at both ends.
    // Below 100 % the view is imgops::resize_to(image, floor(size/2^k)) (oracle zoom2: +-1 vs the original, same as Resize).
    static constexpr int kMaxZoom = 8, kMinZoom = -2;

signals:
    // Colour picker tool: left button picks into Color 1, right into Color 2 (pixel under the cursor, no averaging).
    void colorPicked(QRgb color, Qt::MouseButton button);
    void viewChanged();  // size or zoom changed (status bar)
    void textBox(QRect box);
    void cursorMoved(QPoint pixel);  // picture pixel under the pointer (status bar), (-1,-1) when it leaves  // Text tool drag finished (image pixels, clipped to the picture)

protected:
    void enterEvent(QEnterEvent*) override;
    void leaveEvent(QEvent*) override;
    void timerEvent(QTimerEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;

private:
    Document* doc_;
    int zoom_ = 1;
    enum Cur { CurCross, CurBrush, CurSpray, CurPencil, CurFill, CurPicker, CurMagnifier, CurText, CurMove, CurCount };
    std::array<std::optional<QCursor>, CurCount> cur_;
    QPoint hover_{-1, -1};
    void applyCursor(QPoint pixel);
    QFont textFont_{"Calibri", 11};
    bool textOpaque_ = false;
    QPointer<QPlainTextEdit> textEdit_;
    QRect textBox_;
    QPoint textDrag_;  // current corner while the box is dragged
    void placeTextEditor();
    QFont textPixelFont(double scale) const;
    QImage shrunk_; qint64 shrunkKey_ = 0;  // cached zoom-out view; rebuilt when the picture's cacheKey changes
    QPoint toPixel(QPointF viewPos) const;
    QSize viewSize() const;
    Tool tool_ = Tool::Pencil;
    bool drawing_ = false;
    QPoint last_;     // last image pixel while a stroke is in progress
    QRgb color1_ = qRgb(0, 0, 0), color2_ = qRgb(255, 255, 255);  // Paint's defaults: black / white
    QRgb color_ = 0;  // color of the stroke in progress
    shapes::Id shape_ = shapes::Id::Line;
    int penWidth_ = 1;
    std::vector<QPoint> poly_;  // committed vertices + a trailing rubber-band vertex while the Polygon tool is active
    bool polyDragging_ = false;
    int eraserSide_ = 8;
    Tool prevTool_ = Tool::Pencil;
    void stampEraser(QPoint a, QPoint b);
    int curveStage_ = 0;        // 0 idle, 1 line fixed, 2 first bend fixed, 3 finished
    QPoint curve_[4];           // p0, c1, c2, p3
    void previewCurve();
    void previewPolygon(bool closed);
    bool outline_ = true, fill_ = false;
    QImage base_;     // image as it was when the shape drag started, redrawn under every preview
    QPoint origin_;   // image pixel where the shape drag started
    void previewShape(QPoint to, bool shift = false);
    void previewArtStroke();
    void stampClick();           // single click with Brush / Calligraphy (src/art_click.hpp)
    int airTimer_ = 0;           // Airbrush: one puff every 16 ms at the cursor while the button is held (oracle jobs/brushes3, ~60 puffs/s)
    MsvcrtRand airRng_;          // one generator for the whole session, like the original
    QPoint airPos_;
    void airPuff();
    bool transparent_ = false;
    bool hasSel_ = false, lifted_ = false, moving_ = false, selecting_ = false;
    QRect sel_;
    QImage selMask_;  // free-form selection: Format_Mono-like 8-bit mask over sel_ (non-zero = selected); null for rectangles
    std::vector<QPoint> freePath_;  // free-form selection path in image pixels
    QImage selImg_;   // floating pixels once lifted/pasted
    QImage selBase_;  // picture without the floating pixels
    QPoint grab_;     // pixel offset inside the selection at the start of a move
    void buildFreeMask();
    void lift();      // takes the contents out of the picture (hole filled with colour 2)
    void drawFloating();
    ArtBrushes* brushes_ = nullptr;
    ArtBrushes::Kind artKind_ = ArtBrushes::Kind::Marker;
    int artSize_ = 0;
    std::vector<artbrush::Pt> path_;  // mouse path of the art stroke in progress (image pixels)
};
