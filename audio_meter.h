// ======================= audio_meter.h =======================
// AudioMeterBar   - OBS-style horizontal level meter with peak hold.
// AudioLevelMonitor - reads the selected microphone and reports its level.
#ifndef AUDIO_METER_H
#define AUDIO_METER_H

#include <QWidget>
#include <QObject>
#include <QAudioDevice>
#include <QAudioFormat>

class QAudioSource;
class QIODevice;
class QTimer;

class AudioMeterBar : public QWidget
{
    Q_OBJECT
public:
    explicit AudioMeterBar(QWidget *parent = nullptr);

    void setLevel(float level);          // 0..1 (dB scaled: 0 = -60 dB, 1 = 0 dB)
    void setMuted(bool muted);
    QSize sizeHint() const override { return QSize(160, 16); }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void decay();

    float   m_level = 0.0f;
    float   m_peak  = 0.0f;
    int     m_peakHold = 0;
    bool    m_muted = false;
    QTimer *m_timer = nullptr;
};

class AudioLevelMonitor : public QObject
{
    Q_OBJECT
public:
    explicit AudioLevelMonitor(QObject *parent = nullptr);
    ~AudioLevelMonitor() override;

    void start(const QAudioDevice &device);
    void stop();
    bool isActive() const { return m_source != nullptr; }

signals:
    void levelChanged(float level);      // 0..1

private slots:
    void onReadyRead();

private:
    QAudioSource *m_source = nullptr;
    QIODevice    *m_io     = nullptr;
    QAudioFormat  m_format;
};

#endif // AUDIO_METER_H
