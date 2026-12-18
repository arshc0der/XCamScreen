// ======================= editor_module.cpp =======================
#include "editor_module.h"
#include "../core/ffmpeg_job.h"
#include "../core/module_window.h"

#include <QAudioOutput>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMediaPlayer>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QTabWidget>
#include <QTimer>
#include <QUrl>
#include <QVideoWidget>
#include <functional>
#include <memory>

// ===============================================================
// Project helpers
// ===============================================================
double EditProject::totalSeconds() const
{
    double t = 0;
    for (const EditClip &c : clips) t += c.length();
    if (fade > 0 && clips.size() > 1) t -= fade * (clips.size() - 1);
    return qMax(0.0, t);
}

namespace {

struct ProbeInfo { double duration = 0; bool hasAudio = false; QSize size; };

ProbeInfo probe(const QString &ffmpeg, const QString &path)
{
    ProbeInfo i;
    QProcess p; p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(ffmpeg, { "-hide_banner", "-i", path });
    p.waitForFinished(10000);
    const QString t = QString::fromUtf8(p.readAll());
    static const QRegularExpression d("Duration:\\s*(\\d+):(\\d+):(\\d+(?:\\.\\d+)?)");
    const auto m = d.match(t);
    if (m.hasMatch()) i.duration = m.captured(1).toInt() * 3600.0 + m.captured(2).toInt() * 60.0 + m.captured(3).toDouble();
    i.hasAudio = t.contains("Audio:");
    static const QRegularExpression s("Video:.*?,\\s*(\\d{2,5})x(\\d{2,5})");
    const auto ms = s.match(t);
    if (ms.hasMatch()) i.size = QSize(ms.captured(1).toInt(), ms.captured(2).toInt());
    return i;
}

QString escPath(const QString &path)
{
    QString p = path; p.replace('\\', '/'); p.replace(':', "\\:"); return p;
}

QString fontFile()
{
    const QStringList candidates = {
        "C:/Windows/Fonts/segoeui.ttf", "C:/Windows/Fonts/arial.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/Library/Fonts/Arial.ttf" };
    for (const QString &c : candidates) if (QFileInfo::exists(c)) return c;
    return QString();
}

QJsonObject clipToJson(const EditClip &c)
{
    QJsonObject o;
    o["path"] = c.path; o["duration"] = c.duration; o["in"] = c.in; o["out"] = c.out; o["hasAudio"] = c.hasAudio;
    o["w"] = c.size.width(); o["h"] = c.size.height();
    o["crop"] = c.crop; o["cx"] = c.cropX; o["cy"] = c.cropY; o["cw"] = c.cropW; o["ch"] = c.cropH;
    return o;
}
EditClip clipFromJson(const QJsonObject &o)
{
    EditClip c;
    c.path = o["path"].toString(); c.duration = o["duration"].toDouble(); c.in = o["in"].toDouble(); c.out = o["out"].toDouble();
    c.hasAudio = o["hasAudio"].toBool(true); c.size = QSize(o["w"].toInt(), o["h"].toInt());
    c.crop = o["crop"].toBool(); c.cropX = o["cx"].toInt(); c.cropY = o["cy"].toInt(); c.cropW = o["cw"].toInt(); c.cropH = o["ch"].toInt();
    return c;
}
QByteArray projectToJson(const EditProject &p)
{
    QJsonObject o; QJsonArray clips, titles;
    for (const auto &c : p.clips) clips.append(clipToJson(c));
    for (const auto &t : p.titles) {
        QJsonObject x; x["text"] = t.text; x["start"] = t.start; x["duration"] = t.duration; x["pos"] = t.position; x["size"] = t.size; x["color"] = t.color.name();
        titles.append(x);
    }
    o["clips"] = clips; o["titles"] = titles; o["music"] = p.music; o["musicVolume"] = p.musicVolume; o["srt"] = p.srt; o["fade"] = p.fade;
    return QJsonDocument(o).toJson();
}
EditProject projectFromJson(const QByteArray &data)
{
    EditProject p;
    const QJsonObject o = QJsonDocument::fromJson(data).object();
    for (const auto &v : o["clips"].toArray()) p.clips.append(clipFromJson(v.toObject()));
    for (const auto &v : o["titles"].toArray()) {
        const QJsonObject x = v.toObject();
        EditTitle t; t.text = x["text"].toString(); t.start = x["start"].toDouble(); t.duration = x["duration"].toDouble(3);
        t.position = x["pos"].toInt(); t.size = x["size"].toInt(48); t.color = QColor(x["color"].toString("#FFFFFF"));
        p.titles.append(t);
    }
    p.music = o["music"].toString(); p.musicVolume = o["musicVolume"].toInt(30); p.srt = o["srt"].toString(); p.fade = o["fade"].toDouble();
    return p;
}

// ---------------------------------------------------------------
// Timeline widget (callbacks instead of signals: no moc needed)
// ---------------------------------------------------------------
class TimelineWidget : public QWidget
{
public:
    const EditProject *project = nullptr;
    int selected = -1;
    double playhead = 0;
    std::function<void(double)> onSeek;

    explicit TimelineWidget(QWidget *parent = nullptr) : QWidget(parent) { setMinimumHeight(150); }

    double scale() const { return (width() - 24.0) / qMax(1.0, project ? project->totalSeconds() : 1.0); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.fillRect(rect(), QColor("#0F131B"));
        if (!project) return;
        const double total = qMax(1.0, project->totalSeconds()), sc = scale();

        // ruler
        p.setPen(QColor("#5A6478"));
        const int step = total > 600 ? 60 : (total > 120 ? 10 : (total > 30 ? 5 : 1));
        for (int s = 0; s <= int(total) + 1; s += step) {
            const int x = 12 + int(s * sc);
            p.drawLine(x, 4, x, 12);
            p.drawText(x + 3, 14, QString("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QChar('0')));
        }
        const char *names[] = { "Video", "Titles", "Music" };
        for (int i = 0; i < 3; ++i) { p.setPen(QColor("#7C879E")); p.drawText(14, 34 + i * 34 + 4, names[i]); }

        // clips
        static const QColor colors[] = { QColor("#6C7BFF"), QColor("#8F9CFF"), QColor("#4F8CFF"), QColor("#7A6CFF") };
        double t = 0;
        for (int i = 0; i < project->clips.size(); ++i) {
            const EditClip &c = project->clips[i];
            const QRectF r(12 + t * sc, 40, qMax(4.0, c.length() * sc), 28);
            p.setPen(i == selected ? QPen(Qt::white, 2) : Qt::NoPen);
            p.setBrush(colors[i % 4]);
            p.drawRoundedRect(r, 5, 5);
            p.setPen(Qt::white);
            p.drawText(r.adjusted(6, 0, -4, 0), Qt::AlignVCenter | Qt::AlignLeft, QFileInfo(c.path).fileName());
            t += c.length() - (project->fade > 0 ? project->fade : 0);
        }
        // titles
        p.setPen(Qt::NoPen); p.setBrush(QColor("#FFC93C"));
        for (const EditTitle &ti : project->titles)
            p.drawRoundedRect(QRectF(12 + ti.start * sc, 76, qMax(4.0, ti.duration * sc), 22), 4, 4);
        // music
        if (!project->music.isEmpty()) {
            p.setBrush(QColor("#34D17A"));
            p.drawRoundedRect(QRectF(12, 110, total * sc, 22), 4, 4);
            p.setPen(Qt::black);
            p.drawText(QRectF(18, 110, total * sc, 22), Qt::AlignVCenter, QFileInfo(project->music).fileName());
        }
        // playhead
        p.setPen(QPen(QColor("#FF3B30"), 2));
        p.drawLine(QPointF(12 + playhead * sc, 4), QPointF(12 + playhead * sc, height() - 4));
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        if (onSeek && project)
            onSeek(qBound(0.0, (e->position().x() - 12.0) / scale(), project->totalSeconds()));
    }
};

QString stampTime(double s)
{
    const int t = int(s);
    return QString("%1:%2.%3").arg(t / 60).arg(t % 60, 2, 10, QChar('0')).arg(int((s - t) * 10));
}

} // namespace

// ===============================================================
// Export builder
// ===============================================================
bool buildEditExport(const EditProject &p, const ExportOptions &o, const QString &ffmpeg, const QString &outFile,
                     QStringList *args, QString *error)
{
    if (p.clips.isEmpty()) { *error = "Add at least one clip."; return false; }
    for (const EditClip &c : p.clips)
        if (!QFileInfo::exists(c.path) || c.length() < 0.1) { *error = "A clip is missing or too short: " + c.path; return false; }

    // output size / fps
    QSize size = o.size;
    if (!size.isValid()) {
        const EditClip &f = p.clips.first();
        size = f.crop ? QSize(f.cropW, f.cropH) : f.size;
        if (!size.isValid()) size = QSize(1920, 1080);
    }
    size = QSize(size.width() & ~1, size.height() & ~1);
    const int W = size.width(), H = size.height(), F = qMax(5, o.fps);

    double T = p.fade;
    for (const EditClip &c : p.clips) T = qMin(T, c.length() / 2.0 - 0.05);
    if (p.clips.size() < 2 || T < 0.1) T = 0;

    QStringList parts;
    QList<double> durs;
    for (int k = 0; k < p.clips.size(); ++k) {
        const EditClip &c = p.clips[k];
        durs << c.length();
        QString v = QString("[%1:v]trim=start=%2:end=%3,setpts=PTS-STARTPTS").arg(k).arg(c.in, 0, 'f', 3).arg(c.out, 0, 'f', 3);
        if (c.crop && c.cropW > 8 && c.cropH > 8)
            v += QString(",crop=%1:%2:%3:%4").arg(c.cropW & ~1).arg(c.cropH & ~1).arg(c.cropX).arg(c.cropY);
        v += QString(",scale=%1:%2:force_original_aspect_ratio=decrease,pad=%1:%2:(ow-iw)/2:(oh-ih)/2,setsar=1,fps=%3,format=yuv420p[v%4]")
                 .arg(W).arg(H).arg(F).arg(k);
        parts << v;
        if (c.hasAudio)
            parts << QString("[%1:a]atrim=start=%2:end=%3,asetpts=PTS-STARTPTS,aresample=48000,aformat=channel_layouts=stereo[a%1]")
                         .arg(k).arg(c.in, 0, 'f', 3).arg(c.out, 0, 'f', 3);
        else
            parts << QString("anullsrc=r=48000:cl=stereo,atrim=duration=%1,asetpts=PTS-STARTPTS[a%2]").arg(c.length(), 0, 'f', 3).arg(k);
    }

    const int n = p.clips.size();
    QString vlast, alast;
    if (T > 0) {
        QString vcur = "v0", acur = "a0";
        double acc = durs[0];
        for (int k = 1; k < n; ++k) {
            parts << QString("[%1][v%2]xfade=transition=fade:duration=%3:offset=%4[xv%2]").arg(vcur).arg(k).arg(T, 0, 'f', 3).arg(acc - k * T, 0, 'f', 3);
            vcur = QString("xv%1").arg(k);
            parts << QString("[%1][a%2]acrossfade=d=%3[xa%2]").arg(acur).arg(k).arg(T, 0, 'f', 3);
            acur = QString("xa%1").arg(k);
            acc += durs[k];
        }
        vlast = vcur; alast = acur;
    } else {
        QString ins;
        for (int k = 0; k < n; ++k) ins += QString("[v%1][a%1]").arg(k);
        parts << ins + QString("concat=n=%1:v=1:a=1[vc][ac]").arg(n);
        vlast = "vc"; alast = "ac";
    }

    // titles (text goes through files: no escaping problems)
    const QString font = fontFile();
    for (int i = 0; i < p.titles.size(); ++i) {
        const EditTitle &t = p.titles[i];
        if (t.text.trimmed().isEmpty()) continue;
        if (font.isEmpty()) { *error = "No font file was found for titles (Windows: Segoe UI / Arial)."; return false; }
        const QString tf = QDir::temp().filePath(QString("xcam_title_%1.txt").arg(i));
        QFile f(tf);
        if (!f.open(QIODevice::WriteOnly)) { *error = "Could not write a temporary file."; return false; }
        f.write(t.text.toUtf8()); f.close();
        const QString y = t.position == 2 ? "60" : (t.position == 1 ? "(h-text_h)/2" : "h-text_h-60");
        const QString out = QString("vt%1").arg(i);
        parts << QString("[%1]drawtext=textfile='%2':fontfile='%3':fontcolor=%4:fontsize=%5:x=(w-text_w)/2:y=%6:"
                         "enable='between(t,%7,%8)':box=1:boxcolor=black@0.5:boxborderw=14[%9]")
                     .arg(vlast, escPath(tf), escPath(font), t.color.name(QColor::HexRgb).replace('#', "0x")).arg(t.size).arg(y)
                     .arg(t.start, 0, 'f', 2).arg(t.start + t.duration, 0, 'f', 2).arg(out);
        vlast = out;
    }
    if (!p.srt.isEmpty() && QFileInfo::exists(p.srt)) {
        parts << QString("[%1]subtitles='%2'[vs]").arg(vlast, escPath(p.srt));
        vlast = "vs";
    }

    // music
    QStringList inputs;
    for (const EditClip &c : p.clips) inputs << "-i" << c.path;
    if (!p.music.isEmpty() && QFileInfo::exists(p.music)) {
        inputs << "-stream_loop" << "-1" << "-i" << p.music;
        parts << QString("[%1:a]volume=%2[m];[%3][m]amix=inputs=2:duration=first:normalize=0[am]")
                     .arg(n).arg(p.musicVolume / 100.0, 0, 'f', 2).arg(alast);
        alast = "am";
    }

    // codecs
    QStringList codec;
    if (o.container == "webm") {
        if (!FfmpegJob::hasEncoder(ffmpeg, "libvpx-vp9")) { *error = "This FFmpeg build has no VP9 encoder (libvpx-vp9). Choose MP4 or MKV."; return false; }
        codec << "-c:v" << "libvpx-vp9";
        if (o.bitrateKbps > 0) codec << "-b:v" << QString("%1k").arg(o.bitrateKbps);
        else codec << "-b:v" << "0" << "-crf" << "32";
        codec << "-pix_fmt" << "yuv420p" << "-c:a" << (FfmpegJob::hasEncoder(ffmpeg, "libopus") ? "libopus" : "libvorbis");
    } else {
        if (o.bitrateKbps > 0) {
            if (FfmpegJob::hasEncoder(ffmpeg, "libx264")) codec << "-c:v" << "libx264" << "-b:v" << QString("%1k").arg(o.bitrateKbps) << "-preset" << "fast" << "-pix_fmt" << "yuv420p";
            else codec << "-c:v" << "mpeg4" << "-b:v" << QString("%1k").arg(o.bitrateKbps) << "-pix_fmt" << "yuv420p";
        } else {
            codec += FfmpegJob::videoCodecArgs(ffmpeg, 18);
        }
        codec << "-c:a" << "aac" << "-b:a" << "192k";
    }

    const QString script = QDir::temp().filePath("xcam_edit_graph.txt");
    QFile sf(script);
    if (!sf.open(QIODevice::WriteOnly)) { *error = "Could not write the filter script."; return false; }
    sf.write(parts.join(";\n").toUtf8()); sf.close();

    *args = inputs;
    *args << "-filter_complex_script" << script << "-map" << QString("[%1]").arg(vlast) << "-map" << QString("[%1]").arg(alast);
    *args += codec;
    *args << outFile;
    return true;
}

// ===============================================================
// Module + window
// ===============================================================
QList<LayerAnim> EditorModule::animation() const
{
    return { { "l4", LayerAnim::Type::SlideX, 26, 0, 3800, 0.0 } };
}

namespace {
struct Ctx
{
    EditProject project;
    int sel = -1;
    bool dirty = false;
};
}

QWidget *EditorModule::createWindow()
{
    auto *w = new ModuleWindow(this, QSize(1360, 920));
    auto C = std::make_shared<Ctx>();
    QObject::connect(w, &QObject::destroyed, w, [C]{});
    EditProject &P = C->project;

    // ---------- widgets ----------
    auto *split = new QSplitter(Qt::Horizontal);

    // left: clips
    auto *left = new QWidget; auto *ll = new QVBoxLayout(left); ll->setContentsMargins(0, 0, 0, 0);
    auto *list = new QListWidget;
    auto *addB = new QPushButton("Add clips..."); auto *delB = new QPushButton("Remove");
    auto *upB = new QPushButton("Up"); auto *downB = new QPushButton("Down"); auto *splitB = new QPushButton("Split at playhead");
    auto *r1 = new QHBoxLayout; r1->addWidget(addB); r1->addWidget(delB);
    auto *r2 = new QHBoxLayout; r2->addWidget(upB); r2->addWidget(downB);
    ll->addWidget(new QLabel("Clips (played in this order)")); ll->addWidget(list, 1); ll->addLayout(r1); ll->addLayout(r2); ll->addWidget(splitB);
    split->addWidget(left);

    // center: preview
    auto *center = new QWidget; auto *cl = new QVBoxLayout(center); cl->setContentsMargins(0, 0, 0, 0);
    auto *video = new QVideoWidget; video->setMinimumSize(520, 292);
    auto *player = new QMediaPlayer(w); auto *audio = new QAudioOutput(w);
    player->setAudioOutput(audio); player->setVideoOutput(video);
    auto *play = new QPushButton("Play"); auto *seek = new QSlider(Qt::Horizontal); auto *timeLbl = new QLabel("0:00.0");
    auto *setIn = new QPushButton("Set In"); auto *setOut = new QPushButton("Set Out"); auto *frame = new QPushButton("Save frame as PNG");
    auto *pr = new QHBoxLayout; pr->addWidget(play); pr->addWidget(seek, 1); pr->addWidget(timeLbl);
    auto *pr2 = new QHBoxLayout; pr2->addWidget(setIn); pr2->addWidget(setOut); pr2->addStretch(1); pr2->addWidget(frame);
    cl->addWidget(video, 1); cl->addLayout(pr); cl->addLayout(pr2);
    split->addWidget(center);

    // right: tabs
    auto *tabs = new QTabWidget;
    // -- clip tab
    auto *clipTab = new QWidget; auto *cf = new QFormLayout(clipTab);
    auto *inSp = new QDoubleSpinBox; auto *outSp = new QDoubleSpinBox;
    for (auto *s : { inSp, outSp }) { s->setDecimals(2); s->setRange(0, 100000); s->setSingleStep(0.1); s->setSuffix(" s"); }
    auto *lenLbl = new QLabel;
    auto *cropChk = new QCheckBox("Crop this clip");
    auto *cx = new QSpinBox, *cy = new QSpinBox, *cw = new QSpinBox, *ch = new QSpinBox;
    for (auto *s : { cx, cy, cw, ch }) s->setRange(0, 16000);
    cf->addRow("In", inSp); cf->addRow("Out", outSp); cf->addRow("Length", lenLbl); cf->addRow("", cropChk);
    cf->addRow("Crop X", cx); cf->addRow("Crop Y", cy); cf->addRow("Crop width", cw); cf->addRow("Crop height", ch);
    tabs->addTab(clipTab, "Clip");
    // -- titles tab
    auto *titleTab = new QWidget; auto *tl = new QVBoxLayout(titleTab);
    auto *tList = new QListWidget; tList->setMaximumHeight(110);
    auto *tAdd = new QPushButton("Add title"); auto *tDel = new QPushButton("Remove title");
    auto *tText = new QLineEdit; auto *tStart = new QDoubleSpinBox; auto *tDur = new QDoubleSpinBox;
    tStart->setRange(0, 100000); tDur->setRange(0.2, 600); tStart->setSuffix(" s"); tDur->setSuffix(" s");
    auto *tPos = new QComboBox; tPos->addItems({ "Bottom", "Middle", "Top" });
    auto *tSize = new QSpinBox; tSize->setRange(14, 200); auto *tColor = new QPushButton("Color");
    auto *tr = new QHBoxLayout; tr->addWidget(tAdd); tr->addWidget(tDel);
    auto *tf = new QFormLayout; tf->addRow("Text / caption", tText); tf->addRow("Starts at", tStart); tf->addRow("Shown for", tDur);
    tf->addRow("Position", tPos); tf->addRow("Size", tSize); tf->addRow("", tColor);
    tl->addWidget(tList); tl->addLayout(tr); tl->addLayout(tf); tl->addStretch(1);
    tabs->addTab(titleTab, "Titles");
    // -- audio tab
    auto *audTab = new QWidget; auto *af = new QFormLayout(audTab);
    auto *music = new QLineEdit; music->setReadOnly(true); auto *musB = new QPushButton("Choose music..."); auto *musX = new QPushButton("Remove");
    auto *musRow = new QHBoxLayout; musRow->addWidget(music, 1); musRow->addWidget(musB); musRow->addWidget(musX);
    auto *musVol = new QSlider(Qt::Horizontal); musVol->setRange(0, 200); musVol->setValue(30);
    auto *srt = new QLineEdit; srt->setReadOnly(true); auto *srtB = new QPushButton("Choose .srt..."); auto *srtX = new QPushButton("Remove");
    auto *srtRow = new QHBoxLayout; srtRow->addWidget(srt, 1); srtRow->addWidget(srtB); srtRow->addWidget(srtX);
    auto *trans = new QComboBox; trans->addItems({ "Hard cut", "Crossfade" });
    auto *transSec = new QDoubleSpinBox; transSec->setRange(0.2, 3.0); transSec->setValue(0.6); transSec->setSuffix(" s");
    af->addRow("Background music", musRow); af->addRow("Music volume", musVol); af->addRow("Subtitles", srtRow);
    af->addRow("Transition", trans); af->addRow("Transition length", transSec);
    tabs->addTab(audTab, "Audio and captions");
    // -- export tab
    auto *expTab = new QWidget; auto *ef = new QFormLayout(expTab);
    auto *fmt = new QComboBox; fmt->addItem("MP4 (H.264 + AAC)", "mp4"); fmt->addItem("MKV (H.264 + AAC)", "mkv"); fmt->addItem("WebM (VP9 + Opus)", "webm");
    auto *res = new QComboBox; res->addItem("Same as first clip", QSize()); res->addItem("3840 x 2160", QSize(3840, 2160)); res->addItem("1920 x 1080", QSize(1920, 1080));
    res->addItem("1280 x 720", QSize(1280, 720)); res->addItem("854 x 480", QSize(854, 480)); res->setCurrentIndex(0);
    auto *fps = new QComboBox; for (int f : { 24, 25, 30, 50, 60 }) fps->addItem(QString("%1 fps").arg(f), f); fps->setCurrentIndex(2);
    auto *kbps = new QSpinBox; kbps->setRange(0, 100000); kbps->setSpecialValueText("Automatic quality"); kbps->setSuffix(" kbps");
    auto *exportB = new QPushButton("Export video");
    exportB->setStyleSheet("font-weight: 700; padding: 8px;");
    ef->addRow("Format", fmt); ef->addRow("Resolution", res); ef->addRow("Frame rate", fps); ef->addRow("Bitrate", kbps); ef->addRow("", exportB);
    tabs->addTab(expTab, "Export");
    split->addWidget(tabs);
    split->setStretchFactor(1, 1);
    w->body()->addWidget(split, 1);

    // timeline + status
    auto *timeline = new TimelineWidget; timeline->project = &P;
    w->body()->addWidget(timeline);
    auto *bottom = new QHBoxLayout;
    auto *saveP = new QPushButton("Save project..."); auto *openP = new QPushButton("Open project...");
    auto *bar = new QProgressBar; bar->setRange(0, 100);
    auto *status = new QLabel("Non-destructive: your original files are never changed.");
    bottom->addWidget(saveP); bottom->addWidget(openP); bottom->addWidget(bar, 1);
    w->body()->addLayout(bottom); w->body()->addWidget(status);

    // ---------- helpers ----------
    auto clipStart = [=, &P](int i){ double t = 0; for (int k = 0; k < i; ++k) t += P.clips[k].length() - (P.fade > 0 ? P.fade : 0); return t; };
    auto refreshList = [=, &P]{
        QSignalBlocker b(list);
        list->clear();
        for (int i = 0; i < P.clips.size(); ++i)
            list->addItem(QString("%1. %2   [%3 - %4]").arg(i + 1).arg(QFileInfo(P.clips[i].path).fileName()).arg(stampTime(P.clips[i].in), stampTime(P.clips[i].out)));
        if (C->sel >= 0 && C->sel < list->count()) list->setCurrentRow(C->sel);
        timeline->selected = C->sel;
        timeline->update();
    };
    auto loadClipControls = [=, &P]{
        QSignalBlocker b1(inSp), b2(outSp), b3(cropChk), b4(cx), b5(cy), b6(cw), b7(ch);
        const bool ok = C->sel >= 0 && C->sel < P.clips.size();
        for (QWidget *x : { (QWidget *)inSp, (QWidget *)outSp, (QWidget *)cropChk, (QWidget *)cx, (QWidget *)cy, (QWidget *)cw, (QWidget *)ch })
            x->setEnabled(ok);
        if (!ok) return;
        const EditClip &c = P.clips[C->sel];
        inSp->setMaximum(c.duration); outSp->setMaximum(c.duration);
        inSp->setValue(c.in); outSp->setValue(c.out);
        lenLbl->setText(QString("%1 s").arg(c.length(), 0, 'f', 2));
        cropChk->setChecked(c.crop);
        cx->setValue(c.cropX); cy->setValue(c.cropY);
        cw->setValue(c.cropW > 0 ? c.cropW : c.size.width()); ch->setValue(c.cropH > 0 ? c.cropH : c.size.height());
    };
    auto selectClip = [=, &P](int i){
        C->sel = (i >= 0 && i < P.clips.size()) ? i : -1;
        refreshList(); loadClipControls();
        if (C->sel >= 0) {
            player->setSource(QUrl::fromLocalFile(P.clips[C->sel].path));
            player->setPosition(qint64(P.clips[C->sel].in * 1000));
        } else player->setSource(QUrl());
    };
    auto changed = [=]{ C->dirty = true; refreshList(); timeline->update(); };

    // ---------- clips ----------
    QObject::connect(addB, &QPushButton::clicked, w, [=, &P]{
        const StudioHost &h = StudioHost::instance();
        if (!h.hasFfmpeg()) { QMessageBox::warning(w, "Editor", "FFmpeg is needed:  winget install Gyan.FFmpeg"); return; }
        const QStringList files = QFileDialog::getOpenFileNames(w, "Add clips", h.outputDir(), "Video (*.mp4 *.mkv *.mov *.webm *.avi *.wmv)");
        for (const QString &f : files) {
            const ProbeInfo pi = probe(h.ffmpegPath(), f);
            if (pi.duration <= 0) { status->setText("Could not read " + f); continue; }
            EditClip c; c.path = f; c.duration = pi.duration; c.in = 0; c.out = pi.duration; c.hasAudio = pi.hasAudio; c.size = pi.size;
            P.clips.append(c);
        }
        selectClip(P.clips.size() - 1);
        C->dirty = true;
    });
    QObject::connect(delB, &QPushButton::clicked, w, [=, &P]{ if (C->sel >= 0) { P.clips.removeAt(C->sel); selectClip(qMin(C->sel, int(P.clips.size()) - 1)); C->dirty = true; } });
    QObject::connect(upB, &QPushButton::clicked, w, [=, &P]{ if (C->sel > 0) { P.clips.swapItemsAt(C->sel, C->sel - 1); selectClip(C->sel - 1); C->dirty = true; } });
    QObject::connect(downB, &QPushButton::clicked, w, [=, &P]{ if (C->sel >= 0 && C->sel + 1 < P.clips.size()) { P.clips.swapItemsAt(C->sel, C->sel + 1); selectClip(C->sel + 1); C->dirty = true; } });
    QObject::connect(list, &QListWidget::currentRowChanged, w, [=](int r){ if (r != C->sel) selectClip(r); });
    QObject::connect(splitB, &QPushButton::clicked, w, [=, &P]{
        if (C->sel < 0) return;
        const double pos = player->position() / 1000.0;
        EditClip &c = P.clips[C->sel];
        if (pos <= c.in + 0.2 || pos >= c.out - 0.2) { status->setText("Move the playhead inside the clip to split it."); return; }
        EditClip second = c; second.in = pos; c.out = pos;
        P.clips.insert(C->sel + 1, second);
        selectClip(C->sel);
        C->dirty = true;
    });

    // ---------- clip properties ----------
    QObject::connect(inSp, QOverload<double>::of(&QDoubleSpinBox::valueChanged), w, [=, &P](double v){
        if (C->sel < 0) return; EditClip &c = P.clips[C->sel]; c.in = qMin(v, c.out - 0.1); lenLbl->setText(QString("%1 s").arg(c.length(), 0, 'f', 2)); changed();
    });
    QObject::connect(outSp, QOverload<double>::of(&QDoubleSpinBox::valueChanged), w, [=, &P](double v){
        if (C->sel < 0) return; EditClip &c = P.clips[C->sel]; c.out = qMax(v, c.in + 0.1); lenLbl->setText(QString("%1 s").arg(c.length(), 0, 'f', 2)); changed();
    });
    auto cropChanged = [=, &P]{
        if (C->sel < 0) return; EditClip &c = P.clips[C->sel];
        c.crop = cropChk->isChecked(); c.cropX = cx->value(); c.cropY = cy->value(); c.cropW = cw->value(); c.cropH = ch->value(); C->dirty = true;
    };
    QObject::connect(cropChk, &QCheckBox::toggled, w, [=](bool){ cropChanged(); });
    for (QSpinBox *s : { cx, cy, cw, ch }) QObject::connect(s, QOverload<int>::of(&QSpinBox::valueChanged), w, [=](int){ cropChanged(); });

    // ---------- player ----------
    QObject::connect(play, &QPushButton::clicked, w, [=]{
        if (player->playbackState() == QMediaPlayer::PlayingState) player->pause(); else player->play();
    });
    QObject::connect(player, &QMediaPlayer::playbackStateChanged, w, [=](QMediaPlayer::PlaybackState s){ play->setText(s == QMediaPlayer::PlayingState ? "Pause" : "Play"); });
    QObject::connect(player, &QMediaPlayer::durationChanged, w, [=](qint64 d){ seek->setRange(0, int(d)); });
    QObject::connect(player, &QMediaPlayer::positionChanged, w, [=, &P](qint64 pos){
        { QSignalBlocker b(seek); seek->setValue(int(pos)); }
        timeLbl->setText(stampTime(pos / 1000.0));
        if (C->sel >= 0 && C->sel < P.clips.size()) {
            const EditClip &c = P.clips[C->sel];
            if (pos / 1000.0 >= c.out - 0.02 && player->playbackState() == QMediaPlayer::PlayingState) player->pause();   // stop at the trim end
            timeline->playhead = clipStart(C->sel) + qBound(0.0, pos / 1000.0 - c.in, c.length());
            timeline->update();
        }
    });
    QObject::connect(seek, &QSlider::sliderMoved, w, [=](int v){ player->setPosition(v); });
    QObject::connect(setIn, &QPushButton::clicked, w, [=]{ if (C->sel >= 0) inSp->setValue(player->position() / 1000.0); });
    QObject::connect(setOut, &QPushButton::clicked, w, [=]{ if (C->sel >= 0) outSp->setValue(player->position() / 1000.0); });
    timeline->onSeek = [=, &P](double t){
        for (int i = 0; i < P.clips.size(); ++i) {
            const double s = clipStart(i);
            if (t >= s && t <= s + P.clips[i].length()) {
                if (i != C->sel) selectClip(i);
                player->setPosition(qint64((P.clips[i].in + t - s) * 1000));
                return;
            }
        }
    };
    QObject::connect(frame, &QPushButton::clicked, w, [=, &P]{
        const StudioHost &h = StudioHost::instance();
        if (C->sel < 0 || !h.hasFfmpeg()) return;
        const QString out = QDir(h.outputDir()).filePath(QString("Frame_%1.png").arg(QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss_zzz")));
        auto *j = new FfmpegJob(w);
        QObject::connect(j, &FfmpegJob::finished, w, [=](bool ok, const QString &){ StudioHost::instance().toast(ok ? "Frame saved: " + out : "Could not save the frame", ok ? 1 : 3); j->deleteLater(); });
        j->run(h.ffmpegPath(), { "-ss", QString::number(player->position() / 1000.0, 'f', 3), "-i", P.clips[C->sel].path, "-frames:v", "1", out }, 0);
    });

    // ---------- titles ----------
    auto refreshTitles = [=, &P]{
        QSignalBlocker b(tList); tList->clear();
        for (const EditTitle &t : P.titles) tList->addItem(QString("%1  (%2 s)").arg(t.text, QString::number(t.start, 'f', 1)));
    };
    auto titleIndex = [=]{ return tList->currentRow(); };
    QObject::connect(tAdd, &QPushButton::clicked, w, [=, &P]{ EditTitle t; t.start = timeline->playhead; P.titles.append(t); refreshTitles(); tList->setCurrentRow(P.titles.size() - 1); changed(); });
    QObject::connect(tDel, &QPushButton::clicked, w, [=, &P]{ const int i = titleIndex(); if (i >= 0) { P.titles.removeAt(i); refreshTitles(); changed(); } });
    QObject::connect(tList, &QListWidget::currentRowChanged, w, [=, &P](int i){
        if (i < 0 || i >= P.titles.size()) return;
        QSignalBlocker b1(tText), b2(tStart), b3(tDur), b4(tPos), b5(tSize);
        const EditTitle &t = P.titles[i];
        tText->setText(t.text); tStart->setValue(t.start); tDur->setValue(t.duration); tPos->setCurrentIndex(t.position); tSize->setValue(t.size);
    });
    auto titleEdit = [=, &P]{
        const int i = titleIndex(); if (i < 0 || i >= P.titles.size()) return;
        EditTitle &t = P.titles[i];
        t.text = tText->text(); t.start = tStart->value(); t.duration = tDur->value(); t.position = tPos->currentIndex(); t.size = tSize->value();
        { QSignalBlocker b(tList); if (auto *it = tList->item(i)) it->setText(QString("%1  (%2 s)").arg(t.text, QString::number(t.start, 'f', 1))); }
        changed();
    };
    QObject::connect(tText, &QLineEdit::textEdited, w, [=](const QString &){ titleEdit(); });
    QObject::connect(tStart, QOverload<double>::of(&QDoubleSpinBox::valueChanged), w, [=](double){ titleEdit(); });
    QObject::connect(tDur, QOverload<double>::of(&QDoubleSpinBox::valueChanged), w, [=](double){ titleEdit(); });
    QObject::connect(tPos, QOverload<int>::of(&QComboBox::currentIndexChanged), w, [=](int){ titleEdit(); });
    QObject::connect(tSize, QOverload<int>::of(&QSpinBox::valueChanged), w, [=](int){ titleEdit(); });
    QObject::connect(tColor, &QPushButton::clicked, w, [=, &P]{
        const int i = titleIndex(); if (i < 0 || i >= P.titles.size()) return;
        const QColor c = QColorDialog::getColor(P.titles[i].color, w, "Title color");
        if (c.isValid()) { P.titles[i].color = c; changed(); }
    });

    // ---------- audio / captions ----------
    QObject::connect(musB, &QPushButton::clicked, w, [=, &P]{
        const QString f = QFileDialog::getOpenFileName(w, "Music", QString(), "Audio (*.mp3 *.wav *.flac *.m4a *.ogg *.aac)");
        if (!f.isEmpty()) { P.music = f; music->setText(f); changed(); }
    });
    QObject::connect(musX, &QPushButton::clicked, w, [=, &P]{ P.music.clear(); music->clear(); changed(); });
    QObject::connect(musVol, &QSlider::valueChanged, w, [=, &P](int v){ P.musicVolume = v; C->dirty = true; });
    QObject::connect(srtB, &QPushButton::clicked, w, [=, &P]{
        const QString f = QFileDialog::getOpenFileName(w, "Subtitles", QString(), "Subtitles (*.srt)");
        if (!f.isEmpty()) { P.srt = f; srt->setText(f); C->dirty = true; }
    });
    QObject::connect(srtX, &QPushButton::clicked, w, [=, &P]{ P.srt.clear(); srt->clear(); C->dirty = true; });
    auto fadeChanged = [=, &P]{ P.fade = trans->currentIndex() == 1 ? transSec->value() : 0.0; changed(); };
    QObject::connect(trans, QOverload<int>::of(&QComboBox::currentIndexChanged), w, [=](int){ fadeChanged(); });
    QObject::connect(transSec, QOverload<double>::of(&QDoubleSpinBox::valueChanged), w, [=](double){ fadeChanged(); });

    // ---------- export ----------
    auto *job = new FfmpegJob(w);
    QObject::connect(job, &FfmpegJob::progress, bar, &QProgressBar::setValue);
    QObject::connect(exportB, &QPushButton::clicked, w, [=, &P]{
        const StudioHost &h = StudioHost::instance();
        if (!h.hasFfmpeg()) { QMessageBox::warning(w, "Editor", "FFmpeg is needed:  winget install Gyan.FFmpeg"); return; }
        ExportOptions o;
        o.container = fmt->currentData().toString();
        o.size = res->currentData().toSize();
        o.fps = fps->currentData().toInt();
        o.bitrateKbps = kbps->value();
        const QString out = QDir(h.outputDir()).filePath(QString("Edit_%1.%2").arg(QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss"), o.container));
        QStringList args; QString err;
        if (!buildEditExport(P, o, h.ffmpegPath(), out, &args, &err)) { QMessageBox::warning(w, "Editor", err); return; }
        QObject::disconnect(job, &FfmpegJob::finished, nullptr, nullptr);
        QObject::connect(job, &FfmpegJob::finished, w, [=](bool ok, const QString &e){
            exportB->setEnabled(true);
            status->setText(ok ? "Exported: " + out : "Export failed: " + e.left(300));
            StudioHost::instance().toast(ok ? "Video exported" : "Export failed", ok ? 1 : 3);
        });
        exportB->setEnabled(false); bar->setValue(0); status->setText("Exporting...");
        job->run(h.ffmpegPath(), args, P.totalSeconds());
    });

    // ---------- projects + autosave ----------
    auto loadProject = [=, &P](const EditProject &np){
        P = np;
        music->setText(P.music); srt->setText(P.srt); musVol->setValue(P.musicVolume);
        trans->setCurrentIndex(P.fade > 0 ? 1 : 0);
        if (P.fade > 0) transSec->setValue(P.fade);
        refreshTitles(); selectClip(P.clips.isEmpty() ? -1 : 0);
    };
    QObject::connect(saveP, &QPushButton::clicked, w, [=, &P]{
        const QString f = QFileDialog::getSaveFileName(w, "Save project", StudioHost::instance().outputDir() + "/project.xcamproj", "XCamScreen project (*.xcamproj)");
        if (f.isEmpty()) return;
        QFile file(f); if (file.open(QIODevice::WriteOnly)) { file.write(projectToJson(P)); status->setText("Project saved."); }
    });
    QObject::connect(openP, &QPushButton::clicked, w, [=]{
        const QString f = QFileDialog::getOpenFileName(w, "Open project", StudioHost::instance().outputDir(), "XCamScreen project (*.xcamproj)");
        QFile file(f); if (!f.isEmpty() && file.open(QIODevice::ReadOnly)) loadProject(projectFromJson(file.readAll()));
    });
    const QString autosave = QDir(StudioHost::instance().outputDir()).filePath("XCamScreen_editor_autosave.json");
    auto *auto_ = new QTimer(w);
    auto_->setInterval(15000);
    QObject::connect(auto_, &QTimer::timeout, w, [=, &P]{
        if (!C->dirty || P.clips.isEmpty()) return;
        QFile f(autosave);
        if (f.open(QIODevice::WriteOnly)) { f.write(projectToJson(P)); C->dirty = false; }
    });
    auto_->start();

    QFile rf(autosave);
    if (rf.exists() && rf.open(QIODevice::ReadOnly)) {
        const EditProject prev = projectFromJson(rf.readAll());
        if (!prev.clips.isEmpty() &&
            QMessageBox::question(w, "Editor", "A project from your last session was recovered. Open it?") == QMessageBox::Yes)
            loadProject(prev);
    }
    // start with the last recording as the first clip (if any)
    if (P.clips.isEmpty() && !StudioHost::instance().lastRecording().isEmpty() && StudioHost::instance().hasFfmpeg()) {
        const QString f = StudioHost::instance().lastRecording();
        const ProbeInfo pi = probe(StudioHost::instance().ffmpegPath(), f);
        if (pi.duration > 0) {
            EditClip c; c.path = f; c.duration = pi.duration; c.in = 0; c.out = pi.duration; c.hasAudio = pi.hasAudio; c.size = pi.size;
            P.clips.append(c);
            selectClip(0);
        }
    }
    refreshList();
    return w;
}
