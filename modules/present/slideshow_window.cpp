// ======================= slideshow_window.cpp =======================
#include "slideshow_window.h"

#include <QCloseEvent>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QWheelEvent>

SlideshowWindow::SlideshowWindow(QWidget *parent)
    : QWidget(parent, Qt::Window)
{
    setWindowTitle("Slideshow");
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    m_clock.start();

    m_animTimer.setInterval(16);
    connect(&m_animTimer, &QTimer::timeout, this, [this]{
        const double t = double(m_clock.elapsed() - m_fadeStart) / 320.0;
        m_fade = qMin(1.0, t);
        if (m_fade >= 1.0) {
            m_animTimer.stop();
            m_prevImg = QImage();
        }
        update();
    });
}

void SlideshowWindow::setSlides(const QList<Slide> &slides)
{
    m_slides = slides;
    m_marks.clear();
    m_marks.resize(slides.size());
    m_index = 0;
    m_prev = -1;
    m_curImg = imageAt(0);
}

QImage SlideshowWindow::imageAt(int i)
{
    if (i < 0 || i >= m_slides.size())
        return QImage();
    return QImage(m_slides[i].imagePath);
}

void SlideshowWindow::start(QScreen *screen, bool fullscreen, bool fade, int firstSlide)
{
    m_useFade = fade;
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    m_index = qBound(0, firstSlide, qMax(0, int(m_slides.size()) - 1));
    m_curImg = imageAt(m_index);
    m_prevImg = QImage();
    m_fade = 1.0;
    m_blackout = m_whiteout = m_showNotes = false;
    m_tool = Tool::None;
    setCursor(Qt::ArrowCursor);

    if (fullscreen) {
        setGeometry(screen->geometry());
        showFullScreen();
    } else {
        const QSize s = screen->availableGeometry().size() * 0.72;
        setGeometry(QRect(screen->availableGeometry().center() - QPoint(s.width() / 2, s.height() / 2), s));
        showNormal();
    }
    raise();
    activateWindow();
    setFocus();
    emit slideChanged(m_index);
    update();
}

void SlideshowWindow::goTo(int index)
{
    if (m_slides.isEmpty())
        return;
    index = qBound(0, index, m_slides.size() - 1);
    if (index == m_index)
        return;
    m_prevImg = m_curImg;
    m_prev = m_index;
    m_index = index;
    m_curImg = imageAt(index);
    m_blackout = m_whiteout = false;
    if (m_useFade) {
        m_fade = 0.0;
        m_fadeStart = m_clock.elapsed();
        m_animTimer.start();
    } else {
        m_fade = 1.0;
        m_prevImg = QImage();
    }
    emit slideChanged(m_index);
    update();
}

QRectF SlideshowWindow::fitRect(const QImage &img) const
{
    if (img.isNull())
        return QRectF(rect());
    const QSizeF s = QSizeF(img.size()).scaled(QSizeF(size()), Qt::KeepAspectRatio);     // keeps the original aspect ratio
    return QRectF(QPointF((width() - s.width()) / 2.0, (height() - s.height()) / 2.0), s);
}

void SlideshowWindow::flash(const QString &text)
{
    m_hint = text;
    m_hintUntil = m_clock.elapsed() + 1800;
    QTimer::singleShot(1900, this, [this]{ update(); });
    update();
}

void SlideshowWindow::selectTool(Tool t, const QString &hint)
{
    m_tool = (m_tool == t) ? Tool::None : t;
    setCursor(m_tool == Tool::Laser ? Qt::BlankCursor : (m_tool == Tool::None ? Qt::ArrowCursor : Qt::CrossCursor));
    flash(m_tool == Tool::None ? QString("Pointer off") : hint);
}

void SlideshowWindow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.fillRect(rect(), Qt::black);

    if (m_blackout)
        return;
    if (m_whiteout) {
        p.fillRect(rect(), Qt::white);
    } else {
        if (!m_prevImg.isNull() && m_fade < 1.0) {
            p.setOpacity(1.0 - m_fade);
            p.drawImage(fitRect(m_prevImg), m_prevImg);
        }
        p.setOpacity(m_prevImg.isNull() ? 1.0 : m_fade);
        p.drawImage(fitRect(m_curImg), m_curImg);
        p.setOpacity(1.0);
    }

    // ---- marks (pen / highlighter) on the current slide ----
    const QRectF r = fitRect(m_curImg);
    auto drawMark = [&](const Mark &m) {
        if (m.pts.isEmpty()) return;
        QColor c = m.color; c.setAlphaF(m.alpha);
        QPen pen(c, m.width, Qt::SolidLine, m.alpha < 0.9 ? Qt::FlatCap : Qt::RoundCap, Qt::RoundJoin);
        p.setPen(pen);
        QPainterPath path;
        path.moveTo(r.x() + m.pts[0].x() * r.width(), r.y() + m.pts[0].y() * r.height());
        for (int i = 1; i < m.pts.size(); ++i)
            path.lineTo(r.x() + m.pts[i].x() * r.width(), r.y() + m.pts[i].y() * r.height());
        if (m.pts.size() == 1)
            path.lineTo(path.currentPosition() + QPointF(0.1, 0.1));
        p.drawPath(path);
    };
    if (m_index < m_marks.size())
        for (const Mark &m : m_marks[m_index])
            drawMark(m);
    if (m_drawing)
        drawMark(m_currentMark);

    // ---- laser ----
    if (m_tool == Tool::Laser) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 59, 48, 70));
        p.drawEllipse(m_mouse, 20, 20);
        p.setBrush(QColor(255, 59, 48));
        p.drawEllipse(m_mouse, 7, 7);
        p.setBrush(QColor(255, 255, 255, 220));
        p.drawEllipse(m_mouse, 2.5, 2.5);
    }

    // ---- notes overlay ----
    if (m_showNotes && m_index < m_slides.size()) {
        const QRect nr(0, int(height() * 0.78), width(), int(height() * 0.22));
        p.fillRect(nr, QColor(0, 0, 0, 200));
        p.setPen(Qt::white);
        QFont f = font(); f.setPixelSize(qMax(14, height() / 42)); p.setFont(f);
        const QString notes = m_slides[m_index].notes.isEmpty() ? QString("(no presenter notes for this slide)") : m_slides[m_index].notes;
        p.drawText(nr.adjusted(24, 10, -24, -10), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, notes);
    }

    // ---- slide counter + hint ----
    QFont cf = font(); cf.setPixelSize(13); p.setFont(cf);
    p.setPen(QColor(255, 255, 255, 120));
    p.drawText(rect().adjusted(0, 0, -14, -8), Qt::AlignRight | Qt::AlignBottom,
               QString("%1 / %2").arg(m_index + 1).arg(m_slides.size()));
    if (m_clock.elapsed() < m_hintUntil) {
        const QRect hr(0, 14, width(), 34);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 160));
        const int w = QFontMetrics(cf).horizontalAdvance(m_hint) + 36;
        p.drawRoundedRect(QRect(width() / 2 - w / 2, hr.y(), w, hr.height()), 10, 10);
        p.setPen(Qt::white);
        p.drawText(QRect(width() / 2 - w / 2, hr.y(), w, hr.height()), Qt::AlignCenter, m_hint);
    }
}

void SlideshowWindow::keyPressEvent(QKeyEvent *e)
{
    switch (e->key()) {
    case Qt::Key_Right: case Qt::Key_Down: case Qt::Key_PageDown: case Qt::Key_Space: case Qt::Key_Return: case Qt::Key_Enter:
        if (m_index >= m_slides.size() - 1) flash("End of presentation  (Esc to exit)"); else goTo(m_index + 1);
        break;
    case Qt::Key_Left: case Qt::Key_Up: case Qt::Key_PageUp: case Qt::Key_Backspace:
        goTo(m_index - 1); break;
    case Qt::Key_Home: goTo(0); break;
    case Qt::Key_End:  goTo(m_slides.size() - 1); break;
    case Qt::Key_L: selectTool(Tool::Laser, "Laser pointer"); break;
    case Qt::Key_P: selectTool(Tool::Pen, "Pen  (C = clear)"); break;
    case Qt::Key_H: selectTool(Tool::Highlighter, "Highlighter"); break;
    case Qt::Key_E: selectTool(Tool::Eraser, "Eraser"); break;
    case Qt::Key_C:
        if (m_index < m_marks.size()) m_marks[m_index].clear();
        flash("Annotations cleared"); update(); break;
    case Qt::Key_B: m_blackout = !m_blackout; m_whiteout = false; update(); break;
    case Qt::Key_W: m_whiteout = !m_whiteout; m_blackout = false; update(); break;
    case Qt::Key_N: m_showNotes = !m_showNotes; update(); break;
    case Qt::Key_F: case Qt::Key_F11:
        if (isFullScreen()) showNormal(); else showFullScreen();
        break;
    case Qt::Key_Escape: close(); break;
    default: QWidget::keyPressEvent(e);
    }
}

void SlideshowWindow::eraseNear(const QPointF &norm)
{
    if (m_index >= m_marks.size()) return;
    auto &marks = m_marks[m_index];
    for (int i = marks.size() - 1; i >= 0; --i)
        for (const QPointF &pt : marks[i].pts)
            if (QLineF(pt, norm).length() < 0.02) { marks.removeAt(i); break; }
}

void SlideshowWindow::mousePressEvent(QMouseEvent *e)
{
    m_mouse = e->position();
    if (e->button() == Qt::RightButton) { goTo(m_index - 1); return; }
    if (e->button() != Qt::LeftButton) return;

    if (m_tool == Tool::Pen || m_tool == Tool::Highlighter || m_tool == Tool::Eraser) {
        const QRectF r = fitRect(m_curImg);
        const QPointF n((m_mouse.x() - r.x()) / r.width(), (m_mouse.y() - r.y()) / r.height());
        if (m_tool == Tool::Eraser) { m_drawing = true; eraseNear(n); update(); return; }
        m_currentMark = Mark();
        m_currentMark.color = (m_tool == Tool::Pen) ? QColor("#FF3B30") : QColor("#FFD60A");
        m_currentMark.width = (m_tool == Tool::Pen) ? 4.0 : 22.0;
        m_currentMark.alpha = (m_tool == Tool::Pen) ? 1.0 : 0.35;
        m_currentMark.pts = { n };
        m_drawing = true;
        update();
    } else if (m_tool == Tool::None) {
        if (m_index >= m_slides.size() - 1) flash("End of presentation  (Esc to exit)");
        else goTo(m_index + 1);                                  // click = next slide
    }
}

void SlideshowWindow::mouseMoveEvent(QMouseEvent *e)
{
    m_mouse = e->position();
    if (m_drawing && (e->buttons() & Qt::LeftButton)) {
        const QRectF r = fitRect(m_curImg);
        const QPointF n((m_mouse.x() - r.x()) / r.width(), (m_mouse.y() - r.y()) / r.height());
        if (m_tool == Tool::Eraser) eraseNear(n);
        else m_currentMark.pts.append(n);
    }
    if (m_tool != Tool::None)
        update();
}

void SlideshowWindow::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && m_drawing) {
        m_drawing = false;
        if (m_tool != Tool::Eraser && m_index < m_marks.size())
            m_marks[m_index].append(m_currentMark);
        update();
    }
}

void SlideshowWindow::wheelEvent(QWheelEvent *e)
{
    if (e->angleDelta().y() < 0) goTo(m_index + 1);
    else if (e->angleDelta().y() > 0) goTo(m_index - 1);
}

void SlideshowWindow::closeEvent(QCloseEvent *e)
{
    QWidget::closeEvent(e);
    emit finished();
}
