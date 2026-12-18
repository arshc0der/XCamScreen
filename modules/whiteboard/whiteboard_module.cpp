// ======================= whiteboard_module.cpp =======================
#include "whiteboard_module.h"
#include "../core/capture_exclusion.h"
#include "../core/global_hotkeys.h"
#include "../core/module_window.h"

#include <QApplication>
#include <QButtonGroup>
#include <QColorDialog>
#include <QDateTime>
#include <QDir>
#include <QFormLayout>
#include <QGroupBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeyEvent>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QMouseEvent>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPainterPath>
#include <QPair>
#include <QPdfWriter>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QSlider>
#include <QThread>
#include <QToolButton>
#include <cmath>

using namespace WB;

// ===============================================================
// Strokes
// ===============================================================
QRectF WB::Stroke::bounds() const
{
    if (points.isEmpty())
        return QRectF();
    qreal minX = points[0].x(), maxX = minX, minY = points[0].y(), maxY = minY;
    for (const QPointF &p : points) {
        minX = qMin(minX, p.x()); maxX = qMax(maxX, p.x());
        minY = qMin(minY, p.y()); maxY = qMax(maxY, p.y());
    }
    QRectF r(QPointF(minX, minY), QPointF(maxX, maxY));
    if (tool == Tool::Text) {
        const qreal fs = width * 4 + 10;
        const QStringList lines = text.split('\n');
        int longest = 0;
        for (const QString &l : lines) longest = qMax(longest, int(l.size()));
        r.setSize(QSizeF(longest * fs * 0.6, lines.size() * fs * 1.3));
    }
    return r.adjusted(-width, -width, width, width);
}

void WB::drawStroke(QPainter &p, const Stroke &s, qreal alphaMul)
{
    if (s.points.isEmpty())
        return;

    QColor c = s.color;
    c.setAlphaF(qBound(0.0, s.opacity * alphaMul, 1.0));
    QPen pen(c, s.width, Qt::SolidLine, s.tool == Tool::Highlighter ? Qt::FlatCap : Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    switch (s.tool) {
    case Tool::Pen:
    case Tool::Highlighter: {
        if (s.points.size() == 1) {
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawEllipse(s.points[0], s.width / 2, s.width / 2);
            break;
        }
        QPainterPath path(s.points[0]);
        for (int i = 1; i < s.points.size(); ++i) {
            const QPointF mid = (s.points[i - 1] + s.points[i]) / 2.0;
            path.quadTo(s.points[i - 1], mid);
        }
        path.lineTo(s.points.last());
        p.drawPath(path);
        break;
    }
    case Tool::Line:
        if (s.points.size() >= 2) p.drawLine(s.points[0], s.points[1]);
        break;
    case Tool::Arrow:
        if (s.points.size() >= 2) {
            const QPointF a = s.points[0], b = s.points[1];
            p.drawLine(a, b);
            const double ang = std::atan2(b.y() - a.y(), b.x() - a.x());
            const double len = qMax(14.0, s.width * 3.5);
            const QPointF h1(b.x() - len * std::cos(ang - 0.45), b.y() - len * std::sin(ang - 0.45));
            const QPointF h2(b.x() - len * std::cos(ang + 0.45), b.y() - len * std::sin(ang + 0.45));
            p.drawLine(b, h1);
            p.drawLine(b, h2);
        }
        break;
    case Tool::Rect:
        if (s.points.size() >= 2) p.drawRect(QRectF(s.points[0], s.points[1]).normalized());
        break;
    case Tool::Ellipse:
        if (s.points.size() >= 2) p.drawEllipse(QRectF(s.points[0], s.points[1]).normalized());
        break;
    case Tool::Text: {
        QFont f = p.font();
        f.setPixelSize(int(s.width * 4 + 10));
        f.setBold(true);
        p.setFont(f);
        p.setPen(c);
        p.drawText(QRectF(s.points[0], QSizeF(3000, 3000)), Qt::AlignLeft | Qt::AlignTop, s.text);
        break;
    }
    default: break;
    }
}

// ===============================================================
// Overlay
// ===============================================================
BoardOverlay::BoardOverlay(QWidget *parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint)
{
    setAttribute(Qt::WA_TranslucentBackground, true);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    m_pages.append(Page());
    m_clock.start();

    m_timer.setInterval(30);
    connect(&m_timer, &QTimer::timeout, this, [this]{
        const qint64 now = m_clock.elapsed();
        bool changed = false;
        if (m_temporary) {                                   // temporary ink fades after ~3 s
            QVector<Stroke> &st = page().strokes;
            for (int i = st.size() - 1; i >= 0; --i)
                if (now - st[i].born > 3300) { st.removeAt(i); changed = true; }
            changed = changed || !st.isEmpty();
        }
        while (!m_laserTrail.isEmpty() && now - m_laserTrail.first().second > 450) {
            m_laserTrail.removeFirst();
            changed = true;
        }
        if (changed || !m_laserTrail.isEmpty())
            update();
    });
    m_timer.start();
}

void BoardOverlay::setTemporary(bool on)
{
    m_temporary = on;
    update();
}

void BoardOverlay::setTool(Tool t)
{
    m_tool = t;
    m_laserActive = (t == Tool::Laser);
    setCursor(t == Tool::Eraser ? Qt::PointingHandCursor : (t == Tool::Text ? Qt::IBeamCursor : Qt::CrossCursor));
    applyInteractFlag();
    emit stateChanged();
}

void BoardOverlay::applyInteractFlag()
{
    const bool want = (m_tool == Tool::Interact);
    if (windowFlags().testFlag(Qt::WindowTransparentForInput) != want) {
        const bool vis = isVisible();
        setWindowFlag(Qt::WindowTransparentForInput, want);
        if (vis)
            show();
    }
}

void BoardOverlay::pushUndo()
{
    Page &pg = page();
    pg.undo.append(pg.strokes);
    if (pg.undo.size() > 100)
        pg.undo.removeFirst();
    pg.redo.clear();
}

void BoardOverlay::undo()
{
    Page &pg = page();
    if (pg.undo.isEmpty()) return;
    pg.redo.append(pg.strokes);
    pg.strokes = pg.undo.takeLast();
    update();
}

void BoardOverlay::redo()
{
    Page &pg = page();
    if (pg.redo.isEmpty()) return;
    pg.undo.append(pg.strokes);
    pg.strokes = pg.redo.takeLast();
    update();
}

void BoardOverlay::clearPage()
{
    if (page().strokes.isEmpty()) return;
    pushUndo();
    page().strokes.clear();
    update();
}

void BoardOverlay::newPage()
{
    Page pg;
    pg.bg = page().bg == Background::Frozen ? Background::White : page().bg;
    m_pages.insert(m_page + 1, pg);
    m_page++;
    update();
    emit stateChanged();
}

void BoardOverlay::gotoPage(int index)
{
    m_page = qBound(0, index, m_pages.size() - 1);
    update();
    emit stateChanged();
}

void BoardOverlay::setBackground(Background bg)
{
    if (bg == Background::Frozen && m_screen) {
        // hide ourselves for a moment so the snapshot shows the real screen
        setWindowOpacity(0.0);
        QCoreApplication::processEvents();
        QThread::msleep(100);
        page().frozen = m_screen->grabWindow(0).toImage();
        setWindowOpacity(1.0);
    }
    page().bg = bg;
    update();
    emit stateChanged();
}

void BoardOverlay::openOnScreenAt(const QPoint &globalPos)
{
    m_screen = QGuiApplication::screenAt(globalPos);
    if (!m_screen)
        m_screen = QGuiApplication::primaryScreen();
    setGeometry(m_screen->geometry());
    show();
    raise();
    activateWindow();
    setFocus();
    emit stateChanged();
}

void BoardOverlay::closeBoard()
{
    hide();
}

void BoardOverlay::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const Page &pg = m_pages[m_page];

    switch (pg.bg) {
    case Background::Transparent: p.fillRect(rect(), QColor(0, 0, 0, 1)); break;      // alpha 1 keeps the window clickable
    case Background::Frozen:      p.drawImage(rect(), pg.frozen); break;
    case Background::White:       p.fillRect(rect(), QColor("#FFFFFF")); break;
    case Background::Black:       p.fillRect(rect(), QColor("#111111")); break;
    case Background::Green:       p.fillRect(rect(), QColor("#1F5C3A")); break;
    }

    const qint64 now = m_clock.elapsed();
    for (const Stroke &s : pg.strokes) {
        qreal a = 1.0;
        if (m_temporary) {
            const qint64 age = now - s.born;
            a = age < 2500 ? 1.0 : qMax(0.0, 1.0 - double(age - 2500) / 800.0);
        }
        drawStroke(p, s, a);
    }
    if (m_drawing)
        drawStroke(p, m_current);

    // laser pointer
    if (m_laserActive) {
        for (const auto &pt : m_laserTrail) {
            const double k = 1.0 - double(now - pt.second) / 450.0;
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 59, 48, int(150 * qMax(0.0, k))));
            p.drawEllipse(pt.first, 7 * k + 2, 7 * k + 2);
        }
        p.setBrush(QColor(255, 59, 48, 70));
        p.drawEllipse(m_laser, 16, 16);
        p.setBrush(QColor(255, 59, 48));
        p.drawEllipse(m_laser, 6, 6);
        p.setBrush(QColor(255, 255, 255, 230));
        p.drawEllipse(m_laser, 2.2, 2.2);
    }
}

void BoardOverlay::eraseAt(const QPointF &pos)
{
    const qreal r = qMax(10, m_width * 2);
    QVector<Stroke> &st = page().strokes;
    bool pushed = false;
    for (int i = st.size() - 1; i >= 0; --i) {
        const Stroke &s = st[i];
        bool hit = false;
        if (s.tool == Tool::Pen || s.tool == Tool::Highlighter) {
            for (const QPointF &pt : s.points)
                if (QLineF(pt, pos).length() <= r + s.width / 2) { hit = true; break; }
        } else if (s.tool == Tool::Rect || s.tool == Tool::Ellipse) {
            const QRectF b = s.bounds().adjusted(-r, -r, r, r);
            hit = b.contains(pos) && !s.bounds().adjusted(r + s.width, r + s.width, -r - s.width, -r - s.width).contains(pos);
        } else {
            hit = s.bounds().adjusted(-r, -r, r, r).contains(pos);
        }
        if (hit) {
            if (!pushed) { pushUndo(); pushed = true; }
            st.removeAt(i);
        }
    }
    if (pushed)
        update();
}

void BoardOverlay::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton || m_tool == Tool::Interact)
        return;
    const QPointF pos = e->position();

    if (m_tool == Tool::Laser) {
        m_laser = pos;
        return;
    }
    if (m_tool == Tool::Eraser) {
        eraseAt(pos);
        m_drawing = true;                          // keeps erasing while dragging
        return;
    }
    if (m_tool == Tool::Text) {
        bool ok = false;
        const QString text = QInputDialog::getMultiLineText(this, "Text", "Text to write:", QString(), &ok);
        if (ok && !text.trimmed().isEmpty()) {
            pushUndo();
            Stroke s;
            s.tool = Tool::Text; s.color = m_color; s.width = m_width; s.opacity = m_opacity;
            s.points = { pos }; s.text = text; s.born = m_clock.elapsed();
            page().strokes.append(s);
            update();
        }
        return;
    }

    m_current = Stroke();
    m_current.tool = m_tool;
    m_current.color = m_color;
    m_current.width = (m_tool == Tool::Highlighter) ? m_width * 2.5 : m_width;
    m_current.opacity = (m_tool == Tool::Highlighter) ? m_opacity * 0.4 : m_opacity;
    m_current.born = m_clock.elapsed();
    m_current.points = { pos };
    if (m_tool == Tool::Line || m_tool == Tool::Arrow || m_tool == Tool::Rect || m_tool == Tool::Ellipse)
        m_current.points.append(pos);
    m_drawing = true;
    update();
}

void BoardOverlay::mouseMoveEvent(QMouseEvent *e)
{
    const QPointF pos = e->position();
    if (m_tool == Tool::Laser) {
        m_laser = pos;
        m_laserTrail.append({ pos, m_clock.elapsed() });
        update();
        return;
    }
    if (!m_drawing || !(e->buttons() & Qt::LeftButton))
        return;

    if (m_tool == Tool::Eraser) {
        eraseAt(pos);
    } else if (m_tool == Tool::Pen || m_tool == Tool::Highlighter) {
        m_current.points.append(pos);
    } else if (m_current.points.size() >= 2) {
        m_current.points[1] = pos;
    }
    update();
}

void BoardOverlay::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton || !m_drawing)
        return;
    m_drawing = false;
    if (m_tool != Tool::Eraser && !m_current.points.isEmpty()) {
        pushUndo();
        page().strokes.append(m_current);
    }
    m_current = Stroke();
    update();
}

void BoardOverlay::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Escape)                      closeBoard();
    else if (e->matches(QKeySequence::Undo))            undo();
    else if (e->matches(QKeySequence::Redo))            redo();
    else if (e->key() == Qt::Key_Delete)                clearPage();
    else QWidget::keyPressEvent(e);
}

QImage BoardOverlay::renderPage(int index, bool withBackground)
{
    const Page &pg = m_pages[index];
    QImage img(size(), QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    if (withBackground) {
        switch (pg.bg) {
        case Background::Transparent: p.fillRect(img.rect(), QColor("#FFFFFF")); break;   // PDFs / PNGs with a white sheet
        case Background::Frozen:      p.drawImage(img.rect(), pg.frozen); break;
        case Background::White:       p.fillRect(img.rect(), QColor("#FFFFFF")); break;
        case Background::Black:       p.fillRect(img.rect(), QColor("#111111")); break;
        case Background::Green:       p.fillRect(img.rect(), QColor("#1F5C3A")); break;
        }
    }
    for (const Stroke &s : pg.strokes)
        drawStroke(p, s);
    return img;
}

bool BoardOverlay::saveCurrentPng(const QString &path)
{
    const bool transparent = (page().bg == Background::Transparent);
    return renderPage(m_page, !transparent).save(path, "PNG");        // transparent board -> transparent PNG
}

bool BoardOverlay::saveAllPdf(const QString &path)
{
    QPdfWriter pdf(path);
    pdf.setPageSize(QPageSize(QPageSize::A4));
    pdf.setPageOrientation(QPageLayout::Landscape);
    pdf.setResolution(150);
    QPainter pp(&pdf);
    if (!pp.isActive())
        return false;
    for (int i = 0; i < m_pages.size(); ++i) {
        if (i > 0)
            pdf.newPage();
        const QImage img = renderPage(i, true);
        const QRect target = pp.viewport();
        const QSize s = img.size().scaled(target.size(), Qt::KeepAspectRatio);
        pp.drawImage(QRect(QPoint((target.width() - s.width()) / 2, (target.height() - s.height()) / 2), s), img);
    }
    return true;
}

// ===============================================================
// Toolbar
// ===============================================================
namespace {
QIcon toolIcon(const QString &kind)
{
    QPixmap pm(30, 30);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    QPen pen(QColor("#E8EEF8"), 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    if (kind == "pen")          { p.drawLine(8, 22, 20, 10); p.drawLine(20, 10, 23, 13); p.drawLine(23, 13, 11, 25); p.drawLine(8, 22, 6, 26); p.drawLine(6, 26, 11, 25); }
    else if (kind == "marker")  { p.setBrush(QColor(255, 214, 10, 200)); p.setPen(Qt::NoPen); p.drawRoundedRect(QRectF(6, 9, 18, 12), 3, 3); p.setPen(pen); p.drawLine(7, 25, 23, 25); }
    else if (kind == "eraser")  { p.setBrush(QColor(255, 143, 184, 220)); p.save(); p.translate(15, 15); p.rotate(-35); p.drawRoundedRect(QRectF(-10, -6, 20, 12), 3, 3); p.restore(); }
    else if (kind == "line")    { p.drawLine(6, 24, 24, 6); }
    else if (kind == "arrow")   { p.drawLine(6, 24, 23, 7); p.drawLine(23, 7, 15, 8); p.drawLine(23, 7, 22, 15); }
    else if (kind == "rect")    { p.drawRoundedRect(QRectF(6, 8, 18, 14), 2, 2); }
    else if (kind == "ellipse") { p.drawEllipse(QRectF(6, 7, 18, 16)); }
    else if (kind == "text")    { QFont f; f.setPixelSize(22); f.setBold(true); p.setFont(f); p.drawText(QRect(0, 0, 30, 30), Qt::AlignCenter, "T"); }
    else if (kind == "laser")   { p.setPen(Qt::NoPen); p.setBrush(QColor(255, 59, 48, 90)); p.drawEllipse(QPointF(15, 15), 11, 11); p.setBrush(QColor("#FF3B30")); p.drawEllipse(QPointF(15, 15), 5, 5); }
    else if (kind == "hand")    { p.drawLine(15, 6, 15, 17); p.drawLine(11, 10, 11, 18); p.drawLine(19, 9, 19, 17); p.drawLine(23, 13, 23, 19); p.drawArc(QRectF(8, 14, 16, 14), 200 * 16, 140 * 16); }
    else if (kind == "undo")    { p.drawArc(QRectF(7, 8, 16, 14), 20 * 16, 200 * 16); p.drawLine(7, 12, 7, 6); p.drawLine(7, 12, 13, 12); }
    else if (kind == "redo")    { p.drawArc(QRectF(7, 8, 16, 14), -40 * 16, 200 * 16); p.drawLine(23, 12, 23, 6); p.drawLine(23, 12, 17, 12); }
    else if (kind == "trash")   { p.drawRect(QRectF(9, 11, 12, 13)); p.drawLine(7, 9, 23, 9); p.drawLine(12, 9, 12, 6); p.drawLine(18, 9, 18, 6); }
    else if (kind == "clear")   { p.drawLine(8, 8, 22, 22); p.drawLine(22, 8, 8, 22); }
    else if (kind == "plus")    { p.drawLine(15, 8, 15, 22); p.drawLine(8, 15, 22, 15); }
    else if (kind == "prev")    { p.drawLine(18, 8, 11, 15); p.drawLine(11, 15, 18, 22); }
    else if (kind == "next")    { p.drawLine(12, 8, 19, 15); p.drawLine(19, 15, 12, 22); }
    else if (kind == "png")     { p.drawRect(QRectF(6, 7, 18, 16)); p.drawLine(6, 20, 12, 14); p.drawLine(12, 14, 17, 19); p.drawLine(17, 19, 24, 12); }
    else if (kind == "pdf")     { p.drawRect(QRectF(8, 5, 14, 20)); p.drawLine(11, 12, 19, 12); p.drawLine(11, 16, 19, 16); p.drawLine(11, 20, 16, 20); }
    else if (kind == "freeze")  { p.drawLine(15, 5, 15, 25); p.drawLine(6, 10, 24, 20); p.drawLine(24, 10, 6, 20); }
    else if (kind == "white")   { p.setBrush(QColor("#FFFFFF")); p.drawRoundedRect(QRectF(6, 7, 18, 16), 3, 3); }
    else if (kind == "black")   { p.setBrush(QColor("#111111")); p.drawRoundedRect(QRectF(6, 7, 18, 16), 3, 3); }
    else if (kind == "glass")   { p.drawRoundedRect(QRectF(6, 7, 18, 16), 3, 3); p.setPen(QPen(QColor("#E8EEF8"), 1.4, Qt::DashLine)); p.drawLine(8, 22, 22, 8); }
    else if (kind == "timer")   { p.drawEllipse(QRectF(6, 7, 18, 18)); p.drawLine(15, 16, 15, 11); p.drawLine(15, 16, 19, 18); }
    else if (kind == "close")   { p.setPen(QPen(QColor("#FF6B6B"), 2.6, Qt::SolidLine, Qt::RoundCap)); p.drawLine(9, 9, 21, 21); p.drawLine(21, 9, 9, 21); }
    return QIcon(pm);
}
}

BoardToolbar::BoardToolbar(BoardOverlay *overlay, QWidget *parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint), m_overlay(overlay)
{
    setAttribute(Qt::WA_TranslucentBackground, true);
    setStyleSheet(
        "QToolButton { background: transparent; border: none; border-radius: 8px; padding: 4px; }"
        "QToolButton:hover { background: rgba(255,255,255,0.12); }"
        "QToolButton:checked { background: rgba(74,144,226,0.65); }"
        "QLabel { color: #E8EEF8; }"
        "QSlider::groove:horizontal { height: 4px; background: #3A4258; border-radius: 2px; }"
        "QSlider::handle:horizontal { background: #E8EEF8; width: 12px; margin: -5px 0; border-radius: 6px; }"
        "QSlider::sub-page:horizontal { background: #4A90E2; border-radius: 2px; }");

    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(12, 8, 12, 8);
    row->setSpacing(3);

    auto sep = [&]{ auto *l = new QLabel("|"); l->setStyleSheet("color: #3A4258;"); row->addWidget(l); };

    m_tools = new QButtonGroup(this);
    m_tools->setExclusive(true);
    struct T { const char *icon; Tool tool; const char *tip; };
    const T tools[] = {
        { "hand", Tool::Interact, "Use the desktop (click through)" },
        { "pen", Tool::Pen, "Pen" }, { "marker", Tool::Highlighter, "Highlighter" }, { "eraser", Tool::Eraser, "Eraser" },
    };
    for (const T &t : tools) {
        QToolButton *b = makeButton(toolIcon(t.icon), t.tip, true);
        m_tools->addButton(b, int(t.tool));
        row->addWidget(b);
        connect(b, &QToolButton::clicked, this, [this, t]{ m_overlay->setTool(t.tool); });
        if (t.tool == Tool::Pen) b->setChecked(true);
    }
    sep();
    const T shapes[] = {
        { "line", Tool::Line, "Line" }, { "arrow", Tool::Arrow, "Arrow" }, { "rect", Tool::Rect, "Rectangle" },
        { "ellipse", Tool::Ellipse, "Circle / ellipse" }, { "text", Tool::Text, "Text" }, { "laser", Tool::Laser, "Laser pointer" },
    };
    for (const T &t : shapes) {
        QToolButton *b = makeButton(toolIcon(t.icon), t.tip, true);
        m_tools->addButton(b, int(t.tool));
        row->addWidget(b);
        connect(b, &QToolButton::clicked, this, [this, t]{ m_overlay->setTool(t.tool); });
    }
    sep();

    // colours
    const char *colors[] = { "#FF3B30", "#FF9F0A", "#FFD60A", "#34C759", "#0A84FF", "#AF52DE", "#FFFFFF", "#111111" };
    for (const char *hex : colors) {
        auto *b = new QToolButton;
        b->setFixedSize(22, 22);
        b->setStyleSheet(QString("QToolButton { background: %1; border: 2px solid #3A4258; border-radius: 11px; }"
                                 "QToolButton:hover { border-color: white; }").arg(hex));
        connect(b, &QToolButton::clicked, this, [this, hex]{ m_overlay->setColor(QColor(hex)); });
        row->addWidget(b);
    }
    auto *custom = makeButton(toolIcon("plus"), "Custom color");
    connect(custom, &QToolButton::clicked, this, [this]{
        const QColor c = QColorDialog::getColor(m_overlay->color(), this, "Pen color");
        if (c.isValid()) m_overlay->setColor(c);
    });
    row->addWidget(custom);

    auto *width = new QSlider(Qt::Horizontal);
    width->setRange(1, 40); width->setValue(5); width->setFixedWidth(80); width->setToolTip("Thickness");
    connect(width, &QSlider::valueChanged, this, [this](int v){ m_overlay->setWidth(v); });
    auto *opac = new QSlider(Qt::Horizontal);
    opac->setRange(10, 100); opac->setValue(100); opac->setFixedWidth(70); opac->setToolTip("Opacity");
    connect(opac, &QSlider::valueChanged, this, [this](int v){ m_overlay->setOpacity(v); });
    row->addWidget(width);
    row->addWidget(opac);
    sep();

    auto *undo = makeButton(toolIcon("undo"), "Undo (Ctrl+Z)");
    auto *redo = makeButton(toolIcon("redo"), "Redo (Ctrl+Y)");
    auto *clear = makeButton(toolIcon("trash"), "Clear this page");
    connect(undo,  &QToolButton::clicked, this, [this]{ m_overlay->undo(); });
    connect(redo,  &QToolButton::clicked, this, [this]{ m_overlay->redo(); });
    connect(clear, &QToolButton::clicked, this, [this]{ m_overlay->clearPage(); });
    row->addWidget(undo); row->addWidget(redo); row->addWidget(clear);
    sep();

    // backgrounds
    struct B { const char *icon; Background bg; const char *tip; };
    const B bgs[] = {
        { "glass", Background::Transparent, "Draw over the desktop" },
        { "freeze", Background::Frozen, "Freeze the screen" },
        { "white", Background::White, "White board" },
        { "black", Background::Black, "Black board" },
    };
    for (const B &b : bgs) {
        QToolButton *btn = makeButton(toolIcon(b.icon), b.tip);
        connect(btn, &QToolButton::clicked, this, [this, b]{ m_overlay->setBackground(b.bg); });
        row->addWidget(btn);
    }
    auto *temp = makeButton(toolIcon("timer"), "Temporary ink (fades after 3 s)", true);
    connect(temp, &QToolButton::toggled, this, [this](bool on){ m_overlay->setTemporary(on); });
    row->addWidget(temp);
    sep();

    // pages
    auto *prev = makeButton(toolIcon("prev"), "Previous page");
    auto *next = makeButton(toolIcon("next"), "Next page");
    auto *add  = makeButton(toolIcon("plus"), "New page");
    m_pageLabel = new QLabel("1 / 1");
    connect(prev, &QToolButton::clicked, this, [this]{ m_overlay->gotoPage(m_overlay->pageIndex() - 1); });
    connect(next, &QToolButton::clicked, this, [this]{ m_overlay->gotoPage(m_overlay->pageIndex() + 1); });
    connect(add,  &QToolButton::clicked, this, [this]{ m_overlay->newPage(); });
    row->addWidget(prev); row->addWidget(m_pageLabel); row->addWidget(next); row->addWidget(add);
    sep();

    auto *png = makeButton(toolIcon("png"), "Save this page as PNG");
    auto *pdf = makeButton(toolIcon("pdf"), "Save all pages as PDF");
    auto *close = makeButton(toolIcon("close"), "Close the whiteboard (Esc)");
    connect(png, &QToolButton::clicked, this, [this]{
        const QString f = QDir(StudioHost::instance().outputDir()).filePath(
            QString("Whiteboard_%1.png").arg(QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss")));
        StudioHost::instance().toast(m_overlay->saveCurrentPng(f) ? "Saved " + f : QString("Could not save the PNG"), 1);
    });
    connect(pdf, &QToolButton::clicked, this, [this]{
        const QString f = QDir(StudioHost::instance().outputDir()).filePath(
            QString("Whiteboard_%1.pdf").arg(QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss")));
        StudioHost::instance().toast(m_overlay->saveAllPdf(f) ? "Saved " + f : QString("Could not save the PDF"), 1);
    });
    connect(close, &QToolButton::clicked, this, [this]{ m_overlay->closeBoard(); hide(); });
    row->addWidget(png); row->addWidget(pdf); row->addWidget(close);

    connect(m_overlay, &BoardOverlay::stateChanged, this, &BoardToolbar::refresh);
}

QToolButton *BoardToolbar::makeButton(const QIcon &icon, const QString &tip, bool checkable)
{
    auto *b = new QToolButton;
    b->setIcon(icon);
    b->setIconSize(QSize(26, 26));
    b->setToolTip(tip);
    b->setCheckable(checkable);
    b->setAutoRaise(true);
    return b;
}

void BoardToolbar::refresh()
{
    m_pageLabel->setText(QString("%1 / %2").arg(m_overlay->pageIndex() + 1).arg(m_overlay->pageCount()));
    if (QAbstractButton *b = m_tools->button(int(m_overlay->tool())))
        b->setChecked(true);
}

void BoardToolbar::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    excludeFromCapture(this, true);              // the toolbar never appears in recordings
}

void BoardToolbar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(QColor("#3A4258"), 1));
    p.setBrush(QColor(21, 26, 36, 240));
    p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 14, 14);
}

void BoardToolbar::mousePressEvent(QMouseEvent *e)
{
    m_dragStart = e->globalPosition().toPoint();
    m_winStart = pos();
}

void BoardToolbar::mouseMoveEvent(QMouseEvent *e)
{
    if (e->buttons() & Qt::LeftButton)
        move(m_winStart + e->globalPosition().toPoint() - m_dragStart);
}

// ===============================================================
// Module
// ===============================================================
QList<LayerAnim> WhiteboardModule::animation() const
{
    return {
        { "l1", LayerAnim::Type::Reveal, 1, 0, 3200, 0.00 },
        { "l2", LayerAnim::Type::Reveal, 1, 0, 3200, 0.22 },
        { "l3", LayerAnim::Type::Orbit, 3.0, 2.0, 2400, 0.0 },
    };
}

void WhiteboardModule::start()
{
    registerHotkeys();
}

void WhiteboardModule::ensureBoard()
{
    if (m_overlay)
        return;
    m_overlay = new BoardOverlay;
    m_toolbar = new BoardToolbar(m_overlay);
    connect(m_overlay, &BoardOverlay::stateChanged, m_toolbar, [this]{
        if (!m_overlay->isVisible() && m_toolbar->isVisible())
            m_toolbar->hide();
    });
}

void WhiteboardModule::toggleBoard()
{
    ensureBoard();
    if (m_overlay->isVisible()) {
        m_overlay->closeBoard();
        m_toolbar->hide();
        return;
    }
    m_overlay->openOnScreenAt(QCursor::pos());
    m_toolbar->adjustSize();
    const QRect g = m_overlay->geometry();
    m_toolbar->move(g.center().x() - m_toolbar->width() / 2, g.top() + 18);
    m_toolbar->show();
    m_toolbar->raise();
    m_toolbar->refresh();
}

void WhiteboardModule::registerHotkeys()
{
    GlobalHotkeys &g = GlobalHotkeys::instance();
    QSettings s;
    g.unregisterHotkey(m_hkToggle);
    g.unregisterHotkey(m_hkInteract);
    g.unregisterHotkey(m_hkClear);
    m_hkToggle = g.registerHotkey(QKeySequence(s.value("whiteboard/keyToggle", "Ctrl+Alt+W").toString()), [this]{ toggleBoard(); });
    m_hkInteract = g.registerHotkey(QKeySequence(s.value("whiteboard/keyInteract", "Ctrl+Alt+E").toString()), [this]{
        if (!m_overlay || !m_overlay->isVisible()) return;
        static Tool last = Tool::Pen;
        if (m_overlay->tool() == Tool::Interact) m_overlay->setTool(last);
        else { last = m_overlay->tool(); m_overlay->setTool(Tool::Interact); }
        m_toolbar->refresh();
    });
    m_hkClear = g.registerHotkey(QKeySequence(s.value("whiteboard/keyClear", "Ctrl+Alt+C").toString()), [this]{
        if (m_overlay && m_overlay->isVisible()) m_overlay->clearPage();
    });
}

QWidget *WhiteboardModule::createWindow()
{
    auto *w = new ModuleWindow(this, QSize(760, 560));
    auto *info = new QLabel(
        "<b>How it works</b><br>"
        "Press the hotkey anywhere to draw over your screen. The drawing stays on top of every application and is "
        "<b>captured by screen recordings</b>. The toolbar is hidden from recordings.<br><br>"
        "<b>Tools:</b> pen, highlighter, eraser, line, arrow, rectangle, circle, text, laser pointer. "
        "Undo / redo, clear, several pages, temporary ink that fades, freeze the screen, or use a blank white / black board. "
        "Save the current page as PNG or all pages as PDF (into your recordings folder).<br><br>"
        "Use the hand tool (or the 'interact' hotkey) to click through to the desktop without closing the board.");
    info->setWordWrap(true);
    w->body()->addWidget(info);

    QSettings s;
    auto *box = new QGroupBox("Global hotkeys");
    auto *form = new QFormLayout(box);
    auto *k1 = new QKeySequenceEdit(QKeySequence(s.value("whiteboard/keyToggle", "Ctrl+Alt+W").toString()));
    auto *k2 = new QKeySequenceEdit(QKeySequence(s.value("whiteboard/keyInteract", "Ctrl+Alt+E").toString()));
    auto *k3 = new QKeySequenceEdit(QKeySequence(s.value("whiteboard/keyClear", "Ctrl+Alt+C").toString()));
    form->addRow("Open / close the whiteboard", k1);
    form->addRow("Switch between drawing and clicking through", k2);
    form->addRow("Clear the current page", k3);
    w->body()->addWidget(box);
    auto save = [=]{
        QSettings st;
        st.setValue("whiteboard/keyToggle",   k1->keySequence().toString(QKeySequence::PortableText));
        st.setValue("whiteboard/keyInteract", k2->keySequence().toString(QKeySequence::PortableText));
        st.setValue("whiteboard/keyClear",    k3->keySequence().toString(QKeySequence::PortableText));
        registerHotkeys();
    };
    connect(k1, &QKeySequenceEdit::editingFinished, w, save);
    connect(k2, &QKeySequenceEdit::editingFinished, w, save);
    connect(k3, &QKeySequenceEdit::editingFinished, w, save);

    auto *open = new QPushButton("Open the whiteboard now");
    connect(open, &QPushButton::clicked, w, [this]{ toggleBoard(); });
    w->body()->addWidget(open);
    w->body()->addStretch(1);
    return w;
}
