// ======================= animated_svg_icon.cpp =======================
#include "animated_svg_icon.h"

#include <QPainter>
#include <QPixmap>
#include <QtMath>
#include <cmath>

// ---------------------------------------------------------------
// Clock
// ---------------------------------------------------------------
AnimationClock &AnimationClock::instance()
{
    static AnimationClock c;
    return c;
}

AnimationClock::AnimationClock()
{
    m_clock.start();
    m_timer.setInterval(33);
    m_timer.setTimerType(Qt::CoarseTimer);
    connect(&m_timer, &QTimer::timeout, this, &AnimationClock::tick);
    m_timer.start();
}

// ---------------------------------------------------------------
// Icon
// ---------------------------------------------------------------
AnimatedSvgIcon::AnimatedSvgIcon(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_TranslucentBackground, true);
    setMinimumSize(24, 24);
    connect(&AnimationClock::instance(), &AnimationClock::tick, this, [this]{
        if (m_animated && isVisible())
            update();
    });
}

void AnimatedSvgIcon::setIcon(const QString &svgPath, const QList<LayerAnim> &animation)
{
    m_renderer.load(svgPath);
    m_anim = animation;
    update();
}

namespace {
double fract(double v) { return v - std::floor(v); }
double smooth(double a, double b, double x)
{
    const double t = qBound(0.0, (x - a) / (b - a), 1.0);
    return t * t * (3.0 - 2.0 * t);
}
}

void AnimatedSvgIcon::paintIcon(QPainter &p, QSvgRenderer &renderer, const QList<LayerAnim> &animation,
                                const QRectF &target, qint64 time)
{
    if (!renderer.isValid())
        return;

    const QSizeF vb = renderer.viewBoxF().size();
    if (vb.isEmpty())
        return;
    const double s = qMin(target.width() / vb.width(), target.height() / vb.height());
    const QPointF origin(target.x() + (target.width() - vb.width() * s) / 2.0,
                         target.y() + (target.height() - vb.height() * s) / 2.0);

    auto toWidget = [&](double x, double y) { return QPointF(origin.x() + x * s, origin.y() + y * s); };

    // all layers l0, l1, l2 ... in order
    for (int i = 0; i < 64; ++i) {
        const QString id = QString("l%1").arg(i);
        if (!renderer.elementExists(id))
            break;

        // find the animation for this layer (if any)
        const LayerAnim *a = nullptr;
        for (const LayerAnim &la : animation)
            if (la.id == id) { a = &la; break; }

        const QRectF nat = renderer.boundsOnElement(id);
        const QRectF dst(toWidget(nat.x(), nat.y()), QSizeF(nat.width() * s, nat.height() * s));

        p.save();
        double opacity = 1.0;
        if (a) {
            const double ph = fract(double(time) / a->period + a->phase);
            const double w  = 2.0 * M_PI * ph;
            const QPointF pivot = toWidget(a->px, a->py);

            switch (a->type) {
            case LayerAnim::Type::Pulse: {
                const double k = 1.0 + a->amp * std::sin(w);
                p.translate(pivot); p.scale(k, k); p.translate(-pivot);
                break;
            }
            case LayerAnim::Type::FloatY:
                p.translate(0, a->amp * s * std::sin(w));
                break;
            case LayerAnim::Type::FloatX:
                p.translate(a->amp * s * std::sin(w), 0);
                break;
            case LayerAnim::Type::Wiggle:
                p.translate(pivot); p.rotate(a->amp * std::sin(w)); p.translate(-pivot);
                break;
            case LayerAnim::Type::Rotate:
                p.translate(pivot); p.rotate(360.0 * ph); p.translate(-pivot);
                break;
            case LayerAnim::Type::Blink:
                opacity = 0.2 + 0.8 * smooth(0.0, 1.0, 0.5 + 0.5 * std::sin(w));
                break;
            case LayerAnim::Type::Reveal:                 // fade in, hold, fade out
                opacity = smooth(0.0, 0.15, ph) * (1.0 - smooth(0.85, 1.0, ph));
                break;
            case LayerAnim::Type::BarY: {                 // equaliser bar growing from its base
                const double k = 0.3 + a->amp * (0.5 + 0.5 * std::sin(w));
                p.translate(pivot); p.scale(1.0, k); p.translate(-pivot);
                break;
            }
            case LayerAnim::Type::Ring: {                 // expanding, fading ring
                const double k = 0.35 + a->amp * ph;
                p.translate(pivot); p.scale(k, k); p.translate(-pivot);
                opacity = 1.0 - ph;
                break;
            }
            case LayerAnim::Type::Orbit:
                p.translate(a->amp * s * std::cos(w), a->amp2 * s * std::sin(w));
                break;
            case LayerAnim::Type::Scroll:
                p.translate(0, -a->amp * s * ph);
                break;
            case LayerAnim::Type::SlideX:
                p.translate(a->amp * s * (0.5 - 0.5 * std::cos(w)), 0);
                break;
            }
            if (!a->clip.isNull())
                p.setClipRect(QRectF(toWidget(a->clip.x(), a->clip.y()), QSizeF(a->clip.width() * s, a->clip.height() * s)));
        }
        p.setOpacity(opacity);
        renderer.render(&p, id, dst);
        p.restore();
    }
}

void AnimatedSvgIcon::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    const qint64 t = m_animated ? qint64(double(AnimationClock::instance().ms()) * m_speed) : 600;
    QRectF area(rect());
    if (m_tile.isValid()) {
        p.setPen(Qt::NoPen);
        p.setBrush(m_tile);
        p.drawRoundedRect(area, area.width() * 0.22, area.width() * 0.22);
        area.adjust(area.width() * 0.1, area.height() * 0.1, -area.width() * 0.1, -area.height() * 0.1);
    }
    paintIcon(p, m_renderer, m_anim, area, t);
}

QPixmap AnimatedSvgIcon::snapshot(const QString &svgPath, const QList<LayerAnim> &animation,
                                  const QSize &size, qint64 time)
{
    QSvgRenderer r(svgPath);
    QPixmap pm(size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    paintIcon(p, r, animation, QRectF(QPointF(0, 0), QSizeF(size)), time);
    return pm;
}
