// ======================= overlay_window.cpp =======================
#include "overlay_window.h"

#include <QPainter>
#include <QMouseEvent>
#include <QTimer>
#include <QFontMetrics>
#include <QEasingCurve>

OverlayWindow::OverlayWindow(Kind kind, QWidget *anchor)
    : QWidget(anchor ? anchor->window() : nullptr,
              Qt::Tool | Qt::FramelessWindowHint |
              Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus)
    , m_kind(kind)
    , m_anchor(anchor)
{
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_ShowWithoutActivating, true);
    if (kind != Kind::Toast)
        setAttribute(Qt::WA_TransparentForMouseEvents, true);

    setWindowOpacity(0.0);

    m_fade = new QPropertyAnimation(this, "windowOpacity", this);
    connect(m_fade, &QPropertyAnimation::finished, this, [this] {
        if (m_hideWhenDone)
            hide();
    });

    m_pulseAnim = new QPropertyAnimation(this, "pulse", this);
    m_pulseAnim->setEasingCurve(QEasingCurve::OutCubic);

    m_hideTimer = new QTimer(this);
    m_hideTimer->setSingleShot(true);
    connect(m_hideTimer, &QTimer::timeout, this, &OverlayWindow::dismiss);
}

void OverlayWindow::setPulse(qreal p)
{
    m_pulse = p;
    update();
}

void OverlayWindow::reposition()
{
    if (!m_anchor)
        return;

    const QPoint topLeft = m_anchor->mapToGlobal(QPoint(0, 0));
    const QRect  r(topLeft, m_anchor->size());

    switch (m_kind) {
    case Kind::Toast:
        move(r.center().x() - width() / 2, r.bottom() - height() - 28);
        break;
    case Kind::Countdown:
        move(r.center().x() - width() / 2, r.center().y() - height() / 2);
        break;
    case Kind::Flash:
        setGeometry(r);
        break;
    }
}

void OverlayWindow::fade(qreal to, int ms, bool hideWhenDone)
{
    m_fade->stop();
    m_hideWhenDone = hideWhenDone;
    m_fade->setDuration(ms);
    m_fade->setStartValue(windowOpacity());
    m_fade->setEndValue(to);
    m_fade->start();
}

void OverlayWindow::dismiss()
{
    m_hideTimer->stop();
    if (!isVisible())
        return;
    fade(0.0, 250, true);
}

// ---------------------------------------------------------------- Toast
void OverlayWindow::showToast(const QString &text, const QColor &accent,
                              int durationMs, bool clickable)
{
    m_accent    = accent;
    m_clickable = clickable;
    setCursor(clickable ? Qt::PointingHandCursor : Qt::ArrowCursor);

    QFont f = font();
    f.setPointSizeF(10.5);
    f.setWeight(QFont::DemiBold);
    setFont(f);

    const QFontMetrics fm(f);
    m_text = fm.elidedText(text, Qt::ElideRight, 560);

    resize(fm.horizontalAdvance(m_text) + 60, 46);
    reposition();

    m_fade->stop();
    setWindowOpacity(0.0);
    show();
    raise();
    fade(1.0, 180, false);

    m_hideTimer->start(durationMs);
}

// ------------------------------------------------------------ Countdown
void OverlayWindow::showCountdown(int value)
{
    m_text   = QString::number(value);
    m_accent = QColor("#4A90E2");

    resize(190, 190);
    reposition();

    m_fade->stop();
    m_hideWhenDone = false;
    setWindowOpacity(1.0);
    show();
    raise();

    m_pulseAnim->stop();
    m_pulseAnim->setDuration(900);
    m_pulseAnim->setStartValue(0.0);
    m_pulseAnim->setEndValue(1.0);
    m_pulseAnim->start();
    update();
}

// ---------------------------------------------------------------- Flash
void OverlayWindow::flash(const QColor &color, qreal peakOpacity, int durationMs, qreal attack)
{
    m_flash = color;
    reposition();

    m_fade->stop();
    m_hideWhenDone = false;
    setWindowOpacity(0.0);
    show();
    raise();

    auto *a = new QPropertyAnimation(this, "windowOpacity");
    a->setDuration(durationMs);
    a->setKeyValueAt(0.0, attack > 0.0 ? 0.0 : peakOpacity);
    if (attack > 0.0)
        a->setKeyValueAt(attack, peakOpacity);
    a->setKeyValueAt(1.0, 0.0);
    connect(a, &QPropertyAnimation::finished, this, &QWidget::hide);
    a->start(QAbstractAnimation::DeleteWhenStopped);
}

// ---------------------------------------------------------------- Paint
void OverlayWindow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    switch (m_kind) {
    case Kind::Toast: {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(24, 26, 30, 238));
        p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 12, 12);

        p.setBrush(m_accent);
        p.drawEllipse(QPointF(24, height() / 2.0), 5, 5);

        p.setPen(QColor("#F2F2F2"));
        p.drawText(QRect(42, 0, width() - 54, height()),
                   Qt::AlignVCenter | Qt::AlignLeft, m_text);
        break;
    }
    case Kind::Countdown: {
        const QPointF c(width() / 2.0, height() / 2.0);

        p.setPen(Qt::NoPen);
        p.setBrush(QColor(16, 18, 22, 205));
        p.drawEllipse(c, 70, 70);

        // expanding ring
        QColor ring = m_accent;
        ring.setAlphaF(qBound(0.0, 1.0 - m_pulse, 1.0));
        p.setPen(QPen(ring, 4));
        p.setBrush(Qt::NoBrush);
        const qreal rad = 70 + 20 * m_pulse;
        p.drawEllipse(c, rad, rad);

        // static ring
        p.setPen(QPen(m_accent, 3));
        p.drawEllipse(c, 70, 70);

        QFont f = font();
        f.setPointSize(60);
        f.setBold(true);
        p.setFont(f);
        p.setPen(Qt::white);
        p.drawText(rect(), Qt::AlignCenter, m_text);
        break;
    }
    case Kind::Flash:
        p.fillRect(rect(), m_flash);
        break;
    }
}

void OverlayWindow::mousePressEvent(QMouseEvent *event)
{
    if (m_kind == Kind::Toast && m_clickable && event->button() == Qt::LeftButton) {
        emit clicked();
        dismiss();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}
