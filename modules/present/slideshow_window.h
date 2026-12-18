// ======================= slideshow_window.h =======================
// The slideshow itself: fullscreen or windowed, keeps the slide aspect ratio, fade
// transitions, keyboard / mouse navigation, laser pointer, pen, highlighter, notes overlay.
// It is an ordinary window, so screen recordings capture everything you do in it.
#ifndef SLIDESHOW_WINDOW_H
#define SLIDESHOW_WINDOW_H

#include "slide_deck.h"

#include <QColor>
#include <QElapsedTimer>
#include <QImage>
#include <QTimer>
#include <QVector>
#include <QWidget>

class QScreen;

class SlideshowWindow : public QWidget
{
    Q_OBJECT
public:
    enum class Tool { None, Laser, Pen, Highlighter, Eraser };

    explicit SlideshowWindow(QWidget *parent = nullptr);

    void setSlides(const QList<Slide> &slides);
    void start(QScreen *screen, bool fullscreen, bool fade, int firstSlide = 0);
    int  index() const { return m_index; }
    void goTo(int index);

signals:
    void slideChanged(int index);
    void finished();

protected:
    void paintEvent(QPaintEvent *) override;
    void keyPressEvent(QKeyEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void closeEvent(QCloseEvent *e) override;

private:
    struct Mark { QVector<QPointF> pts; QColor color; double width = 4; double alpha = 1; };

    QImage  imageAt(int i);
    QRectF  fitRect(const QImage &img) const;
    void    selectTool(Tool t, const QString &hint);
    void    flash(const QString &text);
    void    eraseNear(const QPointF &norm);

    QList<Slide> m_slides;
    QVector<QVector<Mark>> m_marks;               // per slide, points are normalised to the slide rectangle
    int    m_index = 0, m_prev = -1;
    QImage m_curImg, m_prevImg;
    double m_fade = 1.0;
    bool   m_useFade = true;
    QTimer m_animTimer;
    QElapsedTimer m_clock;
    qint64 m_fadeStart = 0;

    Tool   m_tool = Tool::None;
    bool   m_drawing = false;
    Mark   m_currentMark;
    QPointF m_mouse;
    bool   m_blackout = false, m_whiteout = false, m_showNotes = false;
    QString m_hint;
    qint64 m_hintUntil = 0;
};

#endif // SLIDESHOW_WINDOW_H
