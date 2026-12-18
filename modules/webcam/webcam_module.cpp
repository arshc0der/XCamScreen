// ======================= webcam_module.cpp =======================
#include "webcam_module.h"
#include "../core/module_window.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMediaDevices>
#include <QCameraDevice>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QTimer>
#include <cmath>
#include <memory>

// ===============================================================
// Settings
// ===============================================================
QString WebcamSettings::toString() const
{
    QJsonObject o;
    o["layout"] = layout; o["shape"] = shape; o["anchor"] = anchor; o["sizePct"] = sizePct; o["margin"] = margin;
    o["borderWidth"] = borderWidth; o["borderColor"] = borderColor.name(); o["animatedBorder"] = animatedBorder;
    o["shadow"] = shadow; o["mirror"] = mirror; o["zoomPct"] = zoomPct; o["camera2"] = camera2;
    o["bgMode"] = bgMode; o["bgPreset"] = bgPreset; o["bgColor"] = bgColor.name(); o["bgImage"] = bgImage;
    o["bgKey"] = bgKey; o["bgSens"] = bgSens; o["bgSoft"] = bgSoft; o["bgBlur"] = bgBlur;
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

WebcamSettings WebcamSettings::fromString(const QString &str)
{
    WebcamSettings s;
    const QJsonObject o = QJsonDocument::fromJson(str.toUtf8()).object();
    if (o.isEmpty())
        return s;
    s.layout = o.value("layout").toInt(s.layout);       s.shape = o.value("shape").toInt(s.shape);
    s.anchor = o.value("anchor").toInt(s.anchor);       s.sizePct = o.value("sizePct").toInt(s.sizePct);
    s.margin = o.value("margin").toInt(s.margin);       s.borderWidth = o.value("borderWidth").toInt(s.borderWidth);
    s.borderColor = QColor(o.value("borderColor").toString("#4A90E2"));
    s.animatedBorder = o.value("animatedBorder").toBool(false);
    s.shadow = o.value("shadow").toBool(true);          s.mirror = o.value("mirror").toBool(false);
    s.zoomPct = o.value("zoomPct").toInt(100);          s.camera2 = o.value("camera2").toInt(-1);
    s.bgMode = o.value("bgMode").toInt(0);              s.bgPreset = o.value("bgPreset").toInt(0);
    s.bgColor = QColor(o.value("bgColor").toString("#1E88E5"));
    s.bgImage = o.value("bgImage").toString();
    s.bgKey = o.value("bgKey").toInt(2);                s.bgSens = o.value("bgSens").toInt(50);
    s.bgSoft = o.value("bgSoft").toInt(50);             s.bgBlur = o.value("bgBlur").toInt(60);
    return s;
}

WebcamSettings WebcamModule_load_helper()
{
    QSettings q;
    WebcamSettings s = WebcamSettings::fromString(q.value("webcam/current").toString());
    s.enabled = q.value("webcam/enabled", false).toBool();
    return s;
}

WebcamSettings WebcamSettings::load() { return WebcamModule_load_helper(); }

void WebcamSettings::save() const
{
    QSettings q;
    q.setValue("webcam/current", toString());
    q.setValue("webcam/enabled", enabled);
}

// ===============================================================
// Stage: composition
// ===============================================================
void WebcamStage::setImage(int index, const QImage &img, qint64 nowMs)
{
    if (index < 0 || index > 1) return;
    m_img[index] = img;
    m_seen[index] = nowMs;
}

void WebcamStage::process(QImage &frame, const FrameContext &ctx)
{
    compose(frame, ctx.nowMs);
}

void WebcamStage::drawTile(QPainter &p, const QImage &cam, const QRectF &target, qint64 now, double scale)
{
    QPainterPath path;
    if (m_s.shape == WebcamSettings::Circle)
        path.addEllipse(target);
    else if (m_s.shape == WebcamSettings::Rounded)
        path.addRoundedRect(target, qMin(target.width(), target.height()) * 0.12, qMin(target.width(), target.height()) * 0.12);
    else
        path.addRect(target);

    if (m_s.shadow) {
        p.setPen(Qt::NoPen);
        for (int i = 6; i >= 1; --i) {
            p.setBrush(QColor(0, 0, 0, 20));
            p.drawPath(path.translated(0, (3 + i * 1.6) * scale));
        }
    }

    // picture: centre crop with the tile's aspect ratio, then zoom
    const double zoom = qBound(1.0, m_s.zoomPct / 100.0, 4.0);
    const double ta = target.width() / target.height();
    const double sa = double(cam.width()) / cam.height();
    double cw, ch;
    if (sa > ta) { ch = cam.height(); cw = ch * ta; } else { cw = cam.width(); ch = cw / ta; }
    cw /= zoom; ch /= zoom;
    const QRectF src((cam.width() - cw) / 2.0, (cam.height() - ch) / 2.0, cw, ch);

    p.save();
    p.setClipPath(path);
    p.drawImage(target, cam, src);
    p.restore();

    if (m_s.borderWidth > 0) {
        QColor c = m_s.borderColor;
        if (m_s.animatedBorder)
            c = QColor::fromHsvF(std::fmod(now / 3500.0, 1.0), 0.75, 1.0);
        p.setPen(QPen(c, m_s.borderWidth * scale));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }
}

void WebcamStage::compose(QImage &frame, qint64 now)
{
    if (!m_s.enabled)
        return;
    const bool a = !m_img[0].isNull() && now - m_seen[0] < 1500;
    const bool b = m_s.camera2 >= 0 && !m_img[1].isNull() && now - m_seen[1] < 1500;
    if (!a && !b)
        return;

    const QImage screen = frame;                         // original (copy-on-write)
    const QSizeF F(frame.size());
    const double scale = F.width() / 1920.0;
    QPainter p(&frame);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    QList<const QImage *> cams;
    if (a) cams << &m_img[0];
    if (b) cams << &m_img[1];
    auto tileSize = [&](double w) { return m_s.shape == WebcamSettings::Circle ? QSizeF(w, w) : QSizeF(w, w * 9.0 / 16.0); };

    switch (m_s.layout) {
    case WebcamSettings::WebcamOnly: {
        p.fillRect(frame.rect(), QColor("#000000"));
        WebcamSettings keep = m_s;
        m_s.shape = WebcamSettings::Rectangle; m_s.borderWidth = 0; m_s.shadow = false;
        const double w = F.width() / cams.size();
        for (int i = 0; i < cams.size(); ++i)
            drawTile(p, *cams[i], QRectF(i * w, 0, w, F.height()), now, scale);
        m_s = keep;
        break;
    }
    case WebcamSettings::SideBySide: {
        const double sideW = F.width() * 0.28, gap = F.width() * 0.015;
        p.fillRect(frame.rect(), QColor("#0D1117"));
        const QSizeF fit = QSizeF(screen.size()).scaled(QSizeF(F.width() - sideW - gap * 2, F.height() - gap * 2), Qt::KeepAspectRatio);
        p.drawImage(QRectF(gap, (F.height() - fit.height()) / 2, fit.width(), fit.height()), screen);
        const double tw = sideW - gap;
        const QSizeF ts = tileSize(tw);
        const double total = ts.height() * cams.size() + gap * (cams.size() - 1);
        double y = (F.height() - total) / 2;
        for (const QImage *c : cams) {
            drawTile(p, *c, QRectF(F.width() - sideW + gap / 2, y, ts.width(), ts.height()), now, scale);
            y += ts.height() + gap;
        }
        break;
    }
    case WebcamSettings::Presenter: {
        p.fillRect(frame.rect(), QColor("#000000"));
        WebcamSettings keep = m_s;
        m_s.shape = WebcamSettings::Rectangle; m_s.borderWidth = 0; m_s.shadow = false;
        const double w = F.width() / cams.size();
        for (int i = 0; i < cams.size(); ++i)
            drawTile(p, *cams[i], QRectF(i * w, 0, w, F.height()), now, scale);
        m_s = keep;
        // the screen becomes the small inset
        const double iw = F.width() * 0.30, ih = iw * F.height() / F.width();
        const double mg = F.width() * 0.02;
        const QRectF inset(F.width() - iw - mg, F.height() - ih - mg, iw, ih);
        p.setPen(QPen(QColor("#FFFFFF"), 3 * scale));
        p.setBrush(Qt::black);
        p.drawRoundedRect(inset.adjusted(-2, -2, 2, 2), 10, 10);
        p.drawImage(inset, screen);
        break;
    }
    default: {                                           // picture in picture
        const double w = F.width() * qBound(8, m_s.sizePct, 60) / 100.0;
        const QSizeF ts = tileSize(w);
        const double mg = F.width() * m_s.margin / 100.0;
        const bool right  = (m_s.anchor == 1 || m_s.anchor == 3);
        const bool bottom = (m_s.anchor == 2 || m_s.anchor == 3);
        const double x = right ? F.width() - ts.width() - mg : mg;
        for (int i = 0; i < cams.size(); ++i) {
            const double off = i * (ts.height() + mg * 0.6);
            const double y = bottom ? F.height() - ts.height() - mg - off : mg + off;
            drawTile(p, *cams[i], QRectF(x, y, ts.width(), ts.height()), now, scale);
        }
        break;
    }
    }
}

// ===============================================================
// Module
// ===============================================================
QList<LayerAnim> WebcamModule::animation() const
{
    return {
        { "l1", LayerAnim::Type::Pulse, 0.07, 0, 2200, 0.0, 26, 32 },
        { "l2", LayerAnim::Type::Blink, 1, 0, 2200, 0.2 },
        { "l4", LayerAnim::Type::Blink, 1, 0, 1200, 0.0 },
    };
}

void WebcamModule::start()
{
    m_clock.start();
    m_throttle[0].start(); m_throttle[1].start();
    m_s = WebcamSettings::load();
    m_stage.setSettings(m_s);

    connect(&m_fx[0], &VideoFxProcessor::processed, this, [this](const QImage &im){ m_fxOut[0] = im; });
    connect(&m_fx[1], &VideoFxProcessor::processed, this, [this](const QImage &im){ m_fxOut[1] = im; });
    connect(&m_sinkA, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame &f){ onFrame(0, f); });
    connect(&m_sinkB, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame &f){ onFrame(1, f); });

    if (ScreenGrabPipeline *g = StudioHost::instance().services.grabPipeline ? StudioHost::instance().services.grabPipeline() : nullptr)
        g->addStage(&m_stage, 200);                       // last: the camera is not zoomed with the screen

    StudioHost::instance().services.webcamSink = [this]() -> QVideoSink * { return m_s.enabled ? &m_sinkA : nullptr; };
    restartSecondCamera();
}

void WebcamModule::onFrame(int index, const QVideoFrame &frame)
{
    if (!m_s.enabled || m_throttle[index].elapsed() < 28)
        return;
    m_throttle[index].restart();
    const QImage raw = frame.toImage();
    if (raw.isNull())
        return;
    m_raw[index] = raw;

    FxSettings fs;
    static const FxSettings::Background modes[] = { FxSettings::Background::Off, FxSettings::Background::Blur,
        FxSettings::Background::Color, FxSettings::Background::Preset, FxSettings::Background::Image };
    fs.background = modes[qBound(0, m_s.bgMode, 4)];
    fs.key = static_cast<FxSettings::Key>(m_s.bgKey);
    fs.sensitivity = m_s.bgSens; fs.softness = m_s.bgSoft; fs.blur = m_s.bgBlur;
    fs.color = m_s.bgColor; fs.preset = m_s.bgPreset; fs.imagePath = m_s.bgImage;
    fs.quality = 640; fs.limitSize = true; fs.mirror = m_s.mirror;

    QImage out = raw;
    if (fs.background != FxSettings::Background::Off || fs.mirror) {
        const bool ref = (index == 0) && m_captureRef;
        m_captureRef = m_captureRef && !(index == 0);
        m_fxOut[index] = QImage();
        m_fx[index].process(raw, fs, ref);                // synchronous: emits processed() immediately
        if (!m_fxOut[index].isNull())
            out = m_fxOut[index];
    } else {
        m_fxOut[index] = QImage();
        if (out.width() > 960) out = out.scaledToWidth(960, Qt::FastTransformation);
    }
    m_stage.setImage(index, out, m_clock.elapsed());
}

void WebcamModule::restartSecondCamera()
{
    if (m_camB) {
        m_camB->stop();
        m_sessionB.setCamera(nullptr);
        delete m_camB;
        m_camB = nullptr;
    }
    if (!m_s.enabled || m_s.camera2 < 0)
        return;
    const auto devices = QMediaDevices::videoInputs();
    if (m_s.camera2 >= devices.size())
        return;
    m_camB = new QCamera(devices.at(m_s.camera2), this);
    m_sessionB.setCamera(m_camB);
    m_sessionB.setVideoSink(&m_sinkB);
    m_camB->start();
}

void WebcamModule::apply(const WebcamSettings &s)
{
    const bool cam2Changed = (s.camera2 != m_s.camera2) || (s.enabled != m_s.enabled);
    const bool enabledChanged = (s.enabled != m_s.enabled);
    m_s = s;
    m_stage.setSettings(s);
    s.save();
    if (cam2Changed)
        restartSecondCamera();
    if (enabledChanged && StudioHost::instance().services.refreshSources)
        StudioHost::instance().services.refreshSources();       // re-create Cam + Screen with / without the studio sink
}

// ===============================================================
// Panel
// ===============================================================
namespace {
class WebcamPreview : public QWidget
{
public:
    explicit WebcamPreview(WebcamModule *m, QWidget *parent = nullptr) : QWidget(parent), m_module(m)
    {
        setMinimumSize(440, 270);
        m_clock.start();
        connect(&m_timer, &QTimer::timeout, this, [this]{ update(); });
        m_timer.start(40);
        // placeholder "person" shown when no camera frame is available
        m_avatar = QImage(640, 360, QImage::Format_RGB32);
        QPainter p(&m_avatar);
        QLinearGradient g(0, 0, 640, 360); g.setColorAt(0, QColor("#3B4B7A")); g.setColorAt(1, QColor("#1F2A44"));
        p.fillRect(m_avatar.rect(), g);
        p.setPen(Qt::NoPen); p.setBrush(QColor("#E0B79A")); p.drawEllipse(QPointF(320, 150), 62, 72);
        p.setBrush(QColor("#4A90E2")); p.drawEllipse(QRectF(190, 250, 260, 200));
    }
    void setSettings(const WebcamSettings &s) { m_settings = s; m_settings.enabled = true; m_stage.setSettings(m_settings); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QImage img(QSize(640, 360), QImage::Format_RGB32);
        QPainter bp(&img);
        QLinearGradient g(0, 0, 640, 360); g.setColorAt(0, QColor("#24324F")); g.setColorAt(1, QColor("#121826"));
        bp.fillRect(img.rect(), g);
        bp.setPen(Qt::NoPen);
        bp.setBrush(QColor("#F4F6FA")); bp.drawRoundedRect(QRectF(40, 40, 400, 230), 8, 8);
        bp.setBrush(QColor("#4F8CFF")); bp.drawRect(QRectF(40, 40, 400, 26));
        bp.setBrush(QColor("#C9CED6"));
        for (int i = 0; i < 6; ++i) bp.drawRoundedRect(QRectF(60, 90 + i * 28, 140 + (i * 41) % 120, 12), 5, 5);
        bp.end();

        QImage cam = m_module->latestImage();
        m_stage.setImage(0, cam.isNull() ? m_avatar : cam, m_clock.elapsed());
        m_stage.setImage(1, m_avatar, m_clock.elapsed());
        m_stage.compose(img, m_clock.elapsed());

        QPainter p(this);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        const QSize s = img.size().scaled(size(), Qt::KeepAspectRatio);
        p.drawImage(QRect(QPoint((width() - s.width()) / 2, (height() - s.height()) / 2), s), img);
    }

private:
    WebcamModule *m_module;
    WebcamStage m_stage;
    WebcamSettings m_settings;
    QImage m_avatar;
    QTimer m_timer;
    QElapsedTimer m_clock;
};
}

QWidget *WebcamModule::createWindow()
{
    auto *w = new ModuleWindow(this, QSize(1080, 760));
    auto S = std::make_shared<WebcamSettings>(m_s);
    WebcamSettings &s = *S;
    QObject::connect(w, &QObject::destroyed, w, [S]{});

    auto *row = new QHBoxLayout;
    auto *left = new QVBoxLayout;
    auto *preview = new WebcamPreview(this);
    preview->setSettings(s);
    row->addLayout(left, 0);
    row->addWidget(preview, 1);
    w->body()->addLayout(row, 1);

    auto commit = [=, &s]{ apply(s); preview->setSettings(s); };

    auto *enable = new QCheckBox("Composite the webcam into my recordings (Cam + Screen source, Compatibility capture)");
    enable->setChecked(s.enabled);
    enable->setStyleSheet("font-weight: 700;");
    left->addWidget(enable);

    // ---- layout ----
    auto *lbox = new QGroupBox("Layout and frame");
    auto *lf = new QFormLayout(lbox);
    auto *layout = new QComboBox; layout->addItems({ "Picture in picture", "Side by side", "Presenter (camera large)", "Webcam only" });
    layout->setCurrentIndex(s.layout);
    auto *shape = new QComboBox; shape->addItems({ "Circle", "Rounded rectangle", "Rectangle" }); shape->setCurrentIndex(s.shape);
    auto *anchor = new QComboBox; anchor->addItems({ "Top left", "Top right", "Bottom left", "Bottom right" }); anchor->setCurrentIndex(s.anchor);
    auto *size = new QSlider(Qt::Horizontal); size->setRange(10, 55); size->setValue(s.sizePct);
    auto *border = new QSlider(Qt::Horizontal); border->setRange(0, 16); border->setValue(s.borderWidth);
    auto *bcol = new QPushButton("Border color");
    auto *anim = new QCheckBox("Animated rainbow border"); anim->setChecked(s.animatedBorder);
    auto *shadow = new QCheckBox("Shadow"); shadow->setChecked(s.shadow);
    lf->addRow("Layout", layout); lf->addRow("Frame", shape); lf->addRow("Position", anchor);
    lf->addRow("Size", size); lf->addRow("Border", border); lf->addRow("", bcol);
    lf->addRow("", anim); lf->addRow("", shadow);
    left->addWidget(lbox);

    // ---- camera ----
    auto *cbox = new QGroupBox("Camera");
    auto *cf = new QFormLayout(cbox);
    auto *mirror = new QCheckBox("Mirror (selfie view)"); mirror->setChecked(s.mirror);
    auto *zoom = new QSlider(Qt::Horizontal); zoom->setRange(100, 300); zoom->setValue(s.zoomPct);
    auto *cam2 = new QComboBox;
    cam2->addItem("None (single camera)", -1);
    const auto devs = QMediaDevices::videoInputs();
    for (int i = 0; i < devs.size(); ++i) cam2->addItem(devs[i].description(), i);
    cam2->setCurrentIndex(qMax(0, cam2->findData(s.camera2)));
    cf->addRow("", mirror); cf->addRow("Zoom", zoom); cf->addRow("Second camera", cam2);
    left->addWidget(cbox);

    // ---- background ----
    auto *bbox = new QGroupBox("Background behind me");
    auto *bf = new QFormLayout(bbox);
    auto *bgMode = new QComboBox; bgMode->addItems({ "Keep real background", "Blur", "Solid color", "Preset", "My image" }); bgMode->setCurrentIndex(s.bgMode);
    auto *bgPreset = new QComboBox; bgPreset->addItems(fxPresetNames()); bgPreset->setCurrentIndex(s.bgPreset);
    auto *bgCol = new QPushButton("Pick color");
    auto *bgImg = new QPushButton("Choose image");
    auto *bgKey = new QComboBox; bgKey->addItems({ "Green screen", "Blue screen", "Learned background" });
    bgKey->setCurrentIndex(s.bgKey == 2 ? 2 : s.bgKey);
    auto *bgCap = new QPushButton("Capture empty background (3 s)");
    auto *bgSens = new QSlider(Qt::Horizontal); bgSens->setRange(0, 100); bgSens->setValue(s.bgSens);
    auto *bgBlur = new QSlider(Qt::Horizontal); bgBlur->setRange(0, 100); bgBlur->setValue(s.bgBlur);
    bf->addRow("Replace with", bgMode); bf->addRow("Preset", bgPreset);
    auto *cr = new QHBoxLayout; cr->addWidget(bgCol); cr->addWidget(bgImg); bf->addRow("", cr);
    bf->addRow("Find person using", bgKey); bf->addRow("", bgCap);
    bf->addRow("Sensitivity", bgSens); bf->addRow("Blur strength", bgBlur);
    left->addWidget(bbox);

    // ---- presets ----
    auto *pbox = new QGroupBox("Presets");
    auto *pl = new QHBoxLayout(pbox);
    auto *presets = new QComboBox;
    auto *saveP = new QPushButton("Save as...");
    auto *delP = new QPushButton("Delete");
    pl->addWidget(presets, 1); pl->addWidget(saveP); pl->addWidget(delP);
    left->addWidget(pbox);
    left->addStretch(1);

    auto refreshPresets = [=]{
        presets->clear();
        QSettings q; q.beginGroup("webcam/presets");
        presets->addItems(q.childKeys());
        q.endGroup();
    };
    refreshPresets();

    // ---- wiring ----
    QObject::connect(enable, &QCheckBox::toggled, w, [=, &s](bool on){ s.enabled = on; commit(); });
    QObject::connect(layout, QOverload<int>::of(&QComboBox::currentIndexChanged), w, [=, &s](int i){ s.layout = i; commit(); });
    QObject::connect(shape,  QOverload<int>::of(&QComboBox::currentIndexChanged), w, [=, &s](int i){ s.shape = i; commit(); });
    QObject::connect(anchor, QOverload<int>::of(&QComboBox::currentIndexChanged), w, [=, &s](int i){ s.anchor = i; commit(); });
    QObject::connect(size,   &QSlider::valueChanged, w, [=, &s](int v){ s.sizePct = v; commit(); });
    QObject::connect(border, &QSlider::valueChanged, w, [=, &s](int v){ s.borderWidth = v; commit(); });
    QObject::connect(bcol,   &QPushButton::clicked, w, [=, &s]{
        const QColor c = QColorDialog::getColor(s.borderColor, w, "Border color");
        if (c.isValid()) { s.borderColor = c; commit(); }
    });
    QObject::connect(anim,   &QCheckBox::toggled, w, [=, &s](bool on){ s.animatedBorder = on; commit(); });
    QObject::connect(shadow, &QCheckBox::toggled, w, [=, &s](bool on){ s.shadow = on; commit(); });
    QObject::connect(mirror, &QCheckBox::toggled, w, [=, &s](bool on){ s.mirror = on; commit(); });
    QObject::connect(zoom,   &QSlider::valueChanged, w, [=, &s](int v){ s.zoomPct = v; commit(); });
    QObject::connect(cam2,   QOverload<int>::of(&QComboBox::currentIndexChanged), w, [=, &s](int){ s.camera2 = cam2->currentData().toInt(); commit(); });
    QObject::connect(bgMode, QOverload<int>::of(&QComboBox::currentIndexChanged), w, [=, &s](int i){ s.bgMode = i; commit(); });
    QObject::connect(bgPreset, QOverload<int>::of(&QComboBox::currentIndexChanged), w, [=, &s](int i){ s.bgPreset = i; commit(); });
    QObject::connect(bgKey,  QOverload<int>::of(&QComboBox::currentIndexChanged), w, [=, &s](int i){ s.bgKey = i; commit(); });
    QObject::connect(bgSens, &QSlider::valueChanged, w, [=, &s](int v){ s.bgSens = v; commit(); });
    QObject::connect(bgBlur, &QSlider::valueChanged, w, [=, &s](int v){ s.bgBlur = v; commit(); });
    QObject::connect(bgCol,  &QPushButton::clicked, w, [=, &s]{
        const QColor c = QColorDialog::getColor(s.bgColor, w, "Background color");
        if (c.isValid()) { s.bgColor = c; commit(); }
    });
    QObject::connect(bgImg,  &QPushButton::clicked, w, [=, &s]{
        const QString f = QFileDialog::getOpenFileName(w, "Background image", s.bgImage, "Images (*.png *.jpg *.jpeg *.bmp *.webp)");
        if (!f.isEmpty()) { s.bgImage = f; commit(); }
    });
    QObject::connect(bgCap, &QPushButton::clicked, w, [=]{
        StudioHost::instance().toast("Step out of the frame - capturing in 3 seconds...", 2);
        QTimer::singleShot(3000, w, [=]{ const_cast<WebcamModule *>(this)->captureBackground(); StudioHost::instance().toast("Background captured", 1); });
    });

    QObject::connect(saveP, &QPushButton::clicked, w, [=, &s]{
        bool ok = false;
        const QString name = QInputDialog::getText(w, "Save preset", "Preset name:", QLineEdit::Normal, QString(), &ok).trimmed();
        if (!ok || name.isEmpty()) return;
        QSettings().setValue("webcam/presets/" + name, s.toString());
        refreshPresets();
        presets->setCurrentText(name);
    });
    QObject::connect(delP, &QPushButton::clicked, w, [=]{
        if (!presets->currentText().isEmpty()) { QSettings().remove("webcam/presets/" + presets->currentText()); refreshPresets(); }
    });
    QObject::connect(presets, QOverload<int>::of(&QComboBox::activated), w, [=, &s](int){
        const bool keepEnabled = s.enabled;
        s = WebcamSettings::fromString(QSettings().value("webcam/presets/" + presets->currentText()).toString());
        s.enabled = keepEnabled;
        layout->setCurrentIndex(s.layout); shape->setCurrentIndex(s.shape); anchor->setCurrentIndex(s.anchor);
        size->setValue(s.sizePct); border->setValue(s.borderWidth); anim->setChecked(s.animatedBorder);
        shadow->setChecked(s.shadow); mirror->setChecked(s.mirror); zoom->setValue(s.zoomPct);
        bgMode->setCurrentIndex(s.bgMode); bgPreset->setCurrentIndex(s.bgPreset); bgKey->setCurrentIndex(s.bgKey);
        bgSens->setValue(s.bgSens); bgBlur->setValue(s.bgBlur);
        commit();
    });
    return w;
}
