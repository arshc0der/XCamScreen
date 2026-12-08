// ======================= face_tracker.h =======================
// Experimental face tracking for the live preview.
//
//  * Built-in engine : skin-tone blob tracker (no extra libraries, works anywhere,
//                      but can be fooled by hands / skin-coloured walls).
//  * OpenCV engine   : real Haar-cascade face detector. Compiled in only when the
//                      project is built with OPENCV_DIR set (see camera.pro) and
//                      haarcascade_frontalface_default.xml is next to the .exe.
//
// Detection runs on a worker thread; the preview is never blocked.
#ifndef FACE_TRACKER_H
#define FACE_TRACKER_H

#include <QObject>
#include <QElapsedTimer>
#include <QImage>
#include <QList>
#include <QRectF>
#include <QSize>
#include <QThread>

class QVideoFrame;

class FaceDetectorWorker : public QObject
{
    Q_OBJECT
public slots:
    void detect(const QImage &image);
signals:
    // rectangles are normalised (0..1) to the image
    void detected(const QList<QRectF> &faces, const QSize &imageSize, const QString &engine);
};

class FaceTracker : public QObject
{
    Q_OBJECT
public:
    explicit FaceTracker(QObject *parent = nullptr);
    ~FaceTracker() override;

    void setEnabled(bool on);
    bool isEnabled() const { return m_enabled; }

    // Call for every preview frame; frames are throttled and skipped while busy.
    void submit(const QVideoFrame &frame);

    static QString engineName();

signals:
    void facesChanged(const QList<QRectF> &faces, const QSize &frameSize);
    void requestDetect(const QImage &image);        // internal (queued to the worker)

private slots:
    void onDetected(const QList<QRectF> &faces, const QSize &imageSize, const QString &engine);

private:
    struct Track { QRectF rect; int misses = 0; };

    QThread             m_thread;
    FaceDetectorWorker *m_worker = nullptr;
    QElapsedTimer       m_throttle;
    QList<Track>        m_tracks;
    bool                m_enabled = false;
    bool                m_busy    = false;
};

#endif // FACE_TRACKER_H
