// ======================= whiteboard_module.h =======================
// Instant screen whiteboard: draw over any application (or freeze the screen, or use a
// blank board), with pen / highlighter / eraser / shapes / text / laser, undo-redo,
// pages, temporary ink and PNG / PDF export.
//
// The drawing overlay is part of the screen, so annotations ARE captured in recordings.
// The floating toolbar is excluded from capture so it never appears in the video.
#ifndef WHITEBOARD_MODULE_H
#define WHITEBOARD_MODULE_H

#include "../core/studio_core.h"

#include <QColor>
#include <QElapsedTimer>
#include <QImage>
#include <QPointer>
#include <QTimer>
#include <QVector>
#include <QWidget>

class QScreen;
class QToolButton;
class QSlider;
class QLabel;
class QButtonGroup;

namespace WB {

enum class Tool { Pen, Highlighter, Eraser, Line, Arrow, Rect, Ellipse, Text, Laser, Interact };
enum class Background { Transparent, Frozen, White, Black, Green };

struct Stroke
{
    Tool    tool = Tool::Pen;
    QColor  color = QColor("#FF3B30");
    qreal   width = 4.0;
    qreal   opacity = 1.0;
    QVector<QPointF> points;
    QString text;
    qint64  born = 0;                 // ms, for temporary ink
    QRectF  bounds() const;
};

struct Page
{
    QVector<Stroke> strokes;
    QVector<QVector<Stroke>> undo, redo;
    QImage frozen;
    Background bg = Background::Transparent;
};

void drawStroke(QPainter &p, const Stroke &s, qreal alphaMul = 1.0);

} // namespace WB

class BoardOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit BoardOverlay(QWidget *parent = nullptr);

    // ---- state used by the toolbar ----
    void setTool(WB::Tool t);
    WB::Tool tool() const { return m_tool; }
    void setColor(const QColor &c)  { m_color = c; }
    QColor color() const            { return m_color; }
    void setWidth(int w)            { m_width = w; }
    void setOpacity(int percent)    { m_opacity = percent / 100.0; }
    void setTemporary(bool on);

    void undo();
    void redo();
    void clearPage();
    void newPage();
    void gotoPage(int index);
    int  pageCount() const   { return m_pages.size(); }
    int  pageIndex() const   { return m_page; }

    void setBackground(WB::Background bg);        // Frozen grabs the screen first
    WB::Background background() const { return m_pages[m_page].bg; }

    bool saveCurrentPng(const QString &path);
    bool saveAllPdf(const QString &path);

    void openOnScreenAt(const QPoint &globalPos);
    void closeBoard();

signals:
    void stateChanged();              // pages / background / tool changed

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    WB::Page &page() { return m_pages[m_page]; }
    void pushUndo();
    void eraseAt(const QPointF &pos);
    QImage renderPage(int index, bool withBackground);
    void applyInteractFlag();

    QVector<WB::Page> m_pages;
    int  m_page = 0;
    WB::Tool m_tool = WB::Tool::Pen;
    QColor   m_color = QColor("#FF3B30");
    int      m_width = 5;
    qreal    m_opacity = 1.0;
    bool     m_temporary = false;
    bool     m_drawing = false;
    WB::Stroke m_current;
    QPointF  m_laser;
    QVector<QPair<QPointF, qint64>> m_laserTrail;
    bool     m_laserActive = false;
    QTimer   m_timer;
    QElapsedTimer m_clock;
    QScreen *m_screen = nullptr;
};

class BoardToolbar : public QWidget
{
    Q_OBJECT
public:
    explicit BoardToolbar(BoardOverlay *overlay, QWidget *parent = nullptr);
    void refresh();                   // sync page label / buttons with the overlay

protected:
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void showEvent(QShowEvent *e) override;
    void paintEvent(QPaintEvent *) override;

private:
    QToolButton *makeButton(const QIcon &icon, const QString &tip, bool checkable = false);

    BoardOverlay *m_overlay = nullptr;
    QButtonGroup *m_tools = nullptr;
    QLabel *m_pageLabel = nullptr;
    QPoint m_dragStart, m_winStart;
};

class WhiteboardModule : public IStudioModule
{
    Q_OBJECT
public:
    QString id() const override      { return "whiteboard"; }
    QString title() const override   { return "Instant Whiteboard"; }
    QString tagline() const override { return "Press a hotkey and draw over any application - without stopping the recording."; }
    QString section() const override { return "Present"; }
    QColor  accent() const override  { return QColor("#FF9F0A"); }
    QString iconPath() const override { return ":/res/anim/whiteboard.svg"; }
    QList<LayerAnim> animation() const override;
    QWidget *createWindow() override;
    void start() override;

    void toggleBoard();

private:
    void ensureBoard();
    void registerHotkeys();

    BoardOverlay *m_overlay = nullptr;
    BoardToolbar *m_toolbar = nullptr;
    int m_hkToggle = -1, m_hkInteract = -1, m_hkClear = -1;
};

#endif // WHITEBOARD_MODULE_H
