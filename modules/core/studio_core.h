// ======================= studio_core.h =======================
// Shared foundation of the Studio modules.
//
// Every feature (Presentation, Whiteboard, Cursor, Zoom, Webcam, Audio, Transcript,
// Teleprompter, Docs, Editor) is an independent module that implements IStudioModule
// and lives in its own folder with its own .pri file. Modules only talk to the host
// application through StudioHost, so a module can be edited, replaced or removed
// without touching the others.
#ifndef STUDIO_CORE_H
#define STUDIO_CORE_H

#include <QColor>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QRectF>
#include <QString>
#include <QWidget>
#include <functional>

// ---------------------------------------------------------------
// One animated layer of an SVG icon (see AnimatedSvgIcon)
// ---------------------------------------------------------------
struct LayerAnim
{
    enum class Type { Pulse, FloatY, FloatX, Wiggle, Rotate, Blink, Reveal, BarY, Ring, Orbit, Scroll, SlideX };

    QString id;                   // element id inside the SVG, e.g. "l3"
    Type    type   = Type::Pulse;
    double  amp    = 1.0;         // strength (scale / degrees / viewBox units, depends on type)
    double  amp2   = 0.0;         // second axis (Orbit)
    double  period = 2000.0;      // ms for one cycle
    double  phase  = 0.0;         // 0..1 offset so layers do not move in lock-step
    double  px     = 32.0;        // pivot in viewBox units
    double  py     = 32.0;
    QRectF  clip;                 // optional clip (viewBox units) - used by Scroll
};

class ScreenGrabPipeline;
class QVideoSink;

// ---------------------------------------------------------------
// What the host application offers to modules
// ---------------------------------------------------------------
struct StudioServices
{
    std::function<QString()> outputDir;          // where recordings are saved
    std::function<QString()> lastRecording;      // path of the most recent recording ("" if none)
    std::function<bool()>    isRecording;
    std::function<void()>    startRecording;
    std::function<void()>    stopRecording;
    std::function<void(const QString &message, int kind)> toast;   // kind: 0 info, 1 success, 2 warning, 3 error
    // set by the Webcam Studio: when it is enabled the host sends the camera frames to this sink
    std::function<QVideoSink *()> webcamSink;
    std::function<void()> refreshSources;                    // re-creates the current capture sources (host implements)
    std::function<ScreenGrabPipeline *()> grabPipeline;     // the screen capture engine (frame stages plug in here)
    QWidget *mainWindow = nullptr;
};

class StudioHost : public QObject
{
    Q_OBJECT
public:
    static StudioHost &instance();

    StudioServices services;

    QString outputDir() const;
    QString lastRecording() const;
    bool    isRecording() const;
    void    toast(const QString &message, int kind = 0) const;

    // FFmpeg is used by several modules (editor, zoom render, transcript, docs, audio mux).
    // Order: path saved in Settings -> Capture, next to the exe, PATH.
    QString ffmpegPath() const;
    bool    hasFfmpeg() const { return !ffmpegPath().isEmpty(); }

signals:
    void recordingStarted(const QString &path);
    void recordingFinished(const QString &path);     // path of the finished file
    void recordingPaused(bool paused);
};

// ---------------------------------------------------------------
// Module interface
// ---------------------------------------------------------------
class IStudioModule : public QObject
{
    Q_OBJECT
public:
    explicit IStudioModule(QObject *parent = nullptr) : QObject(parent) {}

    virtual QString id() const = 0;                 // "present", "whiteboard", ...
    virtual QString title() const = 0;
    virtual QString tagline() const = 0;
    virtual QString section() const = 0;           // Record / Present / Effects / Webcam / Audio / AI Studio / Editor
    virtual QColor  accent() const = 0;
    virtual QString iconPath() const = 0;           // ":/res/anim/<id>.svg"
    virtual QList<LayerAnim> animation() const = 0;

    // Creates the module's window on first use. Must not return nullptr.
    virtual QWidget *createWindow() = 0;

    // Called once after registration (hotkeys, background services ...).
    virtual void start() {}

    QWidget *window();            // lazily created window
    void open();                  // show + raise

private:
    QPointer<QWidget> m_window;
};

class ModuleRegistry : public QObject
{
    Q_OBJECT
public:
    static ModuleRegistry &instance();

    void add(IStudioModule *module);                 // takes ownership
    const QList<IStudioModule *> &modules() const { return m_modules; }
    IStudioModule *find(const QString &id) const;
    void open(const QString &id);

signals:
    void moduleAdded(IStudioModule *module);

private:
    QList<IStudioModule *> m_modules;
};

#endif // STUDIO_CORE_H
