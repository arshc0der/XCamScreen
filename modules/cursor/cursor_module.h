// ======================= cursor_module.h =======================
// Cursor Studio: replaces the simple cursor / click effect with themed SVG cursors,
// click animations, trails, spotlight and magnifier - drawn into every recorded frame.
// Also records cursor positions and clicks as metadata (<video>.cursor.json) which the
// Smart Zoom editor and the Documentation generator use.
#ifndef CURSOR_MODULE_H
#define CURSOR_MODULE_H

#include "../core/studio_core.h"
#include "../../screen_grab.h"

#include <QColor>
#include <QJsonArray>
#include <QList>
#include <QPointF>
#include <QSvgRenderer>
#include <QVector>

struct CursorSettings
{
    bool    enabled = false;               // false = keep the simple built-in cursor
    int     theme = 0;                     // index into CursorRenderer::themeNames()
    QString customSvg;                     // imported SVG (overrides theme)
    double  size = 1.0;
    bool    showCursor = true;

    int     clickStyle = 1;                // 0 none, 1 ripple, 2 pulse, 3 burst, 4 double ring
    QColor  leftColor  = QColor("#FF3B30");
    QColor  rightColor = QColor("#0A84FF");
    int     clickRadius = 60;
    int     clickMs = 520;

    bool    trail = false;
    int     trailMs = 420;
    QColor  trailColor = QColor("#4A90E2");

    bool    spotlight = false;
    int     spotRadius = 170;
    int     spotDim = 55;                  // percent

    bool    magnify = false;
    double  magZoom = 2.0;
    int     magRadius = 110;

    int     smooth = 0;                    // 0..95 (% of smoothing)
    bool    halo = false;
    bool    recordMetadata = true;

    static CursorSettings load();
    void save() const;
};

// Draws the cursor and its effects into a frame.
class CursorRenderer : public IFrameStage
{
public:
    static QStringList themeNames();
    static QString themePath(int index);
    static QPointF themeHotspot(int index);          // tip of the cursor, 0..1 of the SVG

    void setSettings(const CursorSettings &s);
    const CursorSettings &settings() const { return m_s; }
    void process(QImage &img, const FrameContext &ctx) override;

private:
    struct Click { QPointF pos; qint64 start; int button; };

    void drawClick(QPainter &p, const Click &c, qint64 now, double scale);

    CursorSettings m_s;
    QSvgRenderer   m_svg;
    QPointF        m_hotspot = QPointF(0.19, 0.09);
    QPointF        m_pos;
    bool           m_haveFirst = false;
    QList<Click>   m_clicks;
    QVector<QPair<QPointF, qint64>> m_trail;
};

// Writes cursor / click events of the current recording to <video>.cursor.json
class CursorLogger : public IFrameStage
{
public:
    void process(QImage &img, const FrameContext &ctx) override;
    void clear();
    bool hasEvents() const { return !m_events.isEmpty(); }
    bool writeJson(const QString &videoPath);

private:
    QJsonArray m_events;
    QSize      m_frame;
    qint64     m_lastMoveMs = -1000;
};

class CursorModule : public IStudioModule
{
    Q_OBJECT
public:
    QString id() const override      { return "cursor"; }
    QString title() const override   { return "Animated Cursor Studio"; }
    QString tagline() const override { return "SVG cursor themes, click animations, trails, spotlight and magnifier."; }
    QString section() const override { return "Effects"; }
    QColor  accent() const override  { return QColor("#FF4D8D"); }
    QString iconPath() const override { return ":/res/anim/cursor.svg"; }
    QList<LayerAnim> animation() const override;
    QWidget *createWindow() override;
    void start() override;

    CursorRenderer *renderer() { return &m_renderer; }
    void applySettings(const CursorSettings &s);

private:
    CursorRenderer m_renderer;
    CursorLogger   m_logger;
    CursorSettings m_settings;
};

#endif // CURSOR_MODULE_H
