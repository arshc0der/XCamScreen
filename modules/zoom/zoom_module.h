// ======================= zoom_module.h =======================
// Smart Zoom
//   Live   : zooms into the area around every click while recording, with smooth
//            animation, follow-cursor panning and excluded regions.
//   Editor : loads a recording + its cursor data, builds zoom keyframes from the clicks,
//            lets you edit / add / remove them and renders a zoomed copy (FFmpeg).
#ifndef ZOOM_MODULE_H
#define ZOOM_MODULE_H

#include "../core/studio_core.h"
#include "../../screen_grab.h"

#include <QList>
#include <QPointF>
#include <QRectF>

struct ZoomSettings
{
    bool   enabled = false;
    double intensity = 1.8;            // 1.2 .. 3.0
    int    holdMs = 2200;              // how long to stay zoomed after the last activity
    int    tauMs = 260;                // smoothing time constant (lower = faster)
    bool   follow = true;              // pan with the cursor while zoomed
    QString excluded;                  // lines "x,y,w,h" in percent of the screen
    static ZoomSettings load();
    void save() const;
};

class SmartZoomStage : public IFrameStage
{
public:
    void setSettings(const ZoomSettings &s);
    void process(QImage &img, const FrameContext &ctx) override;

    void zoomInAtCursor()  { m_request = 1; }
    void zoomOut()         { m_request = -1; }
    void toggleManual()    { m_request = m_manual ? -1 : 1; }

private:
    bool isExcluded(const QPointF &norm) const;

    ZoomSettings   m_s;
    QList<QRectF>  m_excluded;
    double m_z = 1.0, m_zt = 1.0, m_cx = 0.5, m_cy = 0.5, m_tx = 0.5, m_ty = 0.5;
    qint64 m_last = 0, m_lastActivity = 0;
    QPointF m_prevCur;
    bool   m_manual = false;
    int    m_request = 0;
};

// One zoom segment of the editor
struct ZoomKey
{
    double start = 0.0;                // seconds
    double duration = 2.5;
    double scale = 1.8;
    double cx = 0.5, cy = 0.5;         // centre, 0..1
};

QString buildZoomFilter(const QList<ZoomKey> &keys, int width, int height, double rampSeconds = 0.4);
QList<ZoomKey> zoomKeysFromCursorJson(const QString &jsonPath, double scale, const QList<QRectF> &excluded);

class ZoomModule : public IStudioModule
{
    Q_OBJECT
public:
    QString id() const override      { return "zoom"; }
    QString title() const override   { return "Smart Zoom"; }
    QString tagline() const override { return "Zooms into clicks and menus automatically - live, or edited afterwards."; }
    QString section() const override { return "Effects"; }
    QColor  accent() const override  { return QColor("#9B6BFF"); }
    QString iconPath() const override { return ":/res/anim/zoom.svg"; }
    QList<LayerAnim> animation() const override;
    QWidget *createWindow() override;
    void start() override;

    SmartZoomStage *stage() { return &m_stage; }

private:
    void registerHotkey();

    SmartZoomStage m_stage;
    ZoomSettings   m_settings;
    int m_hotkey = -1;
};

#endif // ZOOM_MODULE_H
