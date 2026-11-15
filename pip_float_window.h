// ======================= pip_float_window.h =======================
#ifndef PIP_FLOAT_WINDOW_H
#define PIP_FLOAT_WINDOW_H

#include <QWidget>
#include <QPoint>

class QVideoWidget;
class QMouseEvent;
class QResizeEvent;
class QWheelEvent;

// Frameless, always-on-top camera bubble.
//   * drag with left mouse button
//   * mouse wheel = resize (keeps 16:9, or 1:1 in circle mode)
//   * double-click = toggle square / circle
// It lives on the desktop, so the screen recorder captures it - this is how
// the webcam ends up inside a Cam + Screen recording.
class PipFloatWindow : public QWidget
{
    Q_OBJECT
public:
    explicit PipFloatWindow(QWidget *parent = nullptr);

    QVideoWidget *videoWidget() const;
    void setCircleShape(bool enabled);
    bool isCircle() const { return m_circle; }

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void applyShape();

    QVideoWidget *m_videoWidget = nullptr;
    QPoint        m_dragOffset;
    bool          m_circle = false;
};

#endif // PIP_FLOAT_WINDOW_H
