// ======================= pip_float_window.cpp =======================
#include "pip_float_window.h"

#include <QVideoWidget>
#include <QVBoxLayout>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QRegion>
#include <QtGlobal>

PipFloatWindow::PipFloatWindow(QWidget *parent)
    : QWidget(parent,
              Qt::Tool | Qt::FramelessWindowHint |
              Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus)
{
    setAttribute(Qt::WA_ShowWithoutActivating, true);
    setCursor(Qt::SizeAllCursor);
    setToolTip("Drag to move  •  Scroll to resize  •  Double-click: square / circle");

    m_videoWidget = new QVideoWidget(this);
    m_videoWidget->setAspectRatioMode(Qt::KeepAspectRatioByExpanding); // fill the bubble, no black bars

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_videoWidget);

    resize(260, 146);
}

QVideoWidget *PipFloatWindow::videoWidget() const
{
    return m_videoWidget;
}

void PipFloatWindow::setCircleShape(bool enabled)
{
    m_circle = enabled;
    if (m_circle) {
        const int d = qMax(width(), height());
        resize(d, d);               // circle needs a 1:1 box
    }
    applyShape();
}

void PipFloatWindow::applyShape()
{
    if (m_circle)
        setMask(QRegion(rect(), QRegion::Ellipse));
    else
        clearMask();
}

void PipFloatWindow::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragOffset = event->globalPosition().toPoint() - frameGeometry().topLeft();
        event->accept();
    }
}

void PipFloatWindow::mouseMoveEvent(QMouseEvent *event)
{
    if (event->buttons() & Qt::LeftButton) {
        move(event->globalPosition().toPoint() - m_dragOffset);
        event->accept();
    }
}

void PipFloatWindow::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        setCircleShape(!m_circle);
        if (!m_circle)
            resize(width(), width() * 9 / 16);
        event->accept();
    }
}

void PipFloatWindow::wheelEvent(QWheelEvent *event)
{
    const int step  = event->angleDelta().y() > 0 ? 24 : -24;
    const int newW  = qBound(140, width() + step, 900);
    const int newH  = m_circle ? newW : newW * 9 / 16;
    resize(newW, newH);
    event->accept();
}

void PipFloatWindow::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    applyShape();
}
