// ======================= audio_module.h =======================
// Advanced Audio Studio
//   * microphone and SYSTEM audio (WASAPI loopback, Windows) captured independently
//   * each saved as its own WAV track next to the recording (<video>.mic.wav / .system.wav)
//   * live meters, per-source volume, mute, monitoring, noise gate + high-pass filter
//   * silence detection, track export, and multi-track / mixed muxing into the video (FFmpeg)
// Not implemented (needs ML / DSP libraries): echo cancellation and voice enhancement.
#ifndef AUDIO_MODULE_H
#define AUDIO_MODULE_H

#include "../core/studio_core.h"

#include <QAudioFormat>
#include <QElapsedTimer>
#include <QFile>
#include <QMutex>
#include <QThread>
#include <atomic>

class QAudioSource;
class QAudioSink;
class QIODevice;

// Minimal 16-bit PCM WAV writer
class WavWriter
{
public:
    bool open(const QString &path, int sampleRate, int channels);
    void writeFloat(const float *interleaved, qint64 samples);       // samples = frames * channels
    void writeSilenceFrames(qint64 frames);
    void close();
    bool isOpen() const { return m_file.isOpen(); }
    qint64 frames() const { return m_frames; }
private:
    QFile m_file;
    int   m_channels = 2;
    qint64 m_frames = 0;
};

// System audio (what you hear) - WASAPI loopback on its own thread
class LoopbackCapture : public QThread
{
    Q_OBJECT
public:
    void run() override;
    void stopCapture() { m_quit = true; wait(3000); }
    void beginRecording(const QString &wavPath);
    void endRecording();
    float level() const { return m_level; }
    void  setGain(float g) { m_gain = g; }
    bool  available() const { return m_available; }
private:
    std::atomic<bool>  m_quit{false};
    std::atomic<float> m_level{0.0f};
    std::atomic<float> m_gain{1.0f};
    std::atomic<bool>  m_available{false};
    QMutex  m_mutex;
    QString m_path;
    bool    m_startRequest = false, m_stopRequest = false;
};

// Microphone track: processing, meter, WAV, monitoring
class MicTrack : public QObject
{
    Q_OBJECT
public:
    explicit MicTrack(QObject *parent = nullptr);
    ~MicTrack() override;

    void start(int deviceIndex);
    void stop();
    bool isRunning() const { return m_source != nullptr; }
    void beginRecording(const QString &wavPath);
    void endRecording();

    void setGain(float g)          { m_gain = g; }
    void setMuted(bool m)          { m_muted = m; }
    void setNoiseReduction(bool on, int thresholdDb) { m_nr = on; m_gateDb = thresholdDb; }
    void setMonitoring(bool on);
    float level() const            { return m_level; }

private slots:
    void onReadyRead();

private:
    QAudioSource *m_source = nullptr;
    QIODevice    *m_io = nullptr;
    QAudioSink   *m_sink = nullptr;
    QIODevice    *m_sinkIo = nullptr;
    QAudioFormat  m_format;
    WavWriter     m_wav;
    float m_gain = 1.0f, m_level = 0.0f, m_env = 0.0f, m_gateGain = 1.0f, m_hpPrev = 0.0f, m_hpOut = 0.0f;
    bool  m_muted = false, m_nr = false, m_monitor = false;
    int   m_gateDb = -50;
};

class AudioModule : public IStudioModule
{
    Q_OBJECT
public:
    QString id() const override      { return "audio"; }
    QString title() const override   { return "Advanced Audio Studio"; }
    QString tagline() const override { return "Separate microphone and system audio tracks, meters, noise gate and muxing."; }
    QString section() const override { return "Audio"; }
    QColor  accent() const override  { return QColor("#34D17A"); }
    QString iconPath() const override { return ":/res/anim/audio.svg"; }
    QList<LayerAnim> animation() const override;
    QWidget *createWindow() override;
    void start() override;

private:
    void onRecordingStarted(const QString &videoPath);
    void onRecordingFinished(const QString &videoPath);

    MicTrack        m_mic;
    LoopbackCapture m_loop;
    bool m_saveTracks = true, m_autoMux = false, m_mixed = false, m_denoiseMux = false;
    int  m_offsetMs = 0;
    QString m_activeVideo;
};

#endif // AUDIO_MODULE_H
