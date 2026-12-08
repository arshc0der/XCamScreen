// ======================= dshow_camera.h =======================
// DirectShow cameras (NVIDIA Broadcast, OBS Virtual Camera, ...).
//
// Qt's camera list only contains Media Foundation devices. Virtual cameras that are
// DirectShow-only (NVIDIA Broadcast, OBS Virtual Camera, many capture cards) are
// therefore invisible to it. This class reads them through ffmpeg.exe:
//
//     ffmpeg -f dshow -i video="NVIDIA Broadcast" -f yuv4mpegpipe -
//
// and turns the pipe into QVideoFrames. ffmpeg.exe is found next to the app, on PATH,
// or at a path chosen in Settings (e.g. `winget install Gyan.FFmpeg`).
#ifndef DSHOW_CAMERA_H
#define DSHOW_CAMERA_H

#include <QObject>
#include <QByteArray>
#include <QSize>
#include <QStringList>
#include <QVideoFrame>

class QProcess;

class DirectShowCamera : public QObject
{
    Q_OBJECT
public:
    explicit DirectShowCamera(QObject *parent = nullptr);
    ~DirectShowCamera() override;

    // saved path (QSettings "dshow/ffmpegPath"), then app folder, then PATH. Empty if not found.
    static QString findFfmpeg(const QString &userPath = QString());

    // Asynchronous: result delivered through the signal.
    void listDevices(const QString &ffmpeg);

    void start(const QString &ffmpeg, const QString &deviceName, QSize size, int fps);
    void stop();
    bool isRunning() const;

signals:
    void devicesListed(const QStringList &names);
    void frameReady(const QVideoFrame &frame);
    void started(QSize size);
    void failed(const QString &message);

private slots:
    void onOutput();
    void onFinished();

private:
    void launch(bool withSize);
    void handleBuffer();

    QProcess  *m_proc = nullptr;
    QProcess  *m_listProc = nullptr;
    QByteArray m_buf;
    QByteArray m_err;
    QString    m_ffmpeg, m_device;
    QSize      m_requested;
    int        m_fps = 30;
    int        m_w = 0, m_h = 0;
    bool       m_headerDone = false;
    bool       m_triedWithSize = false;
    bool       m_stopping = false;
};

#endif // DSHOW_CAMERA_H
