// ======================= ffmpeg_job.cpp =======================
#include "ffmpeg_job.h"

#include <QHash>
#include <QRegularExpression>
#include <QSize>

FfmpegJob::FfmpegJob(QObject *parent)
    : QObject(parent)
{
}

FfmpegJob::~FfmpegJob()
{
    cancel();
}

bool FfmpegJob::isRunning() const
{
    return m_proc && m_proc->state() != QProcess::NotRunning;
}

void FfmpegJob::run(const QString &ffmpeg, const QStringList &args, double durationSeconds)
{
    cancel();
    m_duration = durationSeconds;
    m_tail.clear();
    m_cancelled = false;

    m_proc = new QProcess(this);
    m_proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_proc, &QProcess::readyRead, this, [this]{
        const QString chunk = QString::fromUtf8(m_proc->readAll());
        m_tail = (m_tail + chunk).right(4000);
        emit log(chunk);

        // "time=00:00:12.34"
        static const QRegularExpression re("time=(\\d+):(\\d+):(\\d+(?:\\.\\d+)?)");
        QRegularExpressionMatchIterator it = re.globalMatch(chunk);
        QRegularExpressionMatch last;
        while (it.hasNext())
            last = it.next();
        if (last.hasMatch() && m_duration > 0.0) {
            const double t = last.captured(1).toInt() * 3600.0 + last.captured(2).toInt() * 60.0
                             + last.captured(3).toDouble();
            emit progress(qBound(0, int(t * 100.0 / m_duration), 99));
        }
    });
    connect(m_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this](int code, QProcess::ExitStatus status){
        const bool ok = !m_cancelled && status == QProcess::NormalExit && code == 0;
        if (ok)
            emit progress(100);
        emit finished(ok, ok ? QString() : (m_cancelled ? QString("Cancelled") : m_tail.right(600).trimmed()));
    });
    connect(m_proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e){
        if (e == QProcess::FailedToStart)
            emit finished(false, "FFmpeg could not be started.");
    });

    QStringList full = { "-hide_banner", "-y", "-stats" };
    full += args;
    m_proc->start(ffmpeg, full);
}

void FfmpegJob::cancel()
{
    if (m_proc && m_proc->state() != QProcess::NotRunning) {
        m_cancelled = true;
        m_proc->kill();
        m_proc->waitForFinished(1500);
    }
}

double FfmpegJob::probeDuration(const QString &ffmpeg, const QString &file)
{
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(ffmpeg, { "-hide_banner", "-i", file });
    p.waitForFinished(8000);
    const QString text = QString::fromUtf8(p.readAll());
    static const QRegularExpression re("Duration:\\s*(\\d+):(\\d+):(\\d+(?:\\.\\d+)?)");
    const auto m = re.match(text);
    if (!m.hasMatch())
        return 0.0;
    return m.captured(1).toInt() * 3600.0 + m.captured(2).toInt() * 60.0 + m.captured(3).toDouble();
}

QSize FfmpegJob::probeSize(const QString &ffmpeg, const QString &file)
{
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(ffmpeg, { "-hide_banner", "-i", file });
    p.waitForFinished(8000);
    const QString text = QString::fromUtf8(p.readAll());
    static const QRegularExpression re("Video:.*?,\\s*(\\d{2,5})x(\\d{2,5})");
    const auto m = re.match(text);
    return m.hasMatch() ? QSize(m.captured(1).toInt(), m.captured(2).toInt()) : QSize();
}

QString FfmpegJob::formatTime(double seconds)
{
    if (seconds < 0) seconds = 0;
    const int h = int(seconds / 3600);
    const int m = int((seconds - h * 3600) / 60);
    const double s = seconds - h * 3600 - m * 60;
    return QString("%1:%2:%3").arg(h).arg(m, 2, 10, QChar('0')).arg(s, 6, 'f', 3, QChar('0'));
}

bool FfmpegJob::hasEncoder(const QString &ffmpeg, const QString &name)
{
    static QHash<QString, bool> cache;
    const QString key = ffmpeg + "|" + name;
    if (cache.contains(key))
        return cache.value(key);
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(ffmpeg, { "-hide_banner", "-encoders" });
    p.waitForFinished(8000);
    const QString text = QString::fromUtf8(p.readAll());
    const bool ok = text.contains(QRegularExpression("\\s" + QRegularExpression::escape(name) + "\\s"));
    cache.insert(key, ok);
    return ok;
}

QStringList FfmpegJob::videoCodecArgs(const QString &ffmpeg, int crf)
{
    if (hasEncoder(ffmpeg, "libx264"))
        return { "-c:v", "libx264", "-crf", QString::number(crf), "-preset", "fast", "-pix_fmt", "yuv420p" };
    return { "-c:v", "mpeg4", "-q:v", "3", "-pix_fmt", "yuv420p" };       // always available in FFmpeg
}
