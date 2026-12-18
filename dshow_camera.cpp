// ======================= dshow_camera.cpp =======================
#include "dshow_camera.h"
#include "modules/core/third_party.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QVideoFrameFormat>
#include <cstring>

DirectShowCamera::DirectShowCamera(QObject *parent)
    : QObject(parent)
{
}

DirectShowCamera::~DirectShowCamera()
{
    stop();
    if (m_listProc) {
        m_listProc->kill();
        m_listProc->deleteLater();
    }
}

QString DirectShowCamera::findFfmpeg(const QString &userPath)
{
    const QString saved = userPath.isEmpty() ? QSettings().value("dshow/ffmpegPath").toString() : userPath;
    if (!saved.isEmpty() && QFileInfo::exists(saved))
        return saved;

    const QString bundled = ThirdParty::ffmpeg();                 // thirdparty/ffmpeg/ (any layout)
    if (!bundled.isEmpty())
        return bundled;

    const QString local = QCoreApplication::applicationDirPath() + "/ffmpeg.exe";
    if (QFileInfo::exists(local))
        return local;

    return QStandardPaths::findExecutable("ffmpeg");        // PATH (empty if missing)
}

// ---------------------------------------------------------------
// Device list
// ---------------------------------------------------------------
void DirectShowCamera::listDevices(const QString &ffmpeg)
{
    if (ffmpeg.isEmpty() || m_listProc)
        return;

    m_listProc = new QProcess(this);
    m_listProc->setProcessChannelMode(QProcess::MergedChannels);   // the list is printed on stderr
    connect(m_listProc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this](int, QProcess::ExitStatus) {
        const QString text = QString::fromUtf8(m_listProc->readAll());
        QStringList names;
        const QRegularExpression re("\"([^\"]+)\"\\s+\\(video\\)");
        auto it = re.globalMatch(text);
        while (it.hasNext()) {
            const QString n = it.next().captured(1).trimmed();
            if (!n.isEmpty() && !n.startsWith("@device") && !names.contains(n))
                names << n;
        }
        m_listProc->deleteLater();
        m_listProc = nullptr;
        emit devicesListed(names);
    });
    connect(m_listProc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        if (!m_listProc) return;
        m_listProc->deleteLater();
        m_listProc = nullptr;
        emit devicesListed({});
    });
    m_listProc->start(ffmpeg, { "-hide_banner", "-list_devices", "true", "-f", "dshow", "-i", "dummy" });
    QTimer::singleShot(10000, this, [this]{ if (m_listProc) m_listProc->kill(); });   // never hang
}

// ---------------------------------------------------------------
// Streaming
// ---------------------------------------------------------------
void DirectShowCamera::start(const QString &ffmpeg, const QString &deviceName, QSize size, int fps)
{
    stop();
    m_ffmpeg = ffmpeg;
    m_device = deviceName;
    m_requested = size;
    m_fps = qBound(5, fps, 60);
    m_stopping = false;
    m_triedWithSize = false;
    launch(size.isValid());
}

void DirectShowCamera::launch(bool withSize)
{
    m_buf.clear();
    m_err.clear();
    m_headerDone = false;
    m_w = m_h = 0;
    m_triedWithSize = withSize;

    m_proc = new QProcess(this);
    connect(m_proc, &QProcess::readyReadStandardOutput, this, &DirectShowCamera::onOutput);
    connect(m_proc, &QProcess::readyReadStandardError, this, [this]{ m_err += m_proc->readAllStandardError(); });
    connect(m_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this](int, QProcess::ExitStatus){ onFinished(); });

    QStringList args = { "-hide_banner", "-loglevel", "error", "-fflags", "nobuffer", "-f", "dshow" };
    if (withSize) {
        args << "-video_size" << QString("%1x%2").arg(m_requested.width()).arg(m_requested.height())
             << "-framerate" << QString::number(m_fps);
    }
    args << "-i" << ("video=" + m_device)
         << "-vf" << "format=yuv420p"
         << "-f" << "yuv4mpegpipe" << "pipe:1";
    m_proc->start(m_ffmpeg, args);
}

void DirectShowCamera::stop()
{
    m_stopping = true;
    if (m_proc) {
        QProcess *p = m_proc;
        m_proc = nullptr;
        p->disconnect(this);
        p->kill();
        p->waitForFinished(1500);
        p->deleteLater();
    }
    m_buf.clear();
}

bool DirectShowCamera::isRunning() const
{
    return m_proc && m_proc->state() != QProcess::NotRunning;
}

void DirectShowCamera::onFinished()
{
    if (m_stopping || !m_proc)
        return;

    // Device refused the requested size / frame rate: try again with the device defaults.
    if (!m_headerDone && m_triedWithSize) {
        m_proc->deleteLater();
        m_proc = nullptr;
        launch(false);
        return;
    }

    QString msg = QString::fromUtf8(m_err).trimmed();
    if (msg.isEmpty())
        msg = "The camera stopped sending video.";
    m_proc->deleteLater();
    m_proc = nullptr;
    emit failed(msg.left(300));
}

void DirectShowCamera::onOutput()
{
    if (!m_proc)
        return;
    m_buf += m_proc->readAllStandardOutput();
    handleBuffer();
}

void DirectShowCamera::handleBuffer()
{
    // ---- stream header: "YUV4MPEG2 W1280 H720 F30:1 ..." ----
    if (!m_headerDone) {
        const int nl = m_buf.indexOf('\n');
        if (nl < 0)
            return;
        const QList<QByteArray> tokens = m_buf.left(nl).split(' ');
        for (const QByteArray &t : tokens) {
            if (t.startsWith('W')) m_w = t.mid(1).toInt();
            else if (t.startsWith('H')) m_h = t.mid(1).toInt();
        }
        m_buf.remove(0, nl + 1);
        if (m_w <= 0 || m_h <= 0 || (m_w & 1) || (m_h & 1)) {
            emit failed("Unsupported video format from the camera.");
            stop();
            return;
        }
        m_headerDone = true;
        emit started(QSize(m_w, m_h));
    }

    // ---- frames: "FRAME\n" + Y + U + V (4:2:0) ----
    const int ySize = m_w * m_h, cSize = (m_w / 2) * (m_h / 2), frameBytes = ySize + 2 * cSize;
    QByteArray latest;
    for (;;) {
        const int nl = m_buf.indexOf('\n');
        if (nl < 0 || !m_buf.startsWith("FRAME")) {
            if (nl >= 0)                         // lost sync: start over
                m_buf.clear();
            break;
        }
        if (m_buf.size() < nl + 1 + frameBytes)
            break;
        latest = m_buf.mid(nl + 1, frameBytes);
        m_buf.remove(0, nl + 1 + frameBytes);
    }
    if (latest.isEmpty())
        return;                                  // (only the newest frame of a burst is shown: no lag build-up)

    QVideoFrame frame{ QVideoFrameFormat(QSize(m_w, m_h), QVideoFrameFormat::Format_YUV420P) };
    if (!frame.map(QVideoFrame::WriteOnly))
        return;
    const uchar *src = reinterpret_cast<const uchar *>(latest.constData());
    for (int y = 0; y < m_h; ++y)
        std::memcpy(frame.bits(0) + qsizetype(y) * frame.bytesPerLine(0), src + qsizetype(y) * m_w, size_t(m_w));
    const uchar *u = src + ySize, *v = src + ySize + cSize;
    for (int y = 0; y < m_h / 2; ++y) {
        std::memcpy(frame.bits(1) + qsizetype(y) * frame.bytesPerLine(1), u + qsizetype(y) * (m_w / 2), size_t(m_w / 2));
        std::memcpy(frame.bits(2) + qsizetype(y) * frame.bytesPerLine(2), v + qsizetype(y) * (m_w / 2), size_t(m_w / 2));
    }
    frame.unmap();
    emit frameReady(frame);
}
