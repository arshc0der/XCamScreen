// ======================= cursor_module.cpp =======================
#include "cursor_module.h"
#include "../core/module_window.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDateTime>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QElapsedTimer>
#include <QTimer>
#include <memory>
#include <cmath>
#include <QPainterPath>

#ifdef Q_OS_WIN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#endif

// ===============================================================
// Settings
// ===============================================================
CursorSettings CursorSettings::load()
{
    QSettings s;
    CursorSettings c;
    c.enabled     = s.value("cursor/enabled", false).toBool();
    c.theme       = s.value("cursor/theme", 0).toInt();
    c.customSvg   = s.value("cursor/customSvg").toString();
    c.size        = s.value("cursor/size", 100).toInt() / 100.0;
    c.showCursor  = s.value("cursor/show", true).toBool();
    c.clickStyle  = s.value("cursor/clickStyle", 1).toInt();
    c.leftColor   = QColor(s.value("cursor/leftColor", "#FF3B30").toString());
    c.rightColor  = QColor(s.value("cursor/rightColor", "#0A84FF").toString());
    c.clickRadius = s.value("cursor/clickRadius", 60).toInt();
    c.clickMs     = s.value("cursor/clickMs", 520).toInt();
    c.trail       = s.value("cursor/trail", false).toBool();
    c.trailMs     = s.value("cursor/trailMs", 420).toInt();
    c.trailColor  = QColor(s.value("cursor/trailColor", "#4A90E2").toString());
    c.spotlight   = s.value("cursor/spotlight", false).toBool();
    c.spotRadius  = s.value("cursor/spotRadius", 170).toInt();
    c.spotDim     = s.value("cursor/spotDim", 55).toInt();
    c.magnify     = s.value("cursor/magnify", false).toBool();
    c.magZoom     = s.value("cursor/magZoom", 200).toInt() / 100.0;
    c.magRadius   = s.value("cursor/magRadius", 110).toInt();
    c.smooth      = s.value("cursor/smooth", 0).toInt();
    c.halo        = s.value("cursor/halo", false).toBool();
    c.recordMetadata = s.value("cursor/metadata", true).toBool();
    return c;
}

void CursorSettings::save() const
{
    QSettings s;
    s.setValue("cursor/enabled", enabled);
    s.setValue("cursor/theme", theme);
    s.setValue("cursor/customSvg", customSvg);
    s.setValue("cursor/size", int(size * 100));
    s.setValue("cursor/show", showCursor);
    s.setValue("cursor/clickStyle", clickStyle);
    s.setValue("cursor/leftColor", leftColor.name());
    s.setValue("cursor/rightColor", rightColor.name());
    s.setValue("cursor/clickRadius", clickRadius);
    s.setValue("cursor/clickMs", clickMs);
    s.setValue("cursor/trail", trail);
    s.setValue("cursor/trailMs", trailMs);
    s.setValue("cursor/trailColor", trailColor.name());
    s.setValue("cursor/spotlight", spotlight);
    s.setValue("cursor/spotRadius", spotRadius);
    s.setValue("cursor/spotDim", spotDim);
    s.setValue("cursor/magnify", magnify);
    s.setValue("cursor/magZoom", int(magZoom * 100));
    s.setValue("cursor/magRadius", magRadius);
    s.setValue("cursor/smooth", smooth);
    s.setValue("cursor/halo", halo);
    s.setValue("cursor/metadata", recordMetadata);
}

// ===============================================================
// Renderer
// ===============================================================
QStringList CursorRenderer::themeNames()
{
    return { "Classic", "Business", "Education", "Gaming", "Developer", "Neon" };
}

QString CursorRenderer::themePath(int i)
{
    static const char *files[] = { "classic", "business", "education", "gaming", "developer", "neon" };
    return QString(":/res/cursors/%1.svg").arg(files[qBound(0, i, 5)]);
}

QPointF CursorRenderer::themeHotspot(int i)
{
    if (i == 3)                                   // crosshair: centre
        return QPointF(0.5, 0.5);
    return QPointF(12.0 / 64.0, 6.0 / 64.0);      // tip of the arrow
}

void CursorRenderer::setSettings(const CursorSettings &s)
{
    const bool reload = (s.theme != m_s.theme) || (s.customSvg != m_s.customSvg) || !m_svg.isValid();
    m_s = s;
    if (reload) {
        if (!s.customSvg.isEmpty() && m_svg.load(s.customSvg))
            m_hotspot = QPointF(0.0, 0.0);                       // imported cursors: tip = top-left corner
        else {
            m_svg.load(themePath(s.theme));
            m_hotspot = themeHotspot(s.theme);
        }
    }
}

void CursorRenderer::drawClick(QPainter &p, const Click &c, qint64 now, double scale)
{
    const double age = double(now - c.start) / qMax(150, m_s.clickMs);
    if (age >= 1.0 || m_s.clickStyle == 0)
        return;
    const QColor base = (c.button == 1) ? m_s.rightColor : m_s.leftColor;
    const double R = m_s.clickRadius * scale;
    const double ease = 1.0 - std::pow(1.0 - age, 3.0);
    const int alpha = int(255 * (1.0 - age));
    QColor ring = base; ring.setAlpha(alpha);
    QColor fill = base; fill.setAlpha(int(alpha * 0.28));

    p.setBrush(Qt::NoBrush);
    switch (m_s.clickStyle) {
    case 1: {                                                      // ripple
        const double r = (10.0 * scale) + ease * R;
        p.setPen(QPen(ring, (5.0 - 3.0 * age) * scale));
        p.setBrush(fill);
        p.drawEllipse(c.pos, r, r);
        if (age < 0.35) {
            QColor dot = base; dot.setAlpha(int(255 * (1.0 - age / 0.35)));
            p.setPen(Qt::NoPen); p.setBrush(dot);
            p.drawEllipse(c.pos, 8.0 * scale, 8.0 * scale);
        }
        break;
    }
    case 2: {                                                      // pulse (filled)
        const double r = R * (0.25 + 0.75 * ease);
        QColor f = base; f.setAlpha(int(200 * (1.0 - age)));
        p.setPen(Qt::NoPen); p.setBrush(f);
        p.drawEllipse(c.pos, r, r);
        break;
    }
    case 3: {                                                      // burst (radiating lines)
        p.setPen(QPen(ring, 4.0 * scale, Qt::SolidLine, Qt::RoundCap));
        for (int i = 0; i < 8; ++i) {
            const double a = i * M_PI / 4.0;
            const double r0 = R * (0.25 + 0.55 * ease), r1 = R * (0.45 + 0.75 * ease);
            p.drawLine(c.pos + QPointF(std::cos(a) * r0, std::sin(a) * r0), c.pos + QPointF(std::cos(a) * r1, std::sin(a) * r1));
        }
        break;
    }
    case 4: {                                                      // double ring
        p.setPen(QPen(ring, 3.0 * scale));
        const double r1 = 8.0 * scale + ease * R;
        p.drawEllipse(c.pos, r1, r1);
        const double e2 = qMax(0.0, ease - 0.25) / 0.75;
        p.setPen(QPen(ring, 2.0 * scale));
        const double r2 = 8.0 * scale + e2 * R * 0.7;
        p.drawEllipse(c.pos, r2, r2);
        break;
    }
    default: break;
    }
}

void CursorRenderer::process(QImage &img, const FrameContext &ctx)
{
    if (!m_s.enabled)
        return;

    // clicks are remembered even while the cursor is on another screen
    for (int b = 0; b < 3; ++b)
        if (ctx.pressed[b] && ctx.cursorOnScreen)
            m_clicks.append({ ctx.cursor, ctx.nowMs, b });
    for (int i = m_clicks.size() - 1; i >= 0; --i)
        if (ctx.nowMs - m_clicks[i].start > qMax(150, m_s.clickMs))
            m_clicks.removeAt(i);

    if (!ctx.cursorOnScreen) {
        m_trail.clear();
        m_haveFirst = false;
        return;
    }

    // smooth movement
    if (!m_haveFirst) { m_pos = ctx.cursor; m_haveFirst = true; }
    const double k = qBound(0, m_s.smooth, 95) / 100.0;
    m_pos = ctx.cursor * (1.0 - k) + m_pos * k;
    const QPointF pos = m_pos;

    const QImage original = img;              // copy-on-write snapshot for the magnifier
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    // ---- spotlight: dim everything except a soft circle ----
    if (m_s.spotlight) {
        const double R = m_s.spotRadius * ctx.scale;
        QRadialGradient g(pos, R * 1.25);
        const int dim = int(255 * m_s.spotDim / 100.0);
        g.setColorAt(0.0, QColor(0, 0, 0, 0));
        g.setColorAt(0.8, QColor(0, 0, 0, 0));
        g.setColorAt(1.0, QColor(0, 0, 0, dim));
        p.setPen(Qt::NoPen);
        p.setBrush(g);
        p.drawRect(QRectF(QPointF(0, 0), QSizeF(img.size())));
    }

    // ---- magnifier lens ----
    if (m_s.magnify) {
        const double R = m_s.magRadius * ctx.scale;
        const double srcR = R / m_s.magZoom;
        QPainterPath lens;
        lens.addEllipse(pos, R, R);
        p.save();
        p.setClipPath(lens);
        p.drawImage(QRectF(pos.x() - R, pos.y() - R, 2 * R, 2 * R), original,
                    QRectF(pos.x() - srcR, pos.y() - srcR, 2 * srcR, 2 * srcR));
        p.restore();
        p.setPen(QPen(QColor(255, 255, 255, 230), 4 * ctx.scale));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(pos, R, R);
        p.setPen(QPen(QColor(0, 0, 0, 110), 1.5 * ctx.scale));
        p.drawEllipse(pos, R + 2.5 * ctx.scale, R + 2.5 * ctx.scale);
    }

    // ---- trail ----
    if (m_s.trail) {
        m_trail.append({ pos, ctx.nowMs });
        while (!m_trail.isEmpty() && ctx.nowMs - m_trail.first().second > m_s.trailMs)
            m_trail.removeFirst();
        for (int i = 1; i < m_trail.size(); ++i) {
            const double a = 1.0 - double(ctx.nowMs - m_trail[i].second) / m_s.trailMs;
            QColor c = m_s.trailColor; c.setAlphaF(qBound(0.0, a * 0.8, 1.0));
            p.setPen(QPen(c, (3.0 + 9.0 * a) * ctx.scale, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(m_trail[i - 1].first, m_trail[i].first);
        }
    } else {
        m_trail.clear();
    }

    // ---- halo ----
    if (m_s.halo) {
        p.setPen(QPen(QColor(255, 214, 10, 210), 2.5 * ctx.scale));
        p.setBrush(QColor(255, 214, 10, 55));
        p.drawEllipse(pos, 26.0 * ctx.scale, 26.0 * ctx.scale);
    }

    // ---- clicks ----
    for (const Click &c : m_clicks)
        drawClick(p, c, ctx.nowMs, ctx.scale);

    // ---- cursor ----
    if (m_s.showCursor && m_svg.isValid()) {
        double size = 40.0 * ctx.scale * m_s.size;
        if (m_s.customSvg.isEmpty() && (m_s.theme == 3 || m_s.theme == 5))          // gaming / neon pulse gently
            size *= 1.0 + 0.05 * std::sin(ctx.nowMs / 180.0);
        const QPointF topLeft = pos - QPointF(m_hotspot.x() * size, m_hotspot.y() * size);
        m_svg.render(&p, QRectF(topLeft, QSizeF(size, size)));
    }
}

// ===============================================================
// Logger
// ===============================================================
void CursorLogger::clear()
{
    m_events = QJsonArray();
    m_frame = QSize();
    m_lastMoveMs = -1000;
}

void CursorLogger::process(QImage &, const FrameContext &ctx)
{
    if (ctx.recordMs < 0 || ctx.frameSize.isEmpty())
        return;
    m_frame = ctx.frameSize;
    const double nx = ctx.cursor.x() / ctx.frameSize.width();
    const double ny = ctx.cursor.y() / ctx.frameSize.height();

    for (int b = 0; b < 3; ++b) {
        if (ctx.pressed[b] && ctx.cursorOnScreen) {
            QJsonObject e;
            e["t"] = double(ctx.recordMs);
            e["type"] = "click";
            e["button"] = b == 0 ? "left" : (b == 1 ? "right" : "middle");
            e["x"] = nx; e["y"] = ny;
#ifdef Q_OS_WIN
            wchar_t title[256] = {};
            if (HWND fg = GetForegroundWindow())
                GetWindowTextW(fg, title, 255);
            e["window"] = QString::fromWCharArray(title);
#endif
            m_events.append(e);
        }
    }
    if (ctx.cursorOnScreen && ctx.recordMs - m_lastMoveMs >= 40) {
        QJsonObject e;
        e["t"] = double(ctx.recordMs);
        e["type"] = "move";
        e["x"] = nx; e["y"] = ny;
        m_events.append(e);
        m_lastMoveMs = ctx.recordMs;
    }
}

bool CursorLogger::writeJson(const QString &videoPath)
{
    if (m_events.isEmpty())
        return false;
    QJsonObject root;
    root["version"] = 1;
    root["video"] = videoPath;
    root["frameWidth"] = m_frame.width();
    root["frameHeight"] = m_frame.height();
    root["events"] = m_events;
    QFile f(videoPath + ".cursor.json");
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    return true;
}

// ===============================================================
// Live preview widget (same renderer, scripted mouse)
// ===============================================================
namespace {
class CursorPreview : public QWidget
{
public:
    explicit CursorPreview(QWidget *parent = nullptr) : QWidget(parent)
    {
        setMinimumSize(420, 260);
        m_clock.start();
        connect(&m_timer, &QTimer::timeout, this, [this]{ update(); });
        m_timer.start(33);
    }
    void setSettings(CursorSettings s) { s.enabled = true; m_renderer.setSettings(s); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        const QSize sz(480, 300);
        QImage img(sz, QImage::Format_RGB32);
        QPainter bp(&img);
        QLinearGradient g(0, 0, sz.width(), sz.height());
        g.setColorAt(0, QColor("#2B3A67")); g.setColorAt(1, QColor("#1B2238"));
        bp.fillRect(img.rect(), g);
        bp.setPen(Qt::NoPen);
        bp.setBrush(QColor("#F4F6FA")); bp.drawRoundedRect(QRectF(40, 40, 260, 170), 8, 8);
        bp.setBrush(QColor("#4F8CFF")); bp.drawRect(QRectF(40, 40, 260, 22));
        bp.setBrush(QColor("#C9CED6"));
        for (int i = 0; i < 5; ++i) bp.drawRoundedRect(QRectF(58, 80 + i * 24, 120 + (i * 37) % 80, 10), 4, 4);
        bp.setBrush(QColor("#FF9F0A")); bp.drawRoundedRect(QRectF(330, 90, 110, 34), 8, 8);
        bp.setBrush(QColor("#34C759")); bp.drawRoundedRect(QRectF(330, 140, 110, 34), 8, 8);
        bp.end();

        // scripted mouse: a lazy figure-eight with a click every 1.6 s
        const qint64 t = m_clock.elapsed();
        FrameContext ctx;
        ctx.frameSize = sz;
        ctx.nowMs = t;
        ctx.scale = 0.9;
        ctx.cursorOnScreen = true;
        ctx.cursor = QPointF(240 + 150 * std::sin(t / 1100.0), 150 + 80 * std::sin(t / 550.0));
        const qint64 cycle = t / 1600;
        ctx.pressed[0] = (cycle != m_lastClick);
        m_lastClick = cycle;
        m_renderer.process(img, ctx);

        QPainter p(this);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        const QSize s = sz.scaled(size(), Qt::KeepAspectRatio);
        p.drawImage(QRect(QPoint((width() - s.width()) / 2, (height() - s.height()) / 2), s), img);
    }

private:
    CursorRenderer m_renderer;
    QTimer m_timer;
    QElapsedTimer m_clock;
    qint64 m_lastClick = 0;
};
}

// ===============================================================
// Module
// ===============================================================
QList<LayerAnim> CursorModule::animation() const
{
    return {
        { "l0", LayerAnim::Type::Ring, 1.5, 0, 1800, 0.0, 24, 24 },
        { "l1", LayerAnim::Type::Ring, 1.5, 0, 1800, 0.5, 24, 24 },
        { "l2", LayerAnim::Type::FloatY, 2.0, 0, 2000, 0.0 },
        { "l3", LayerAnim::Type::Blink, 1, 0, 1500, 0.3 },
    };
}

void CursorModule::applySettings(const CursorSettings &s)
{
    m_settings = s;
    m_renderer.setSettings(s);
    s.save();
    if (ScreenGrabPipeline *g = StudioHost::instance().services.grabPipeline ? StudioHost::instance().services.grabPipeline() : nullptr)
        g->setBuiltinOverlays(!s.enabled);          // Cursor Studio replaces the simple cursor when enabled
}

void CursorModule::start()
{
    m_settings = CursorSettings::load();
    m_renderer.setSettings(m_settings);

    if (ScreenGrabPipeline *g = StudioHost::instance().services.grabPipeline ? StudioHost::instance().services.grabPipeline() : nullptr) {
        g->addStage(&m_logger, 0);                 // metadata first (sees the untouched frame)
        g->addStage(&m_renderer, 10);              // then the cursor effects
        g->setBuiltinOverlays(!m_settings.enabled);
    }

    StudioHost &h = StudioHost::instance();
    connect(&h, &StudioHost::recordingStarted, this, [this](const QString &){ m_logger.clear(); });
    connect(&h, &StudioHost::recordingFinished, this, [this](const QString &path){
        if (m_settings.recordMetadata && m_logger.hasEvents() && m_logger.writeJson(path))
            StudioHost::instance().toast("Cursor data saved next to the recording", 0);
        m_logger.clear();
    });
}

QWidget *CursorModule::createWindow()
{
    auto *w = new ModuleWindow(this, QSize(1040, 720));
    // one settings object shared by every control (heap-allocated, alive as long as the window)
    auto S = std::make_shared<CursorSettings>(CursorSettings::load());
    CursorSettings &s = *S;
    QObject::connect(w, &QObject::destroyed, w, [S]{});

    auto *row = new QHBoxLayout;
    auto *left = new QVBoxLayout;
    auto *preview = new CursorPreview;
    row->addLayout(left, 0);
    row->addWidget(preview, 1);
    w->body()->addLayout(row, 1);

    auto commit = [=, &s]() {
        applySettings(s);
        preview->setSettings(s);
    };

    auto *enable = new QCheckBox("Use Cursor Studio in my recordings (replaces the simple cursor)");
    enable->setChecked(s.enabled);
    left->addWidget(enable);

    // ---- cursor ----
    auto *cbox = new QGroupBox("Cursor");
    auto *cf = new QFormLayout(cbox);
    auto *theme = new QComboBox;
    theme->addItems(CursorRenderer::themeNames());
    theme->addItem("Custom SVG...");
    theme->setCurrentIndex(s.customSvg.isEmpty() ? qBound(0, s.theme, 5) : 6);
    auto *size = new QSlider(Qt::Horizontal); size->setRange(50, 300); size->setValue(int(s.size * 100));
    auto *show = new QCheckBox("Show the cursor"); show->setChecked(s.showCursor);
    auto *halo = new QCheckBox("Yellow halo around the cursor"); halo->setChecked(s.halo);
    auto *smooth = new QSlider(Qt::Horizontal); smooth->setRange(0, 95); smooth->setValue(s.smooth);
    cf->addRow("Theme", theme);
    cf->addRow("Size", size);
    cf->addRow("Smooth movement", smooth);
    cf->addRow("", show);
    cf->addRow("", halo);
    left->addWidget(cbox);

    // ---- click ----
    auto *kbox = new QGroupBox("Click animation");
    auto *kf = new QFormLayout(kbox);
    auto *style = new QComboBox;
    style->addItems({ "None", "Ripple", "Pulse", "Burst", "Double ring" });
    style->setCurrentIndex(s.clickStyle);
    auto *radius = new QSlider(Qt::Horizontal); radius->setRange(20, 160); radius->setValue(s.clickRadius);
    auto *speed = new QSlider(Qt::Horizontal); speed->setRange(200, 1400); speed->setValue(s.clickMs);
    speed->setInvertedAppearance(true);
    auto *lc = new QPushButton("Left click color");
    auto *rc = new QPushButton("Right click color");
    auto *cr = new QHBoxLayout; cr->addWidget(lc); cr->addWidget(rc);
    kf->addRow("Style", style);
    kf->addRow("Size", radius);
    kf->addRow("Animation speed", speed);
    kf->addRow("Colors", cr);
    left->addWidget(kbox);

    // ---- effects ----
    auto *ebox = new QGroupBox("Effects");
    auto *ef = new QFormLayout(ebox);
    auto *trail = new QCheckBox("Cursor trail"); trail->setChecked(s.trail);
    auto *trailMs = new QSlider(Qt::Horizontal); trailMs->setRange(150, 1200); trailMs->setValue(s.trailMs);
    auto *spot = new QCheckBox("Spotlight (dim everything around the cursor)"); spot->setChecked(s.spotlight);
    auto *spotR = new QSlider(Qt::Horizontal); spotR->setRange(60, 400); spotR->setValue(s.spotRadius);
    auto *spotD = new QSlider(Qt::Horizontal); spotD->setRange(10, 90); spotD->setValue(s.spotDim);
    auto *mag = new QCheckBox("Magnifier lens"); mag->setChecked(s.magnify);
    auto *magZ = new QSlider(Qt::Horizontal); magZ->setRange(120, 400); magZ->setValue(int(s.magZoom * 100));
    auto *magR = new QSlider(Qt::Horizontal); magR->setRange(60, 260); magR->setValue(s.magRadius);
    ef->addRow("", trail);        ef->addRow("Trail length", trailMs);
    ef->addRow("", spot);         ef->addRow("Spotlight size", spotR); ef->addRow("Darkness", spotD);
    ef->addRow("", mag);          ef->addRow("Magnification", magZ);   ef->addRow("Lens size", magR);
    left->addWidget(ebox);

    auto *meta = new QCheckBox("Save cursor positions and clicks next to each recording (.cursor.json)");
    meta->setChecked(s.recordMetadata);
    left->addWidget(meta);
    auto *note = new QLabel("Cursor effects are drawn into the video while recording and need the Compatibility screen capture engine. "
                            "The cursor data file is used by Smart Zoom and Documentation. "
                            "Effects cannot be changed after a recording is finished.");
    note->setWordWrap(true);
    note->setStyleSheet("color: gray;");
    left->addWidget(note);
    left->addStretch(1);

    // ---- wiring ----
    auto pickColor = [=, &s](QColor *target, const QString &title) {
        const QColor c = QColorDialog::getColor(*target, w, title);
        if (c.isValid()) { *target = c; commit(); }
    };
    QObject::connect(enable, &QCheckBox::toggled, w, [=, &s](bool on) { s.enabled = on; commit(); });
    QObject::connect(theme, QOverload<int>::of(&QComboBox::currentIndexChanged), w, [=, &s](int i) {
        if (i == 6) {
            const QString f = QFileDialog::getOpenFileName(w, "Import SVG cursor", QString(), "SVG (*.svg)");
            if (f.isEmpty()) { theme->setCurrentIndex(qBound(0, s.theme, 5)); return; }
            s.customSvg = f;
        } else {
            s.customSvg.clear();
            s.theme = i;
        }
        commit();
    });
    QObject::connect(size,   &QSlider::valueChanged, w, [=, &s](int v) { s.size = v / 100.0; commit(); });
    QObject::connect(smooth, &QSlider::valueChanged, w, [=, &s](int v) { s.smooth = v; commit(); });
    QObject::connect(show,   &QCheckBox::toggled, w, [=, &s](bool on) { s.showCursor = on; commit(); });
    QObject::connect(halo,   &QCheckBox::toggled, w, [=, &s](bool on) { s.halo = on; commit(); });
    QObject::connect(style,  QOverload<int>::of(&QComboBox::currentIndexChanged), w, [=, &s](int i) { s.clickStyle = i; commit(); });
    QObject::connect(radius, &QSlider::valueChanged, w, [=, &s](int v) { s.clickRadius = v; commit(); });
    QObject::connect(speed,  &QSlider::valueChanged, w, [=, &s](int v) { s.clickMs = v; commit(); });
    QObject::connect(lc, &QPushButton::clicked, w, [=, &s]() { pickColor(&s.leftColor, "Left click color"); });
    QObject::connect(rc, &QPushButton::clicked, w, [=, &s]() { pickColor(&s.rightColor, "Right click color"); });
    QObject::connect(trail,  &QCheckBox::toggled, w, [=, &s](bool on) { s.trail = on; commit(); });
    QObject::connect(trailMs,&QSlider::valueChanged, w, [=, &s](int v) { s.trailMs = v; commit(); });
    QObject::connect(spot,   &QCheckBox::toggled, w, [=, &s](bool on) { s.spotlight = on; commit(); });
    QObject::connect(spotR,  &QSlider::valueChanged, w, [=, &s](int v) { s.spotRadius = v; commit(); });
    QObject::connect(spotD,  &QSlider::valueChanged, w, [=, &s](int v) { s.spotDim = v; commit(); });
    QObject::connect(mag,    &QCheckBox::toggled, w, [=, &s](bool on) { s.magnify = on; commit(); });
    QObject::connect(magZ,   &QSlider::valueChanged, w, [=, &s](int v) { s.magZoom = v / 100.0; commit(); });
    QObject::connect(magR,   &QSlider::valueChanged, w, [=, &s](int v) { s.magRadius = v; commit(); });
    QObject::connect(meta,   &QCheckBox::toggled, w, [=, &s](bool on) { s.recordMetadata = on; commit(); });

    preview->setSettings(s);
    return w;
}
