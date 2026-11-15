// ======================= overlay_window.h =======================
// Lightweight, animated, click-through (except toasts) top-level overlay.
// Used for: toast notifications, the 3-2-1 countdown, camera flash and
// mode-switch dip. Top-level translucent windows render reliably above
// native video surfaces (QVideoWidget), unlike child widgets.
#ifndef OVERLAY_WINDOW_H
#define OVERLAY_WINDOW_H

#include <QWidget>
#include <QColor>
#include <QPointer>
#include <QPropertyAnimation>

class QTimer;
class QMouseEvent;
class QPaintEvent;

class OverlayWindow : public QWidget
{
    Q_OBJECT
    Q_PROPERTY(qreal pulse READ pulse WRITE setPulse)

public:
    enum class Kind { Toast, Countdown, Flash };

    // anchor: the widget the overlay is positioned over (e.g. the video widget)
    explicit OverlayWindow(Kind kind, QWidget *anchor);

    // Bottom-centre notification with a coloured status dot.
    void showToast(const QString &text, const QColor &accent,
                   int durationMs = 3500, bool clickable = false);

    // Big animated number in the centre of the anchor.
    void showCountdown(int value);

    // Full-anchor colour wash. attack = fraction of the duration spent
    // fading IN (0 = start at peak and just fade out).
    void flash(const QColor &color, qreal peakOpacity, int durationMs, qreal attack = 0.15);

    void dismiss();

    qreal pulse() const { return m_pulse; }
    void setPulse(qreal p);

signals:
    void clicked();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    void reposition();
    void fade(qreal to, int ms, bool hideWhenDone);

    Kind                m_kind;
    QPointer<QWidget>   m_anchor;
    QString             m_text;
    QColor              m_accent   = QColor("#4A90E2");
    QColor              m_flash    = Qt::white;
    qreal               m_pulse    = 0.0;
    bool                m_clickable    = false;
    bool                m_hideWhenDone = false;

    QPropertyAnimation *m_fade      = nullptr;
    QPropertyAnimation *m_pulseAnim = nullptr;
    QTimer             *m_hideTimer = nullptr;
};

#endif // OVERLAY_WINDOW_H
