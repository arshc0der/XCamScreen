// ======================= screen_grab.cpp =======================
#include "screen_grab.h"
#include "video_fx.h"                    // fxMakeFrame()

#include <QCursor>
#include <QGuiApplication>
#include <QMediaCaptureSession>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QScreen>
#include <QVideoFrame>
#include <QVideoFrameFormat>
#include <QVideoFrameInput>
#include <QVideoSink>
#include <algorithm>
#include <cmath>

#ifdef Q_OS_WIN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#endif

namespace {
constexpr int kRippleMs = 520;
}

ScreenGrabPipeline::ScreenGrabPipeline(QObject *parent)
    : QObject(parent)
{
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &ScreenGrabPipeline::tick);
}

ScreenGrabPipeline::~ScreenGrabPipeline()
{
    stop();
}

void ScreenGrabPipeline::setFps(int fps)
{
    m_timer.setInterval(qMax(8, 1000 / qBound(5, fps, 60)));
}

void ScreenGrabPipeline::start(QScreen *screen, int fps, QMediaCaptureSession *recordingSession,
                               QVideoSink *previewSink)
{
    stop();
    if (!screen)
        return;
    m_screen       = screen;
    m_recSession   = recordingSession;
    m_previewSink  = previewSink;
    m_ripples.clear();
    m_prevLeft = m_prevRight = m_prevMiddle = false;
    m_active = true;
    m_clock.start();
    setFps(fps);
    m_timer.start();
}

void ScreenGrabPipeline::stop()
{
    m_timer.stop();
    if (m_recSession && m_input)
        m_recSession->setVideoFrameInput(nullptr);
    delete m_input;
    m_input = nullptr;
    m_recSession = nullptr;
    m_previewSink = nullptr;
    m_screen = nullptr;
    m_frameSize = QSize();
    m_active = false;
    m_sending = false;
    m_last = QImage();
}

// ---------------------------------------------------------------
// Click detection (Windows: global button state, works in any application)
// ---------------------------------------------------------------
void ScreenGrabPipeline::addStage(IFrameStage *stage, int order)
{
    removeStage(stage);
    m_stages.append({ order, stage });
    std::stable_sort(m_stages.begin(), m_stages.end(),
                     [](const QPair<int, IFrameStage *> &a, const QPair<int, IFrameStage *> &b) { return a.first < b.first; });
}

void ScreenGrabPipeline::removeStage(IFrameStage *stage)
{
    for (int i = m_stages.size() - 1; i >= 0; --i)
        if (m_stages[i].second == stage)
            m_stages.removeAt(i);
}

void ScreenGrabPipeline::pollButtons(FrameContext &ctx)
{
#ifdef Q_OS_WIN
    const bool l = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    const bool r = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
    const bool m = (GetAsyncKeyState(VK_MBUTTON) & 0x8000) != 0;
    ctx.down[0] = l; ctx.down[1] = r; ctx.down[2] = m;
    ctx.pressed[0] = l && !m_prevLeft;
    ctx.pressed[1] = r && !m_prevRight;
    ctx.pressed[2] = m && !m_prevMiddle;
    m_prevLeft = l; m_prevRight = r; m_prevMiddle = m;
#else
    Q_UNUSED(ctx);
#endif
}

// ---------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------
void ScreenGrabPipeline::drawOverlays(QImage &img, const QPointF &cursor, double scale)
{
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qint64 now = m_clock.elapsed();

    // ---- halo ----
    if (m_options.highlight) {
        const double r = 26.0 * scale;
        p.setPen(QPen(QColor(255, 214, 10, 200), 2.5 * scale));
        p.setBrush(QColor(255, 214, 10, 55));
        p.drawEllipse(cursor, r, r);
    }

    // ---- click ripples ----
    if (m_options.clickEffect) {
        for (int i = m_ripples.size() - 1; i >= 0; --i) {
            const double age = double(now - m_ripples[i].startMs) / kRippleMs;
            if (age >= 1.0) { m_ripples.removeAt(i); continue; }

            const double ease  = 1.0 - std::pow(1.0 - age, 3.0);            // fast start, soft end
            const double r     = (10.0 + ease * m_options.clickSize) * scale;
            const int    alpha = int(255 * (1.0 - age));

            QColor ring = m_options.clickColor;  ring.setAlpha(alpha);
            QColor fill = m_options.clickColor;  fill.setAlpha(int(alpha * 0.28));
            p.setPen(QPen(ring, (5.0 - 3.0 * age) * scale));
            p.setBrush(fill);
            p.drawEllipse(m_ripples[i].pos, r, r);

            // solid centre dot at the moment of the click
            if (age < 0.35) {
                QColor dot = m_options.clickColor; dot.setAlpha(int(255 * (1.0 - age / 0.35)));
                p.setPen(Qt::NoPen);
                p.setBrush(dot);
                p.drawEllipse(m_ripples[i].pos, 8.0 * scale, 8.0 * scale);
            }
        }
    } else {
        m_ripples.clear();
    }

    // ---- cursor arrow ----
    if (m_options.showCursor) {
        QPainterPath arrow;
        arrow.moveTo(0, 0);
        arrow.lineTo(0, 17);
        arrow.lineTo(4.2, 13.2);
        arrow.lineTo(7.0, 19.5);
        arrow.lineTo(9.6, 18.4);
        arrow.lineTo(6.8, 12.2);
        arrow.lineTo(12.0, 12.2);
        arrow.closeSubpath();

        p.save();
        p.translate(cursor);
        p.scale(scale * 1.25, scale * 1.25);
        p.setPen(QPen(Qt::black, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::white);
        p.drawPath(arrow);
        p.restore();
    }
}

// ---------------------------------------------------------------
// One frame
// ---------------------------------------------------------------
void ScreenGrabPipeline::tick()
{
    if (!m_active || !m_screen)
        return;

    const QPixmap pm = m_screen->grabWindow(0);
    if (pm.isNull())
        return;
    QImage img = pm.toImage().convertToFormat(QImage::Format_RGB32);

    // scale down very large screens: keeps the grab fast
    if (img.width() > m_options.maxWidth)
        img = img.scaledToWidth(m_options.maxWidth, Qt::FastTransformation);
    if ((img.width() & 1) || (img.height() & 1))
        img = img.copy(0, 0, img.width() & ~1, img.height() & ~1);

    // cursor position in frame pixels
    const QRect geo = m_screen->geometry();
    const QPoint gp = QCursor::pos(m_screen);
    const double sx = double(img.width())  / geo.width();
    const double sy = double(img.height()) / geo.height();
    const QPointF cursor((gp.x() - geo.x()) * sx, (gp.y() - geo.y()) * sy);
    const bool cursorOnThisScreen = geo.contains(gp);
    const double scale = qMax(0.75, double(img.width()) / 1920.0);    // keep effects visible on any size

    FrameContext ctx;
    ctx.frameSize = img.size();
    ctx.cursor = cursor;
    ctx.cursorOnScreen = cursorOnThisScreen;
    ctx.nowMs = m_clock.elapsed();
    ctx.scale = scale;
    ctx.recordMs = (m_sending && m_time) ? m_time() / 1000 : -1;
    pollButtons(ctx);

    // built-in cursor / click effect (Settings -> Capture) unless the Cursor Studio takes over
    if (m_builtin && cursorOnThisScreen) {
        for (int b = 0; b < 3; ++b)
            if (ctx.pressed[b])
                m_ripples.append({ cursor, ctx.nowMs });
        drawOverlays(img, cursor, scale);
    }
    for (const auto &st : m_stages) {
        st.second->process(img, ctx);
        if (img.size() != ctx.frameSize)
            img = img.scaled(ctx.frameSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);   // stages must keep the size
    }

    m_last = img;
    emit frameReady(img);

    QVideoFrame frame = fxMakeFrame(img);
    if (!frame.isValid())
        return;

    const qint64 ts = (m_sending && m_time) ? m_time() : -1;
    if (ts >= 0) {
        frame.setStartTime(ts);
        frame.setEndTime(ts + qint64(m_timer.interval()) * 1000);
    }

    if (m_previewSink)
        m_previewSink->setVideoFrame(frame);

    if (!m_input && m_recSession) {
        m_frameSize = img.size();
        m_input = new QVideoFrameInput(
            QVideoFrameFormat(m_frameSize, QVideoFrameFormat::pixelFormatFromImageFormat(QImage::Format_RGB32)), this);
        m_recSession->setVideoFrameInput(m_input);
    }
    if (ts >= 0 && m_input && img.size() == m_frameSize)
        m_input->sendVideoFrame(frame);
}
