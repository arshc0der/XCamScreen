// ======================= webcam_module.h =======================
// Smart Webcam Studio: the camera is composited INTO the recorded frames (so preview == recording).
//   layouts   : picture-in-picture, side by side, presenter (camera big), webcam only
//   frames    : circle / rounded / rectangle, border (optionally animated), shadow
//   camera    : mirror, zoom, background blur / colour / preset / image, up to 2 cameras
//   presets   : save and recall complete layouts
// Works with Cam + Screen mode and the Compatibility screen capture engine.
#ifndef WEBCAM_MODULE_H
#define WEBCAM_MODULE_H

#include "../core/studio_core.h"
#include "../../screen_grab.h"
#include "../../video_fx.h"

#include <QCamera>
#include <QColor>
#include <QElapsedTimer>
#include <QImage>
#include <QMediaCaptureSession>
#include <QVideoSink>

struct WebcamSettings
{
    enum Layout { Pip = 0, SideBySide = 1, Presenter = 2, WebcamOnly = 3 };
    enum Shape  { Circle = 0, Rounded = 1, Rectangle = 2 };

    bool    enabled = false;
    int     layout = Pip;
    int     shape = Circle;
    int     anchor = 3;                 // 0 top-left, 1 top-right, 2 bottom-left, 3 bottom-right
    int     sizePct = 24;               // PiP width in % of the frame
    int     margin = 3;                 // % of the frame width
    int     borderWidth = 5;
    QColor  borderColor = QColor("#4A90E2");
    bool    animatedBorder = false;
    bool    shadow = true;
    bool    mirror = false;
    int     zoomPct = 100;              // 100..300 (centre crop)
    int     camera2 = -1;               // index in QMediaDevices::videoInputs(), -1 = none

    // background of the person (VideoFx)
    int     bgMode = 0;                 // 0 off, 1 blur, 2 colour, 3 preset, 4 image
    int     bgPreset = 0;
    QColor  bgColor = QColor("#1E88E5");
    QString bgImage;
    int     bgKey = 2;                  // 0 green, 1 blue, 2 learned
    int     bgSens = 50, bgSoft = 50, bgBlur = 60;

    QString toString() const;           // for presets
    static WebcamSettings fromString(const QString &s);
    static WebcamSettings load();
    void save() const;
};

class WebcamStage : public IFrameStage
{
public:
    void setSettings(const WebcamSettings &s) { m_s = s; }
    void setImage(int index, const QImage &img, qint64 nowMs);      // processed camera images
    bool hasImage() const { return !m_img[0].isNull(); }
    void process(QImage &frame, const FrameContext &ctx) override;

    // also used by the live preview in the panel
    void compose(QImage &frame, qint64 nowMs);

private:
    void drawTile(QPainter &p, const QImage &cam, const QRectF &target, qint64 nowMs, double scale);
    WebcamSettings m_s;
    QImage m_img[2];
    qint64 m_seen[2] = { 0, 0 };
};

class WebcamModule : public IStudioModule
{
    Q_OBJECT
public:
    QString id() const override      { return "webcam"; }
    QString title() const override   { return "Smart Webcam Studio"; }
    QString tagline() const override { return "Camera frames, layouts, virtual backgrounds and presenter presets."; }
    QString section() const override { return "Webcam"; }
    QColor  accent() const override  { return QColor("#22C7B8"); }
    QString iconPath() const override { return ":/res/anim/webcam.svg"; }
    QList<LayerAnim> animation() const override;
    QWidget *createWindow() override;
    void start() override;

    void apply(const WebcamSettings &s);
    QImage latestImage() const { return m_fxOut[0].isNull() ? m_raw[0] : m_fxOut[0]; }
    void captureBackground() { m_captureRef = true; }
    WebcamStage *stage() { return &m_stage; }

private:
    void onFrame(int index, const QVideoFrame &frame);
    void restartSecondCamera();

    WebcamSettings m_s;
    WebcamStage    m_stage;
    QVideoSink     m_sinkA, m_sinkB;
    QMediaCaptureSession m_sessionB;
    QCamera       *m_camB = nullptr;
    VideoFxProcessor m_fx[2];
    QImage         m_fxOut[2], m_raw[2];
    bool           m_captureRef = false;
    QElapsedTimer  m_clock, m_throttle[2];
};

#endif // WEBCAM_MODULE_H
