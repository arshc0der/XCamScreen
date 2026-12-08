// ======================= video_fx.cpp =======================
#include "video_fx.h"

#include <QCamera>
#include <QCameraDevice>
#include <QFileInfo>
#include <QLinearGradient>
#include <QMediaCaptureSession>
#include <QPair>
#include <initializer_list>
#include <QPainter>
#include <QRadialGradient>
#include <QRandomGenerator>
#include <QVideoFrame>
#include <QVideoFrameFormat>
#include <QVideoFrameInput>
#include <QVideoSink>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace {

inline int   clampi(int v, int lo, int hi)       { return v < lo ? lo : (v > hi ? hi : v); }
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// separable box blur on an 8-bit image
void boxBlur(QImage &img, int r)
{
    const int w = img.width(), h = img.height(), n = 2 * r + 1;
    QImage tmp(w, h, QImage::Format_Grayscale8);
    for (int y = 0; y < h; ++y) {
        const uchar *s = img.constScanLine(y);
        uchar *d = tmp.scanLine(y);
        for (int x = 0; x < w; ++x) {
            int sum = 0;
            for (int k = -r; k <= r; ++k) sum += s[clampi(x + k, 0, w - 1)];
            d[x] = uchar(sum / n);
        }
    }
    for (int y = 0; y < h; ++y) {
        uchar *d = img.scanLine(y);
        for (int x = 0; x < w; ++x) {
            int sum = 0;
            for (int k = -r; k <= r; ++k) sum += tmp.constScanLine(clampi(y + k, 0, h - 1))[x];
            d[x] = uchar(sum / n);
        }
    }
}

} // namespace

QVideoFrame fxMakeFrame(const QImage &source)
{
    QImage img = source;
    QVideoFrameFormat::PixelFormat pf = QVideoFrameFormat::pixelFormatFromImageFormat(img.format());
    if (pf == QVideoFrameFormat::Format_Invalid) {
        img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        pf  = QVideoFrameFormat::pixelFormatFromImageFormat(img.format());
    }
    if (pf == QVideoFrameFormat::Format_Invalid)
        return QVideoFrame();

    QVideoFrame frame{ QVideoFrameFormat(img.size(), pf) };
    if (!frame.map(QVideoFrame::WriteOnly))
        return QVideoFrame();
    const int rowBytes = qMin(img.bytesPerLine(), frame.bytesPerLine(0));
    for (int y = 0; y < img.height(); ++y)
        std::memcpy(frame.bits(0) + qsizetype(y) * frame.bytesPerLine(0), img.constScanLine(y), size_t(rowBytes));
    frame.unmap();
    return frame;
}

// ---------------------------------------------------------------
// Generated backgrounds
// ---------------------------------------------------------------
QStringList fxPresetNames()
{
    return { "Studio dark", "Ocean", "Sunset", "Forest", "Soft office",
             "Starry night", "Clean white", "Tech grid", "Warm studio", "Slate" };
}

QImage fxMakePreset(int index, const QSize &size)
{
    QImage img(size, QImage::Format_RGB32);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    const int w = size.width(), h = size.height();

    auto linear = [&](std::initializer_list<QPair<qreal, const char *>> stops, QPointF a, QPointF b) {
        QLinearGradient g(a, b);
        for (const auto &s : stops) g.setColorAt(s.first, QColor(s.second));
        p.fillRect(img.rect(), g);
    };

    switch (index) {
    case 0: {                                       // Studio dark
        QRadialGradient g(w * 0.5, h * 0.45, qMax(w, h) * 0.7);
        g.setColorAt(0.0, QColor("#3A3F47"));
        g.setColorAt(1.0, QColor("#0C0D10"));
        p.fillRect(img.rect(), g);
        break;
    }
    case 1:  linear({ {0.0, "#0F4C81"}, {1.0, "#1BC5BD"} }, QPointF(0, 0), QPointF(0, h)); break;           // Ocean
    case 2:  linear({ {0.0, "#FF7E5F"}, {0.5, "#FEB47B"}, {1.0, "#6A3093"} }, QPointF(0, 0), QPointF(0, h)); break; // Sunset
    case 3:  linear({ {0.0, "#134E5E"}, {1.0, "#71B280"} }, QPointF(0, 0), QPointF(w, h)); break;           // Forest
    case 4: {                                       // Soft office (blurred shelves)
        QImage small(64, 36, QImage::Format_RGB32);
        small.fill(QColor("#E8EAED"));
        QPainter sp(&small);
        const char *tones[] = { "#C9CED6", "#B8A99A", "#9FB4C7", "#D9C7A8", "#A9B8A3", "#C4B5C9" };
        for (int row = 0; row < 3; ++row)
            for (int i = 0; i < 9; ++i) {
                sp.fillRect(4 + i * 6 + (row % 2) * 2, 5 + row * 10, 5, 8, QColor(tones[(i + row * 2) % 6]));
            }
        sp.fillRect(0, 33, 64, 3, QColor("#B9BEC6"));
        sp.end();
        p.end();
        return small.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
    }
    case 5: {                                       // Starry night
        linear({ {0.0, "#05070F"}, {1.0, "#1B2845"} }, QPointF(0, 0), QPointF(0, h));
        QRandomGenerator rng(42);
        for (int i = 0; i < 160; ++i) {
            const qreal x = rng.bounded(w), y = rng.bounded(h);
            const qreal r = 0.6 + rng.bounded(100) / 100.0 * (qMax(w, h) / 600.0);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, 90 + rng.bounded(150)));
            p.drawEllipse(QPointF(x, y), r, r);
        }
        break;
    }
    case 6:  linear({ {0.0, "#F5F7FA"}, {1.0, "#E3E8EE"} }, QPointF(0, 0), QPointF(0, h)); break;           // Clean white
    case 7: {                                       // Tech grid
        p.fillRect(img.rect(), QColor("#0A1020"));
        QPen pen(QColor(0, 200, 255, 60), qMax(1.0, w / 900.0));
        p.setPen(pen);
        const int step = qMax(16, w / 20);
        for (int x = 0; x < w; x += step) p.drawLine(x, 0, x, h);
        for (int y = 0; y < h; y += step) p.drawLine(0, y, w, y);
        break;
    }
    case 8:  linear({ {0.0, "#FFB88C"}, {1.0, "#DE6262"} }, QPointF(0, 0), QPointF(w, h)); break;           // Warm studio
    default: linear({ {0.0, "#2C3E50"}, {1.0, "#4CA1AF"} }, QPointF(0, 0), QPointF(w, h)); break;           // Slate
    }
    p.end();
    return img;
}

// ---------------------------------------------------------------
// Worker
// ---------------------------------------------------------------
QImage VideoFxProcessor::computeMask(const QImage &small, const FxSettings &s, bool captureReference)
{
    const int w = small.width(), h = small.height();
    QImage mask(w, h, QImage::Format_Grayscale8);
    const float sens = s.sensitivity / 100.0f, soft = s.softness / 100.0f;

    if (s.key == FxSettings::Key::Learned) {
        if (captureReference)
            m_reference = small.copy();
        if (captureReference || m_reference.size() != small.size()) {
            if (!captureReference)
                m_reference = QImage();
            m_prevMask = QImage();
            mask.fill(255);                         // no reference yet: show everything
            return mask;
        }

        const float t  = 20.0f + sens * 140.0f;     // colour distance treated as "same as background"
        const float sw = 10.0f + soft * 90.0f;
        for (int y = 0; y < h; ++y) {
            const QRgb *a = reinterpret_cast<const QRgb *>(small.constScanLine(y));
            const QRgb *b = reinterpret_cast<const QRgb *>(m_reference.constScanLine(y));
            uchar *m = mask.scanLine(y);
            for (int x = 0; x < w; ++x) {
                const int d = std::abs(qRed(a[x]) - qRed(b[x])) + std::abs(qGreen(a[x]) - qGreen(b[x]))
                              + std::abs(qBlue(a[x]) - qBlue(b[x]));
                m[x] = uchar(clampf((d - (t - sw * 0.5f)) / sw, 0.0f, 1.0f) * 255.0f);
            }
        }
        // fill small holes, smooth, then sharpen the edge again
        boxBlur(mask, 2);
        boxBlur(mask, 2);
        for (int y = 0; y < h; ++y) {
            uchar *m = mask.scanLine(y);
            for (int x = 0; x < w; ++x)
                m[x] = uchar(clampi((int(m[x]) - 90) * 255 / 75, 0, 255));
        }
        // temporal smoothing (less flicker)
        if (m_prevMask.size() == mask.size()) {
            for (int y = 0; y < h; ++y) {
                uchar *m = mask.scanLine(y);
                const uchar *pv = m_prevMask.constScanLine(y);
                for (int x = 0; x < w; ++x)
                    m[x] = uchar((int(m[x]) + int(pv[x])) / 2);
            }
        }
        m_prevMask = mask;
        return mask;
    }

    // ---- chroma key ----
    const bool green = (s.key == FxSettings::Key::Green);
    const float t  = 70.0f - sens * 62.0f;
    const float sw = 8.0f + soft * 60.0f;
    for (int y = 0; y < h; ++y) {
        const QRgb *a = reinterpret_cast<const QRgb *>(small.constScanLine(y));
        uchar *m = mask.scanLine(y);
        for (int x = 0; x < w; ++x) {
            const int r = qRed(a[x]), g = qGreen(a[x]), b = qBlue(a[x]);
            const int key = green ? g - std::max(r, b) : b - std::max(r, g);
            const float bgAmount = clampf((key - (t - sw * 0.5f)) / sw, 0.0f, 1.0f);
            m[x] = uchar((1.0f - bgAmount) * 255.0f);
        }
    }
    boxBlur(mask, 1);
    return mask;
}

QImage VideoFxProcessor::backgroundFor(const FxSettings &s, const QImage &src)
{
    const QSize sz = src.size();
    const QString size = QString("%1x%2").arg(sz.width()).arg(sz.height());

    switch (s.background) {
    case FxSettings::Background::Blur: {
        const int factor = int(6 + s.blur * 0.6f);
        const int tw = qMax(8, sz.width() / factor);
        const QImage tiny = src.scaledToWidth(tw, Qt::SmoothTransformation);
        return tiny.scaled(sz, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
    }
    case FxSettings::Background::Color: {
        const QString key = "c|" + s.color.name() + "|" + size;
        if (key != m_bgKey) { m_bg = QImage(sz, QImage::Format_RGB32); m_bg.fill(s.color); m_bgKey = key; }
        return m_bg;
    }
    case FxSettings::Background::Preset: {
        const QString key = QString("p|%1|").arg(s.preset) + size;
        if (key != m_bgKey) { m_bg = fxMakePreset(s.preset, sz).convertToFormat(QImage::Format_RGB32); m_bgKey = key; }
        return m_bg;
    }
    case FxSettings::Background::Image: {
        const QString key = "i|" + s.imagePath + "|" + size;
        if (key != m_bgKey) {
            QImage img(s.imagePath);
            if (img.isNull()) {
                m_bg = QImage(sz, QImage::Format_RGB32);
                m_bg.fill(Qt::black);
            } else {
                img = img.scaled(sz, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);   // "cover"
                const QPoint tl((img.width() - sz.width()) / 2, (img.height() - sz.height()) / 2);
                m_bg = img.copy(QRect(tl, sz)).convertToFormat(QImage::Format_RGB32);
            }
            m_bgKey = key;
        }
        return m_bg;
    }
    default:
        return src;
    }
}

void VideoFxProcessor::process(const QImage &frame, const FxSettings &s, bool captureReference)
{
    QImage src = frame.convertToFormat(QImage::Format_RGB32);
    if (src.isNull())
        return;

    // work size: never larger than the chosen quality, always even (video encoders need that)
    if (s.limitSize && src.width() > s.quality)
        src = src.scaledToWidth(s.quality, Qt::SmoothTransformation);
    if ((src.width() & 1) || (src.height() & 1))
        src = src.copy(0, 0, src.width() & ~1, src.height() & ~1);

    if (s.mirror)
        src = src.mirrored(true, false);
    if (s.mirror != m_lastMirror) {                  // a learned background no longer lines up
        m_reference = QImage();
        m_prevMask  = QImage();
        m_lastMirror = s.mirror;
    }

    QImage out = src;

    // ---- background replacement ----
    if (s.background != FxSettings::Background::Off) {
        const QImage small = src.scaledToWidth(qMin(320, src.width()), Qt::FastTransformation);
        QImage mask = computeMask(small, s, captureReference)
                          .scaled(src.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                          .convertToFormat(QImage::Format_Grayscale8);
        const QImage bg = backgroundFor(s, src).convertToFormat(QImage::Format_RGB32);

        out = QImage(src.size(), QImage::Format_RGB32);
        for (int y = 0; y < out.height(); ++y) {
            const QRgb *f = reinterpret_cast<const QRgb *>(src.constScanLine(y));
            const QRgb *b = reinterpret_cast<const QRgb *>(bg.constScanLine(y));
            const uchar *m = mask.constScanLine(y);
            QRgb *o = reinterpret_cast<QRgb *>(out.scanLine(y));
            for (int x = 0; x < out.width(); ++x) {
                const int a = m[x];
                if (a == 255)      o[x] = f[x];
                else if (a == 0)   o[x] = b[x];
                else {
                    const int ia = 255 - a;
                    o[x] = qRgb((qRed(f[x]) * a + qRed(b[x]) * ia) / 255,
                                (qGreen(f[x]) * a + qGreen(b[x]) * ia) / 255,
                                (qBlue(f[x]) * a + qBlue(b[x]) * ia) / 255);
                }
            }
        }
    }

    // ---- filters ----
    if (s.filtersActive()) {
        uchar lut[256];
        const float cf = (100 + s.contrast) / 100.0f;
        for (int v = 0; v < 256; ++v)
            lut[v] = uchar(clampi(int((v - 128) * cf + 128 + s.brightness * 1.28f), 0, 255));
        const float sat = (100 + s.saturation) / 100.0f;

        out.detach();
        for (int y = 0; y < out.height(); ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(out.scanLine(y));
            for (int x = 0; x < out.width(); ++x) {
                int r = lut[qRed(line[x])], g = lut[qGreen(line[x])], b = lut[qBlue(line[x])];
                const int gray = (r * 77 + g * 150 + b * 29) >> 8;
                if (s.saturation) {
                    r = clampi(int(gray + (r - gray) * sat), 0, 255);
                    g = clampi(int(gray + (g - gray) * sat), 0, 255);
                    b = clampi(int(gray + (b - gray) * sat), 0, 255);
                }
                switch (s.look) {
                case 1: r = g = b = gray; break;
                case 2: {
                    const int nr = std::min(255, (r * 393 + g * 769 + b * 189) >> 10);
                    const int ng = std::min(255, (r * 349 + g * 686 + b * 168) >> 10);
                    const int nb = std::min(255, (r * 272 + g * 534 + b * 131) >> 10);
                    r = nr; g = ng; b = nb;
                    break;
                }
                case 3: r = std::min(255, r + 14); b = std::max(0, b - 14); break;
                case 4: r = std::max(0, r - 14); b = std::min(255, b + 14); break;
                default: break;
                }
                line[x] = qRgb(r, g, b);
            }
        }
    }

    emit processed(out);
}

// ---------------------------------------------------------------
// Pipeline
// ---------------------------------------------------------------
VideoFxPipeline::VideoFxPipeline(QObject *parent)
    : QObject(parent)
{
    qRegisterMetaType<FxSettings>("FxSettings");
    qRegisterMetaType<QImage>("QImage");

    m_worker = new VideoFxProcessor;
    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(this, &VideoFxPipeline::requestProcess, m_worker, &VideoFxProcessor::process, Qt::QueuedConnection);
    connect(m_worker, &VideoFxProcessor::processed, this, &VideoFxPipeline::onProcessed, Qt::QueuedConnection);
    m_thread.start();

    m_session = new QMediaCaptureSession(this);
    m_sink    = new QVideoSink(this);
    connect(m_sink, &QVideoSink::videoFrameChanged, this, &VideoFxPipeline::onSourceFrame);
}

VideoFxPipeline::~VideoFxPipeline()
{
    stop();
    m_thread.quit();
    m_thread.wait(3000);
}

QCamera *VideoFxPipeline::startCamera(const QCameraDevice &device, QMediaCaptureSession *recordingSession,
                                      QVideoSink *previewSink)
{
    stop();
    m_recSession   = recordingSession;
    m_previewSink  = previewSink;
    m_camera       = new QCamera(device, this);
    m_session->setCamera(m_camera);
    m_session->setVideoSink(m_sink);
    m_active       = true;
    return m_camera;
}

void VideoFxPipeline::startExternal(QMediaCaptureSession *recordingSession, QVideoSink *previewSink)
{
    stop();
    m_recSession  = recordingSession;
    m_previewSink = previewSink;
    m_active      = true;                    // no QCamera: frames arrive through pushFrame()
}

void VideoFxPipeline::pushFrame(const QVideoFrame &frame)
{
    if (m_active && m_sink)
        m_sink->setVideoFrame(frame);        // -> onSourceFrame()
}

void VideoFxPipeline::stop()
{
    if (m_camera)
        m_camera->stop();
    if (m_session) {
        m_session->setCamera(nullptr);
        m_session->setVideoSink(nullptr);
    }
    delete m_camera;
    m_camera = nullptr;

    if (m_recSession && m_input)
        m_recSession->setVideoFrameInput(nullptr);
    delete m_input;
    m_input = nullptr;

    m_recSession  = nullptr;
    m_previewSink = nullptr;
    m_frameSize   = QSize();
    m_busy        = false;
    m_sending     = false;
    m_active      = false;
}

void VideoFxPipeline::onSourceFrame(const QVideoFrame &frame)
{
    if (!m_active || m_busy)
        return;                                  // drop frames while the worker is busy
    const QImage img = frame.toImage();
    if (img.isNull())
        return;

    m_busy = true;
    const bool ref = m_refRequested;
    m_refRequested = false;
    emit requestProcess(img, m_settings, ref);
}

void VideoFxPipeline::onProcessed(const QImage &img)
{
    m_busy = false;
    if (!m_active || img.isNull())
        return;

    emit frameProcessed(img);

    QVideoFrame frame = fxMakeFrame(img);
    if (!frame.isValid())
        return;

    const qint64 ts = (m_sending && m_time) ? m_time() : -1;
    if (ts >= 0) {
        frame.setStartTime(ts);
        frame.setEndTime(ts + 33333);
    }

    if (m_previewSink)
        m_previewSink->setVideoFrame(frame);

    // recorder input is created once the output size is known
    if (!m_input && m_recSession) {
        m_frameSize = img.size();
        m_input = new QVideoFrameInput(
            QVideoFrameFormat(m_frameSize, QVideoFrameFormat::pixelFormatFromImageFormat(QImage::Format_RGB32)), this);
        m_recSession->setVideoFrameInput(m_input);
    }

    if (ts >= 0 && m_input && img.size() == m_frameSize)
        m_input->sendVideoFrame(frame);
}
