// ======================= ffmpeg_job.h =======================
// Runs one ffmpeg command in the background and reports progress.
#ifndef FFMPEG_JOB_H
#define FFMPEG_JOB_H

#include <QObject>
#include <QProcess>
#include <QStringList>

class FfmpegJob : public QObject
{
    Q_OBJECT
public:
    explicit FfmpegJob(QObject *parent = nullptr);
    ~FfmpegJob() override;

    // durationSeconds > 0 gives percentage progress.
    void run(const QString &ffmpeg, const QStringList &args, double durationSeconds = 0.0);
    void cancel();
    bool isRunning() const;

    // synchronous helpers (short)
    static double  probeDuration(const QString &ffmpeg, const QString &file);       // seconds, 0 if unknown
    static QSize   probeSize(const QString &ffmpeg, const QString &file);           // invalid if unknown
    static bool    hasEncoder(const QString &ffmpeg, const QString &name);          // e.g. "libx264"
    static QStringList videoCodecArgs(const QString &ffmpeg, int crf = 18);          // libx264 if available, else mpeg4
    static QString formatTime(double seconds);                                      // H:MM:SS.mmm for ffmpeg

signals:
    void progress(int percent);
    void log(const QString &line);
    void finished(bool ok, const QString &error);

private:
    QProcess *m_proc = nullptr;
    double    m_duration = 0.0;
    QString   m_tail;
    bool      m_cancelled = false;
};

#endif // FFMPEG_JOB_H
