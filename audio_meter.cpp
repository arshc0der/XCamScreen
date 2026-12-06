// ======================= audio_meter.cpp =======================
#include "audio_meter.h"
#include "theme.h"

#include <QAudioSource>
#include <QIODevice>
#include <QPainter>
#include <QTimer>
#include <QtMath>
#include <cmath>

// ---------------------------------------------------------------
// AudioMeterBar
// ---------------------------------------------------------------
AudioMeterBar::AudioMeterBar(QWidget *parent)
    : QWidget(parent)
{
    setMinimumHeight(14);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    m_timer = new QTimer(this);
    m_timer->setInterval(33);
    connect(m_timer, &QTimer::timeout, this, &AudioMeterBar::decay);
    m_timer->start();

    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this]{ update(); });
}

void AudioMeterBar::setLevel(float level)
{
    level = qBound(0.0f, level, 1.0f);
    if (level > m_level)
        m_level = level;                 // fast attack, slow release (see decay())
    if (level >= m_peak) {
        m_peak = level;
        m_peakHold = 30;                 // ~1 s
    }
    update();
}

void AudioMeterBar::setMuted(bool muted)
{
    m_muted = muted;
    if (muted) { m_level = 0; m_peak = 0; }
    update();
}

void AudioMeterBar::decay()
{
    bool changed = false;
    if (m_level > 0.0f) { m_level = qMax(0.0f, m_level - 0.025f); changed = true; }
    if (m_peakHold > 0) { --m_peakHold; }
    else if (m_peak > 0.0f) { m_peak = qMax(0.0f, m_peak - 0.015f); changed = true; }
    if (changed)
        update();
}

void AudioMeterBar::paintEvent(QPaintEvent *)
{
    const auto &c = ThemeManager::instance().colors();

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, false);

    const QRect r = rect().adjusted(0, 2, 0, -2);
    p.fillRect(r, c.control);
    p.setPen(c.border);
    p.drawRect(r.adjusted(0, 0, -1, -1));

    const int w = r.width() - 2;
    const int h = r.height() - 2;
    const QColor green("#34C759"), amber("#FF9F0A"), red("#FF3B30");

    // Segment colours by level: green < 70%, amber < 90%, red above
    const int filled = qRound(m_level * w);
    const int x0 = r.left() + 1, y0 = r.top() + 1;
    const int greenEnd = qRound(0.70 * w), amberEnd = qRound(0.90 * w);

    p.fillRect(x0, y0, qMin(filled, greenEnd), h, m_muted ? c.textDim : green);
    if (filled > greenEnd)
        p.fillRect(x0 + greenEnd, y0, qMin(filled, amberEnd) - greenEnd, h, amber);
    if (filled > amberEnd)
        p.fillRect(x0 + amberEnd, y0, filled - amberEnd, h, red);

    // Peak hold marker
    if (m_peak > 0.01f) {
        const int px = x0 + qMin(w - 2, qRound(m_peak * w));
        p.fillRect(px, y0, 2, h, c.text);
    }
}

// ---------------------------------------------------------------
// AudioLevelMonitor
// ---------------------------------------------------------------
AudioLevelMonitor::AudioLevelMonitor(QObject *parent)
    : QObject(parent)
{
}

AudioLevelMonitor::~AudioLevelMonitor()
{
    stop();
}

void AudioLevelMonitor::stop()
{
    if (m_source) {
        m_source->stop();
        m_source->deleteLater();
        m_source = nullptr;
    }
    m_io = nullptr;
    emit levelChanged(0.0f);
}

void AudioLevelMonitor::start(const QAudioDevice &device)
{
    stop();
    if (device.isNull())
        return;

    m_format = device.preferredFormat();
    m_source = new QAudioSource(device, m_format, this);
    m_io = m_source->start();            // pull mode: we read from the returned device
    if (!m_io) {
        m_source->deleteLater();
        m_source = nullptr;
        return;
    }
    connect(m_io, &QIODevice::readyRead, this, &AudioLevelMonitor::onReadyRead);
}

void AudioLevelMonitor::onReadyRead()
{
    if (!m_io)
        return;
    const QByteArray data = m_io->readAll();
    if (data.isEmpty())
        return;

    float peak = 0.0f;
    switch (m_format.sampleFormat()) {
    case QAudioFormat::UInt8: {
        const auto *s = reinterpret_cast<const quint8 *>(data.constData());
        for (int i = 0, n = data.size(); i < n; ++i)
            peak = qMax(peak, qAbs((int(s[i]) - 128) / 128.0f));
        break;
    }
    case QAudioFormat::Int16: {
        const auto *s = reinterpret_cast<const qint16 *>(data.constData());
        for (int i = 0, n = data.size() / int(sizeof(qint16)); i < n; ++i)
            peak = qMax(peak, qAbs(s[i] / 32768.0f));
        break;
    }
    case QAudioFormat::Int32: {
        const auto *s = reinterpret_cast<const qint32 *>(data.constData());
        for (int i = 0, n = data.size() / int(sizeof(qint32)); i < n; ++i)
            peak = qMax(peak, qAbs(float(s[i]) / 2147483648.0f));
        break;
    }
    case QAudioFormat::Float: {
        const auto *s = reinterpret_cast<const float *>(data.constData());
        for (int i = 0, n = data.size() / int(sizeof(float)); i < n; ++i)
            peak = qMax(peak, qAbs(s[i]));
        break;
    }
    default:
        return;
    }

    // Map -60 dB .. 0 dB to 0 .. 1
    const float db = 20.0f * std::log10(qMax(peak, 1e-5f));
    emit levelChanged(qBound(0.0f, (db + 60.0f) / 60.0f, 1.0f));
}
