// ======================= screen_grab.h =======================
// "Compatibility" screen capture.
//
// Qt's built-in QScreenCapture uses DXGI desktop duplication on Windows. On some
// GPU / driver combinations (reported on RTX 50 series) mouse movement produces
// corrupted frames. This engine grabs the screen with QScreen::grabWindow (plain
// software capture) and feeds the recorder through QVideoFrameInput.
//
// Because every frame passes through our code, we can also draw into it:
//   * the mouse cursor
//   * a highlight halo around the cursor
//   * an expanding ripple (default red) wherever you click
// All of it is recorded into the video.
#ifndef SCREEN_GRAB_H
#define SCREEN_GRAB_H

#include <QObject>
#include <QColor>
#include <QElapsedTimer>
#include <QImage>
#include <QList>
#include <QPair>
#include <QPoint>
#include <QSize>
#include <QTimer>
#include <functional>

// ---------------------------------------------------------------
// Frame stages: small plug-ins that draw into / transform every captured frame.
// Used by the Cursor, Smart Zoom and Webcam Studio modules.
// ---------------------------------------------------------------
struct FrameContext
{
    QSize   frameSize;
    QPointF cursor;                         // position in frame pixels
    bool    cursorOnScreen = false;
    qint64  nowMs = 0;                      // capture clock
    qint64  recordMs = -1;                  // recording time in ms; -1 when not recording / paused
    double  scale = 1.0;                    // 1.0 at 1080p width
    bool    down[3]    = { false, false, false };    // left, right, middle button held
    bool    pressed[3] = { false, false, false };    // button went down in this frame
};

class IFrameStage
{
public:
    virtual ~IFrameStage() = default;
    virtual void process(QImage &frame, const FrameContext &ctx) = 0;   // must keep the image size
};

class QMediaCaptureSession;
class QScreen;
class QVideoFrameInput;
class QVideoSink;

struct GrabOptions
{
    bool   showCursor     = true;
    bool   highlight      = false;                 // halo around the cursor
    bool   clickEffect    = true;                  // ripple on every click
    QColor clickColor     = QColor("#FF3B30");     // red
    int    clickSize      = 60;                    // ripple radius in pixels (at 1080p)
    int    maxWidth       = 2560;                  // frames wider than this are scaled down (speed)
};

class ScreenGrabPipeline : public QObject
{
    Q_OBJECT
public:
    explicit ScreenGrabPipeline(QObject *parent = nullptr);
    ~ScreenGrabPipeline() override;

    void start(QScreen *screen, int fps, QMediaCaptureSession *recordingSession, QVideoSink *previewSink);
    void stop();
    bool isActive() const { return m_active; }

    void setOptions(const GrabOptions &o) { m_options = o; }
    void addStage(IFrameStage *stage, int order);       // lower order runs first (cursor 10, zoom 100, webcam 200)
    void removeStage(IFrameStage *stage);
    void setBuiltinOverlays(bool on) { m_builtin = on; }   // simple cursor / click effect of Settings -> Capture
    void setFps(int fps);
    void setSending(bool on)              { m_sending = on; }
    void setTimeSource(std::function<qint64()> f) { m_time = std::move(f); }

    QImage lastFrame() const { return m_last; }     // includes cursor + effects

signals:
    void frameReady(const QImage &image);

private slots:
    void tick();

private:
    struct Ripple { QPointF pos; qint64 startMs; };

    void pollButtons(FrameContext &ctx);
    void drawOverlays(QImage &img, const QPointF &cursor, double scale);

    QTimer   m_timer;
    QScreen *m_screen = nullptr;
    QMediaCaptureSession *m_recSession = nullptr;
    QVideoSink           *m_previewSink = nullptr;
    QVideoFrameInput     *m_input = nullptr;
    QSize    m_frameSize;
    GrabOptions m_options;
    std::function<qint64()> m_time;
    QElapsedTimer m_clock;
    QList<Ripple> m_ripples;
    QList<QPair<int, IFrameStage *>> m_stages;
    bool     m_builtin = true;
    QImage   m_last;
    bool     m_active = false, m_sending = false;
    bool     m_prevLeft = false, m_prevRight = false, m_prevMiddle = false;
};

#endif // SCREEN_GRAB_H
