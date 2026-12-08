// ======================= video_fx.h =======================
// Camera video effects: background replacement + colour filters.
//
//   camera -> QVideoSink -> worker thread (effects) -> preview widget
//                                                   -> QVideoFrameInput -> recorder
//
// So what you see is exactly what gets recorded. Needs Qt 6.8+ (QVideoFrameInput).
//
// Person detection options:
//   * Green / blue screen      (chroma key)
//   * Learned background       (capture the empty room once, then stand in front;
//                               the camera must stay still)
#ifndef VIDEO_FX_H
#define VIDEO_FX_H

#include <QObject>
#include <QColor>
#include <QImage>
#include <QMetaType>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QThread>
#include <functional>

class QCamera;
class QCameraDevice;
class QMediaCaptureSession;
class QVideoFrame;
class QVideoFrameInput;
class QVideoSink;

struct FxSettings
{
    enum class Background { Off, Blur, Color, Preset, Image };
    enum class Key { Green, Blue, Learned };

    Background background = Background::Off;
    Key        key        = Key::Learned;
    int        sensitivity = 50;           // 0..100
    int        softness    = 50;           // 0..100  (edge feathering)
    int        blur        = 60;           // 0..100
    QColor     color       = QColor("#1E88E5");
    int        preset      = 0;
    QString    imagePath;
    int        quality     = 960;          // max processing width in pixels
    bool       limitSize   = true;         // false = pass-through at full camera size

    bool mirror     = false;
    int  brightness = 0, contrast = 0, saturation = 0;     // -100..100
    int  look       = 0;                   // 0 none, 1 grayscale, 2 sepia, 3 warm, 4 cool

    bool filtersActive() const
    {
        return brightness || contrast || saturation || look;
    }
    bool anyEffect() const
    {
        return background != Background::Off || filtersActive() || mirror;
    }
};
Q_DECLARE_METATYPE(FxSettings)

QStringList fxPresetNames();
QImage      fxMakePreset(int index, const QSize &size);
QVideoFrame fxMakeFrame(const QImage &image);      // QImage -> QVideoFrame (memory copy)

// ---------------------------------------------------------------
// Worker (lives on its own thread)
// ---------------------------------------------------------------
class VideoFxProcessor : public QObject
{
    Q_OBJECT
public slots:
    void process(const QImage &frame, const FxSettings &settings, bool captureReference);

signals:
    void processed(const QImage &image);

private:
    QImage computeMask(const QImage &small, const FxSettings &s, bool captureReference);
    QImage backgroundFor(const FxSettings &s, const QImage &src);

    QImage  m_reference;
    QImage  m_prevMask;
    QImage  m_bg;
    QString m_bgKey;
    bool    m_lastMirror = false;
};

// ---------------------------------------------------------------
// Pipeline
// ---------------------------------------------------------------
class VideoFxPipeline : public QObject
{
    Q_OBJECT
public:
    explicit VideoFxPipeline(QObject *parent = nullptr);
    ~VideoFxPipeline() override;

    // Creates the camera (owned by the pipeline). The caller starts it, e.g. with
    // startCameraWithBestFormat(). Processed frames go to previewSink and, while
    // recording, to recordingSession through a QVideoFrameInput.
    QCamera *startCamera(const QCameraDevice &device, QMediaCaptureSession *recordingSession,
                         QVideoSink *previewSink);
    void stop();
    // Same pipeline, but frames come from somewhere else (e.g. a DirectShow camera read through
    // ffmpeg). Feed them with pushFrame().
    void startExternal(QMediaCaptureSession *recordingSession, QVideoSink *previewSink);
    void pushFrame(const QVideoFrame &frame);

    bool isActive() const { return m_active; }

    void setSettings(const FxSettings &s) { m_settings = s; }
    void requestBackgroundCapture()       { m_refRequested = true; }
    void setSending(bool on)              { m_sending = on; }
    // returns the recording timestamp in microseconds, or -1 when frames must not be sent (paused)
    void setTimeSource(std::function<qint64()> f) { m_time = std::move(f); }

signals:
    void requestProcess(const QImage &frame, const FxSettings &settings, bool captureReference);
    void frameProcessed(const QImage &image);

private slots:
    void onSourceFrame(const QVideoFrame &frame);
    void onProcessed(const QImage &image);

private:
    QThread           m_thread;
    VideoFxProcessor *m_worker  = nullptr;

    QMediaCaptureSession *m_session = nullptr;    // camera -> sink
    QVideoSink           *m_sink    = nullptr;
    QCamera              *m_camera  = nullptr;

    QMediaCaptureSession *m_recSession  = nullptr; // the app's recording session
    QVideoSink           *m_previewSink = nullptr;
    QVideoFrameInput     *m_input       = nullptr;
    QSize                 m_frameSize;

    FxSettings                m_settings;
    std::function<qint64()>   m_time;
    bool m_busy = false, m_sending = false, m_refRequested = false, m_active = false;
};

#endif // VIDEO_FX_H
