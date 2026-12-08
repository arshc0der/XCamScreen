// ======================= preview_overlay.cpp =======================
#include "preview_overlay.h"

#include <QEvent>
#include <QPainter>
#include <QPen>

PreviewOverlay::PreviewOverlay(QWidget *anchor)
    : QWidget(anchor ? anchor->window() : nullptr,
              Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus | Qt::WindowTransparentForInput)
    , m_anchor(anchor)
{
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_ShowWithoutActivating, true);
    setAttribute(Qt::WA_TransparentForMouseEvents, true);

    if (m_anchor) {
        m_anchor->installEventFilter(this);
        m_anchor->window()->installEventFilter(this);
    }
}

void PreviewOverlay::setVideoSize(const QSize &size)
{
    if (size == m_videoSize || !size.isValid())
        return;
    m_videoSize = size;
    update();
}

void PreviewOverlay::setFaces(const QList<QRectF> &faces)
{
    m_faces = faces;
    sync();
    update();
}

void PreviewOverlay::setAccent(const QColor &color) { m_accent = color; update(); }
void PreviewOverlay::setShowFaces(bool on)    { m_showFaces = on; sync(); update(); }
void PreviewOverlay::setShowThirds(bool on)   { m_thirds    = on; sync(); update(); }
void PreviewOverlay::setShowCenter(bool on)   { m_center    = on; sync(); update(); }
void PreviewOverlay::setShowSafeArea(bool on) { m_safe      = on; sync(); update(); }

void PreviewOverlay::sync()
{
    if (!m_anchor)
        return;

    const bool wantVisible = (m_showFaces || m_thirds || m_center || m_safe)
                             && m_anchor->isVisible()
                             && !m_anchor->window()->isMinimized();
    if (!wantVisible) {
        hide();
        return;
    }
    setGeometry(QRect(m_anchor->mapToGlobal(QPoint(0, 0)), m_anchor->size()));
    if (!isVisible())
        show();
}

bool PreviewOverlay::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::Move:
    case QEvent::Resize:
    case QEvent::Show:
    case QEvent::Hide:
    case QEvent::WindowStateChange:
        if (watched == m_anchor || (m_anchor && watched == m_anchor->window()))
            sync();
        break;
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}

QRect PreviewOverlay::videoRect() const
{
    if (!m_videoSize.isValid())
        return rect();
    const QSize s = m_videoSize.scaled(size(), Qt::KeepAspectRatio);
    return QRect(QPoint((width() - s.width()) / 2, (height() - s.height()) / 2), s);
}

void PreviewOverlay::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRect vr = videoRect();

    // ---- guides ----
    if (m_thirds) {
        p.setPen(QPen(QColor(255, 255, 255, 110), 1));
        for (int i = 1; i <= 2; ++i) {
            const int x = vr.left() + vr.width()  * i / 3;
            const int y = vr.top()  + vr.height() * i / 3;
            p.drawLine(x, vr.top(), x, vr.bottom());
            p.drawLine(vr.left(), y, vr.right(), y);
        }
    }
    if (m_center) {
        p.setPen(QPen(QColor(255, 255, 255, 150), 1));
        const QPoint c = vr.center();
        p.drawLine(c.x() - 14, c.y(), c.x() + 14, c.y());
        p.drawLine(c.x(), c.y() - 14, c.x(), c.y() + 14);
        p.drawEllipse(c, 5, 5);
    }
    if (m_safe) {
        QPen dash(QColor(255, 204, 0, 170), 1, Qt::DashLine);
        p.setPen(dash);
        p.drawRect(QRectF(vr.x() + vr.width() * 0.05, vr.y() + vr.height() * 0.05, vr.width() * 0.90, vr.height() * 0.90));
        dash.setColor(QColor(255, 255, 255, 140));
        p.setPen(dash);
        p.drawRect(QRectF(vr.x() + vr.width() * 0.10, vr.y() + vr.height() * 0.10, vr.width() * 0.80, vr.height() * 0.80));
    }

    // ---- face boxes ----
    if (m_showFaces) {
        int n = 0;
        QFont f = font();
        f.setPointSizeF(9.0);
        f.setBold(true);
        p.setFont(f);
        for (const QRectF &fr : m_faces) {
            ++n;
            const QRectF box(vr.x() + fr.x() * vr.width(),  vr.y() + fr.y() * vr.height(),
                             fr.width() * vr.width(),       fr.height() * vr.height());

            QColor fill = m_accent; fill.setAlpha(34);
            p.setPen(Qt::NoPen);
            p.setBrush(fill);
            p.drawRoundedRect(box, 6, 6);

            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(m_accent, 2.5, Qt::SolidLine, Qt::RoundCap));
            const qreal L = qMin(box.width(), box.height()) * 0.22;      // corner brackets
            p.drawLine(box.topLeft(),     box.topLeft()     + QPointF(L, 0));
            p.drawLine(box.topLeft(),     box.topLeft()     + QPointF(0, L));
            p.drawLine(box.topRight(),    box.topRight()    + QPointF(-L, 0));
            p.drawLine(box.topRight(),    box.topRight()    + QPointF(0, L));
            p.drawLine(box.bottomLeft(),  box.bottomLeft()  + QPointF(L, 0));
            p.drawLine(box.bottomLeft(),  box.bottomLeft()  + QPointF(0, -L));
            p.drawLine(box.bottomRight(), box.bottomRight() + QPointF(-L, 0));
            p.drawLine(box.bottomRight(), box.bottomRight() + QPointF(0, -L));

            const QString label = QString("Face %1").arg(n);
            const QFontMetrics fm(f);
            const QRectF tag(box.left(), box.top() - fm.height() - 8, fm.horizontalAdvance(label) + 16, fm.height() + 6);
            p.setPen(Qt::NoPen);
            p.setBrush(m_accent);
            p.drawRoundedRect(tag, 4, 4);
            p.setPen(Qt::white);
            p.drawText(tag, Qt::AlignCenter, label);
        }
    }
}
