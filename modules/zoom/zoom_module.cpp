// ======================= zoom_module.cpp =======================
#include "zoom_module.h"
#include "../core/ffmpeg_job.h"
#include "../core/global_hotkeys.h"
#include "../core/module_window.h"

#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QFile>
#include <QPainter>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QTabWidget>
#include <QTableWidget>
#include <memory>
#include <cmath>

// ===============================================================
// Settings
// ===============================================================
ZoomSettings ZoomSettings::load()
{
    QSettings s;
    ZoomSettings z;
    z.enabled   = s.value("zoom/enabled", false).toBool();
    z.intensity = s.value("zoom/intensity", 180).toInt() / 100.0;
    z.holdMs    = s.value("zoom/hold", 2200).toInt();
    z.tauMs     = s.value("zoom/tau", 260).toInt();
    z.follow    = s.value("zoom/follow", true).toBool();
    z.excluded  = s.value("zoom/excluded").toString();
    return z;
}

void ZoomSettings::save() const
{
    QSettings s;
    s.setValue("zoom/enabled", enabled);
    s.setValue("zoom/intensity", int(intensity * 100));
    s.setValue("zoom/hold", holdMs);
    s.setValue("zoom/tau", tauMs);
    s.setValue("zoom/follow", follow);
    s.setValue("zoom/excluded", excluded);
}

static QList<QRectF> parseExcluded(const QString &text)
{
    QList<QRectF> out;
    for (const QString &line : text.split('\n', Qt::SkipEmptyParts)) {
        const QStringList p = line.split(',');
        if (p.size() != 4) continue;
        out.append(QRectF(p[0].toDouble() / 100.0, p[1].toDouble() / 100.0, p[2].toDouble() / 100.0, p[3].toDouble() / 100.0));
    }
    return out;
}

// ===============================================================
// Live stage
// ===============================================================
void SmartZoomStage::setSettings(const ZoomSettings &s)
{
    m_s = s;
    m_excluded = parseExcluded(s.excluded);
}

bool SmartZoomStage::isExcluded(const QPointF &n) const
{
    for (const QRectF &r : m_excluded)
        if (r.contains(n))
            return true;
    return false;
}

void SmartZoomStage::process(QImage &img, const FrameContext &ctx)
{
    const bool idle = !m_s.enabled && !m_manual && m_request == 0 && m_z <= 1.003;
    if (idle) { m_last = ctx.nowMs; return; }

    const double dt = qBound(1.0, double(ctx.nowMs - m_last), 100.0);
    m_last = ctx.nowMs;
    const QSizeF F(ctx.frameSize);
    const QPointF cur(ctx.cursor.x() / F.width(), ctx.cursor.y() / F.height());

    // automatic: a click starts / extends a zoom
    if (m_s.enabled && ctx.cursorOnScreen && (ctx.pressed[0] || ctx.pressed[1]) && !isExcluded(cur)) {
        m_zt = m_s.intensity;
        m_tx = cur.x(); m_ty = cur.y();
        m_lastActivity = ctx.nowMs;
    }
    // manual hotkey / buttons
    if (m_request == 1) {
        m_manual = true;
        m_zt = m_s.intensity;
        if (ctx.cursorOnScreen) { m_tx = cur.x(); m_ty = cur.y(); }
        m_lastActivity = ctx.nowMs;
    } else if (m_request == -1) {
        m_manual = false;
        m_zt = 1.0;
    }
    m_request = 0;

    // follow the cursor while zoomed (only when it nears the edge: avoids jittery panning)
    if (m_zt > 1.0 && ctx.cursorOnScreen && m_s.follow) {
        const double lim = (0.5 / qMax(1.0, m_z)) * 0.55;
        const double dx = cur.x() - m_cx, dy = cur.y() - m_cy;
        if (std::abs(dx) > lim) m_tx = cur.x() - (dx > 0 ? lim : -lim);
        if (std::abs(dy) > lim) m_ty = cur.y() - (dy > 0 ? lim : -lim);
        if (QLineF(cur, m_prevCur).length() > 0.003)
            m_lastActivity = ctx.nowMs;                 // still working here: stay zoomed
    }
    m_prevCur = cur;

    if (!m_manual && m_zt > 1.0 && ctx.nowMs - m_lastActivity > m_s.holdMs)
        m_zt = 1.0;

    const double a = 1.0 - std::exp(-dt / qMax(60, m_s.tauMs));
    m_z  += (m_zt - m_z) * a;
    m_cx += (m_tx - m_cx) * a * 0.85;
    m_cy += (m_ty - m_cy) * a * 0.85;

    if (m_z < 1.004)
        return;
    const double w = F.width() / m_z, h = F.height() / m_z;
    const double x = qBound(0.0, m_cx * F.width() - w / 2, F.width() - w);
    const double y = qBound(0.0, m_cy * F.height() - h / 2, F.height() - h);
    img = img.copy(QRect(qRound(x), qRound(y), qRound(w), qRound(h)))
              .scaled(ctx.frameSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

// ===============================================================
// Editor helpers
// ===============================================================
QString buildZoomFilter(const QList<ZoomKey> &keys, int W, int H, double R)
{
    if (keys.isEmpty())
        return QString();

    QStringList bumps, cxs, cys;
    for (const ZoomKey &k : keys) {
        const double s = k.start, e = k.start + k.duration;
        const QString x = QString("clip(min((t-%1)/%2,(%3-t)/%2),0,1)")
                              .arg(s, 0, 'f', 3).arg(R, 0, 'f', 3).arg(e, 0, 'f', 3);
        const QString w = QString("(%1*%1*(3-2*%1))").arg(x);                 // smooth in / out
        bumps.append(QString("(%1*%2)").arg(k.scale - 1.0, 0, 'f', 3).arg(w));
        cxs.append(QString("%1*(%2-0.5)").arg(w).arg(k.cx, 0, 'f', 3));
        cys.append(QString("%1*(%2-0.5)").arg(w).arg(k.cy, 0, 'f', 3));
    }
    QString zmax = bumps.first();
    for (int i = 1; i < bumps.size(); ++i)
        zmax = QString("max(%1,%2)").arg(zmax, bumps[i]);

    const QString Z  = QString("(1+%1)").arg(zmax);
    const QString CX = QString("clip(0.5+%1,0,1)").arg(cxs.join('+'));
    const QString CY = QString("clip(0.5+%1,0,1)").arg(cys.join('+'));

    return QString("scale=w='trunc(%1*%2/2)*2':h='trunc(%3*%2/2)*2':eval=frame,"
                   "crop=%1:%3:x='clip(iw*%4-%1/2,0,iw-%1)':y='clip(ih*%5-%3/2,0,ih-%3)'")
        .arg(W).arg(Z).arg(H).arg(CX).arg(CY);
}

QList<ZoomKey> zoomKeysFromCursorJson(const QString &jsonPath, double scale, const QList<QRectF> &excluded)
{
    QList<ZoomKey> keys;
    QFile f(jsonPath);
    if (!f.open(QIODevice::ReadOnly))
        return keys;
    const QJsonArray events = QJsonDocument::fromJson(f.readAll()).object().value("events").toArray();

    struct C { double t, x, y; };
    QList<C> clicks;
    for (const QJsonValue &v : events) {
        const QJsonObject o = v.toObject();
        if (o.value("type").toString() != "click" || o.value("button").toString() == "middle")
            continue;
        const QPointF n(o.value("x").toDouble(), o.value("y").toDouble());
        bool skip = false;
        for (const QRectF &r : excluded) if (r.contains(n)) skip = true;
        if (!skip)
            clicks.append({ o.value("t").toDouble() / 1000.0, n.x(), n.y() });
    }

    // clicks closer than 1.5 s belong to the same zoom
    int i = 0;
    while (i < clicks.size()) {
        int j = i;
        double sx = clicks[i].x, sy = clicks[i].y;
        int n = 1;
        while (j + 1 < clicks.size() && clicks[j + 1].t - clicks[j].t < 1.5) {
            ++j; sx += clicks[j].x; sy += clicks[j].y; ++n;
        }
        ZoomKey k;
        k.start = qMax(0.0, clicks[i].t - 0.35);
        k.duration = (clicks[j].t - clicks[i].t) + 2.0;
        k.scale = scale;
        k.cx = qBound(0.0, sx / n, 1.0);
        k.cy = qBound(0.0, sy / n, 1.0);
        keys.append(k);
        i = j + 1;
    }
    return keys;
}

// ===============================================================
// Module
// ===============================================================
QList<LayerAnim> ZoomModule::animation() const
{
    return {
        { "l2", LayerAnim::Type::Ring, 1.6, 0, 1800, 0.0, 30, 27 },
        { "l3", LayerAnim::Type::Pulse, 0.08, 0, 2200, 0.0, 40, 36 },
    };
}

void ZoomModule::start()
{
    m_settings = ZoomSettings::load();
    m_stage.setSettings(m_settings);
    if (ScreenGrabPipeline *g = StudioHost::instance().services.grabPipeline ? StudioHost::instance().services.grabPipeline() : nullptr)
        g->addStage(&m_stage, 100);                // after the cursor, before the webcam overlay
    registerHotkey();
}

void ZoomModule::registerHotkey()
{
    GlobalHotkeys &g = GlobalHotkeys::instance();
    g.unregisterHotkey(m_hotkey);
    m_hotkey = g.registerHotkey(QKeySequence(QSettings().value("zoom/key", "Ctrl+Alt+Z").toString()),
                                [this]{ m_stage.toggleManual(); });
}

QWidget *ZoomModule::createWindow()
{
    auto *w = new ModuleWindow(this, QSize(920, 740));
    auto *tabs = new QTabWidget;
    w->body()->addWidget(tabs, 1);

    // ================= live tab =================
    auto S = std::make_shared<ZoomSettings>(ZoomSettings::load());
    ZoomSettings &s = *S;
    QObject::connect(w, &QObject::destroyed, w, [S]{});

    auto *live = new QWidget;
    auto *ll = new QVBoxLayout(live);
    auto *enable = new QCheckBox("Zoom automatically into every click while recording");
    enable->setChecked(s.enabled);
    ll->addWidget(enable);
    auto *form = new QFormLayout;
    auto *intensity = new QSlider(Qt::Horizontal); intensity->setRange(120, 300); intensity->setValue(int(s.intensity * 100));
    auto *hold = new QSlider(Qt::Horizontal); hold->setRange(800, 6000); hold->setValue(s.holdMs);
    auto *speed = new QSlider(Qt::Horizontal); speed->setRange(100, 700); speed->setValue(s.tauMs); speed->setInvertedAppearance(true);
    auto *follow = new QCheckBox("Pan smoothly with the cursor while zoomed"); follow->setChecked(s.follow);
    form->addRow("Zoom level", intensity);
    form->addRow("Stay zoomed for", hold);
    form->addRow("Animation speed", speed);
    form->addRow("", follow);
    ll->addLayout(form);

    auto *excl = new QPlainTextEdit(s.excluded);
    excl->setPlaceholderText("Excluded regions - one per line, in percent of the screen:  x,y,w,h\nExample: 0,92,100,8   (ignore clicks on the taskbar)");
    excl->setMaximumHeight(90);
    ll->addWidget(new QLabel("Do not zoom for clicks inside these regions:"));
    ll->addWidget(excl);

    auto *key = new QKeySequenceEdit(QKeySequence(QSettings().value("zoom/key", "Ctrl+Alt+Z").toString()));
    auto *kf = new QFormLayout;
    kf->addRow("Global hotkey: zoom in at the cursor / zoom out", key);
    ll->addLayout(kf);
    auto *manualRow = new QHBoxLayout;
    auto *zin = new QPushButton("Zoom in at cursor now");
    auto *zout = new QPushButton("Zoom out");
    manualRow->addWidget(zin); manualRow->addWidget(zout); manualRow->addStretch(1);
    ll->addLayout(manualRow);
    auto *liveNote = new QLabel("Live zoom is recorded into the video and needs the Compatibility screen capture engine. "
                                "Zoom never exceeds the chosen level and pans only when the cursor reaches the edge of the zoomed area.");
    liveNote->setWordWrap(true);
    liveNote->setStyleSheet("color: gray;");
    ll->addWidget(liveNote);
    ll->addStretch(1);
    tabs->addTab(live, "Live zoom");

    auto commit = [=, &s]{ m_settings = s; m_stage.setSettings(s); s.save(); };
    QObject::connect(enable,    &QCheckBox::toggled, w, [=, &s](bool on){ s.enabled = on; commit(); });
    QObject::connect(intensity, &QSlider::valueChanged, w, [=, &s](int v){ s.intensity = v / 100.0; commit(); });
    QObject::connect(hold,      &QSlider::valueChanged, w, [=, &s](int v){ s.holdMs = v; commit(); });
    QObject::connect(speed,     &QSlider::valueChanged, w, [=, &s](int v){ s.tauMs = v; commit(); });
    QObject::connect(follow,    &QCheckBox::toggled, w, [=, &s](bool on){ s.follow = on; commit(); });
    QObject::connect(excl,      &QPlainTextEdit::textChanged, w, [=, &s]{ s.excluded = excl->toPlainText(); commit(); });
    QObject::connect(key, &QKeySequenceEdit::editingFinished, w, [=]{
        QSettings().setValue("zoom/key", key->keySequence().toString(QKeySequence::PortableText));
        registerHotkey();
    });
    QObject::connect(zin,  &QPushButton::clicked, w, [this]{ m_stage.zoomInAtCursor(); });
    QObject::connect(zout, &QPushButton::clicked, w, [this]{ m_stage.zoomOut(); });

    // ================= editor tab =================
    auto *ed = new QWidget;
    auto *el = new QVBoxLayout(ed);
    auto *pathRow = new QHBoxLayout;
    auto *path = new QLineEdit;
    path->setPlaceholderText("Recording to edit (a cursor data file next to it is needed for automatic zoom points)");
    auto *browse = new QPushButton("Browse...");
    auto *last = new QPushButton("Use last recording");
    pathRow->addWidget(path, 1); pathRow->addWidget(browse); pathRow->addWidget(last);
    el->addLayout(pathRow);

    auto *table = new QTableWidget(0, 5);
    table->setHorizontalHeaderLabels({ "Start (s)", "Length (s)", "Zoom", "Center X %", "Center Y %" });
    table->horizontalHeader()->setStretchLastSection(true);
    el->addWidget(table, 1);

    auto *btnRow = new QHBoxLayout;
    auto *autoBtn = new QPushButton("Create zoom points from clicks");
    auto *addBtn = new QPushButton("Add point");
    auto *delBtn = new QPushButton("Remove selected");
    auto *level = new QSlider(Qt::Horizontal); level->setRange(120, 300); level->setValue(180); level->setFixedWidth(140);
    auto *levelLbl = new QLabel("1.8x");
    btnRow->addWidget(autoBtn); btnRow->addWidget(new QLabel("zoom")); btnRow->addWidget(level); btnRow->addWidget(levelLbl);
    btnRow->addStretch(1); btnRow->addWidget(addBtn); btnRow->addWidget(delBtn);
    el->addLayout(btnRow);

    auto *timeline = new QLabel;
    timeline->setMinimumHeight(34);
    el->addWidget(timeline);

    auto *renderRow = new QHBoxLayout;
    auto *render = new QPushButton("Render zoomed video");
    auto *bar = new QProgressBar; bar->setRange(0, 100);
    auto *status = new QLabel(StudioHost::instance().hasFfmpeg() ? "" : "FFmpeg is needed to render (winget install Gyan.FFmpeg).");
    renderRow->addWidget(render); renderRow->addWidget(bar, 1);
    el->addLayout(renderRow);
    el->addWidget(status);
    tabs->addTab(ed, "Zoom editor");

    auto addRow = [=](const ZoomKey &k){
        const int r = table->rowCount();
        table->insertRow(r);
        const double v[5] = { k.start, k.duration, k.scale, k.cx * 100, k.cy * 100 };
        for (int c = 0; c < 5; ++c)
            table->setItem(r, c, new QTableWidgetItem(QString::number(v[c], 'f', c == 2 ? 2 : 1)));
    };
    auto readKeys = [=]{
        QList<ZoomKey> keys;
        for (int r = 0; r < table->rowCount(); ++r) {
            ZoomKey k;
            k.start = table->item(r, 0)->text().toDouble();
            k.duration = qMax(0.5, table->item(r, 1)->text().toDouble());
            k.scale = qBound(1.1, table->item(r, 2)->text().toDouble(), 4.0);
            k.cx = qBound(0.0, table->item(r, 3)->text().toDouble() / 100.0, 1.0);
            k.cy = qBound(0.0, table->item(r, 4)->text().toDouble() / 100.0, 1.0);
            keys.append(k);
        }
        return keys;
    };
    auto drawTimeline = [=]{
        // simple read-only timeline: purple blocks where zoom is active
        const auto keys = readKeys();
        double total = 1.0;
        for (const ZoomKey &k : keys) total = qMax(total, k.start + k.duration);
        QPixmap pm(qMax(200, timeline->width()), 30);
        pm.fill(QColor("#1A2030"));
        QPainter p(&pm);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#9B6BFF"));
        for (const ZoomKey &k : keys)
            p.drawRoundedRect(QRectF(pm.width() * k.start / total, 4, qMax(3.0, pm.width() * k.duration / total), 22), 4, 4);
        timeline->setPixmap(pm);
    };
    QObject::connect(table, &QTableWidget::itemChanged, w, [=]{ drawTimeline(); });
    QObject::connect(level, &QSlider::valueChanged, w, [=](int v){ levelLbl->setText(QString("%1x").arg(v / 100.0, 0, 'f', 1)); });

    auto loadAuto = [=]{
        table->setRowCount(0);
        const auto keys = zoomKeysFromCursorJson(path->text() + ".cursor.json", level->value() / 100.0, parseExcluded(excl->toPlainText()));
        if (keys.isEmpty()) {
            QMessageBox::information(w, "Smart Zoom", "No cursor data found next to this recording. Turn on 'Save cursor positions...' in "
                                                      "Cursor Studio and record again, or add zoom points manually.");
            return;
        }
        for (const ZoomKey &k : keys) addRow(k);
        drawTimeline();
    };
    QObject::connect(browse, &QPushButton::clicked, w, [=]{
        const QString f = QFileDialog::getOpenFileName(w, "Recording", StudioHost::instance().outputDir(), "Video (*.mp4 *.mkv *.mov *.webm *.avi)");
        if (!f.isEmpty()) { path->setText(f); loadAuto(); }
    });
    QObject::connect(last, &QPushButton::clicked, w, [=]{
        const QString f = StudioHost::instance().lastRecording();
        if (!f.isEmpty()) { path->setText(f); loadAuto(); }
    });
    QObject::connect(autoBtn, &QPushButton::clicked, w, loadAuto);
    QObject::connect(addBtn, &QPushButton::clicked, w, [=]{ addRow(ZoomKey()); drawTimeline(); });
    QObject::connect(delBtn, &QPushButton::clicked, w, [=]{
        const auto rows = table->selectionModel()->selectedRows();
        for (int i = rows.size() - 1; i >= 0; --i) table->removeRow(rows[i].row());
        drawTimeline();
    });

    // ---- render ----
    auto *job = new FfmpegJob(w);
    QObject::connect(job, &FfmpegJob::progress, bar, &QProgressBar::setValue);
    QObject::connect(job, &FfmpegJob::finished, w, [=](bool ok, const QString &err){
        render->setEnabled(true);
        status->setText(ok ? "Done - the zoomed video was saved next to the original." : "Render failed: " + err);
        if (ok) StudioHost::instance().toast("Zoomed video rendered", 1);
    });
    QObject::connect(render, &QPushButton::clicked, w, [=]{
        const StudioHost &h = StudioHost::instance();
        if (!h.hasFfmpeg()) { QMessageBox::warning(w, "Smart Zoom", "FFmpeg was not found. Install it with:  winget install Gyan.FFmpeg"); return; }
        const QString in = path->text();
        if (!QFileInfo::exists(in)) { QMessageBox::warning(w, "Smart Zoom", "Choose a recording first."); return; }
        const auto keys = readKeys();
        if (keys.isEmpty()) { QMessageBox::warning(w, "Smart Zoom", "Add at least one zoom point."); return; }

        const QSize size = FfmpegJob::probeSize(h.ffmpegPath(), in);
        if (!size.isValid()) { QMessageBox::warning(w, "Smart Zoom", "Could not read the video size."); return; }
        const double dur = FfmpegJob::probeDuration(h.ffmpegPath(), in);
        const QString out = QFileInfo(in).dir().filePath(QFileInfo(in).completeBaseName() + "_zoom.mp4");

        QStringList args = { "-i", in, "-vf", buildZoomFilter(keys, size.width() & ~1, size.height() & ~1) };
        args += FfmpegJob::videoCodecArgs(h.ffmpegPath());
        args += { "-c:a", "copy", out };
        render->setEnabled(false);
        bar->setValue(0);
        status->setText("Rendering...");
        job->run(h.ffmpegPath(), args, dur);
    });

    if (!StudioHost::instance().lastRecording().isEmpty())
        path->setText(StudioHost::instance().lastRecording());
    return w;
}
