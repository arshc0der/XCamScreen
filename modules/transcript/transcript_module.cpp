// ======================= transcript_module.cpp =======================
#include "transcript_module.h"
#include "../core/ffmpeg_job.h"
#include "../core/module_window.h"
#include "../core/third_party.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include <QTableWidget>
#include <QTextStream>
#include <QThread>
#include <algorithm>

// ===============================================================
// SRT / VTT helpers
// ===============================================================
namespace {
double parseTime(const QString &t)
{
    static const QRegularExpression re("(\\d+):(\\d+):(\\d+)[,.](\\d+)");
    const auto m = re.match(t);
    if (!m.hasMatch()) return 0;
    return m.captured(1).toInt() * 3600.0 + m.captured(2).toInt() * 60.0 + m.captured(3).toInt()
           + m.captured(4).leftJustified(3, '0').left(3).toInt() / 1000.0;
}
QString fmtTime(double s, QChar sep)
{
    if (s < 0) s = 0;
    const int ms = int(qRound64(s * 1000.0));
    return QString("%1:%2:%3%4%5").arg(ms / 3600000, 2, 10, QChar('0')).arg((ms / 60000) % 60, 2, 10, QChar('0'))
        .arg((ms / 1000) % 60, 2, 10, QChar('0')).arg(sep).arg(ms % 1000, 3, 10, QChar('0'));
}
}

QList<TranscriptSegment> parseSrt(const QString &srt)
{
    QList<TranscriptSegment> out;
    const QStringList blocks = QString(srt).replace("\r\n", "\n").split(QRegularExpression("\n\\s*\n"), Qt::SkipEmptyParts);
    for (const QString &b : blocks) {
        const QStringList lines = b.split('\n');
        int ti = -1;
        for (int i = 0; i < lines.size() && i < 3; ++i)
            if (lines[i].contains("-->")) { ti = i; break; }
        if (ti < 0) continue;
        const QStringList times = lines[ti].split("-->");
        if (times.size() != 2) continue;
        TranscriptSegment s;
        s.start = parseTime(times[0]);
        s.end = parseTime(times[1]);
        s.text = lines.mid(ti + 1).join('\n').trimmed();
        out.append(s);
    }
    return out;
}

QString toSrt(const QList<TranscriptSegment> &segs)
{
    QString out; int n = 1;
    for (const auto &s : segs) {
        if (s.deleted || s.text.trimmed().isEmpty()) continue;
        out += QString("%1\n%2 --> %3\n%4\n\n").arg(n++).arg(fmtTime(s.start, ',')).arg(fmtTime(s.end, ',')).arg(s.text.trimmed());
    }
    return out;
}

QString toVtt(const QList<TranscriptSegment> &segs)
{
    QString out = "WEBVTT\n\n";
    for (const auto &s : segs) {
        if (s.deleted || s.text.trimmed().isEmpty()) continue;
        out += QString("%1 --> %2\n%3\n\n").arg(fmtTime(s.start, '.')).arg(fmtTime(s.end, '.')).arg(s.text.trimmed());
    }
    return out;
}

QString toTxt(const QList<TranscriptSegment> &segs)
{
    QStringList lines;
    for (const auto &s : segs)
        if (!s.deleted && !s.text.trimmed().isEmpty())
            lines << s.text.trimmed().replace('\n', ' ');
    return lines.join('\n');
}

QString chaptersFrom(const QList<TranscriptSegment> &segs, double minGap)
{
    QStringList out;
    double prevEnd = -1e9;
    for (const auto &s : segs) {
        if (s.deleted || s.text.trimmed().isEmpty()) continue;
        if (out.isEmpty() || s.start - prevEnd >= minGap) {
            const QStringList words = s.text.simplified().split(' ');
            QString title = words.mid(0, 6).join(' ');
            if (words.size() > 6) title += "...";
            const int t = int(s.start);
            const QString stamp = t >= 3600 ? QString("%1:%2:%3").arg(t / 3600).arg((t / 60) % 60, 2, 10, QChar('0')).arg(t % 60, 2, 10, QChar('0'))
                                            : QString("%1:%2").arg(t / 60, 2, 10, QChar('0')).arg(t % 60, 2, 10, QChar('0'));
            out << stamp + " " + title;
        }
        prevEnd = s.end;
    }
    return out.join('\n');
}

QString buildCutFilter(const QList<TranscriptSegment> &segs, double total, bool hasAudio, int *keptCount)
{
    // ranges to delete, merged
    QList<QPair<double, double>> del;
    for (const auto &s : segs)
        if (s.deleted && s.end > s.start)
            del.append({ s.start, s.end });
    std::sort(del.begin(), del.end());
    QList<QPair<double, double>> merged;
    for (const auto &d : del) {
        if (!merged.isEmpty() && d.first <= merged.last().second) merged.last().second = qMax(merged.last().second, d.second);
        else merged.append(d);
    }
    // ranges to keep
    QList<QPair<double, double>> keep;
    double cur = 0;
    for (const auto &d : merged) {
        if (d.first - cur > 0.05) keep.append({ cur, d.first });
        cur = qMax(cur, d.second);
    }
    if (total - cur > 0.05) keep.append({ cur, total });
    if (keptCount) *keptCount = keep.size();
    if (keep.isEmpty()) return QString();

    QString f; QString concatIn;
    for (int i = 0; i < keep.size(); ++i) {
        f += QString("[0:v]trim=start=%1:end=%2,setpts=PTS-STARTPTS[v%3];").arg(keep[i].first, 0, 'f', 3).arg(keep[i].second, 0, 'f', 3).arg(i);
        if (hasAudio)
            f += QString("[0:a]atrim=start=%1:end=%2,asetpts=PTS-STARTPTS[a%3];").arg(keep[i].first, 0, 'f', 3).arg(keep[i].second, 0, 'f', 3).arg(i);
        concatIn += QString("[v%1]").arg(i) + (hasAudio ? QString("[a%1]").arg(i) : QString());
    }
    f += concatIn + QString("concat=n=%1:v=1:a=%2[v]%3").arg(keep.size()).arg(hasAudio ? 1 : 0).arg(hasAudio ? "[a]" : "");
    return f;
}

QString escapeFilterPath(const QString &path)
{
    QString p = path;
    p.replace('\\', '/');
    p.replace(':', "\\:");
    return p;
}

// ===============================================================
// Module
// ===============================================================
QList<LayerAnim> TranscriptModule::animation() const
{
    return {
        { "l1", LayerAnim::Type::Reveal, 1, 0, 3000, 0.00 },
        { "l2", LayerAnim::Type::Reveal, 1, 0, 3000, 0.12 },
        { "l3", LayerAnim::Type::Reveal, 1, 0, 3000, 0.24 },
        { "l4", LayerAnim::Type::Blink, 1, 0, 800, 0.0 },
    };
}

QWidget *TranscriptModule::createWindow()
{
    auto *w = new ModuleWindow(this, QSize(1040, 820));
    QSettings s;

    // ---- media ----
    auto *mediaRow = new QHBoxLayout;
    auto *media = new QLineEdit; media->setPlaceholderText("Recording to transcribe (video or audio)");
    auto *mBrowse = new QPushButton("Browse...");
    auto *mLast = new QPushButton("Use last recording");
    mediaRow->addWidget(media, 1); mediaRow->addWidget(mBrowse); mediaRow->addWidget(mLast);
    w->body()->addLayout(mediaRow);

    // ---- engine ----
    auto *ebox = new QGroupBox("Offline transcription engine (whisper.cpp)");
    auto *ef = new QFormLayout(ebox);
    auto pick = [](const QString &saved, const QString &bundled){ return (!saved.isEmpty() && QFileInfo::exists(saved)) ? saved : bundled; };
    auto *exe = new QLineEdit(pick(s.value("transcript/whisper").toString(), ThirdParty::whisperExe()));
    exe->setPlaceholderText("whisper-cli.exe  (from the whisper.cpp releases)");
    auto *exeB = new QPushButton("Browse...");
    auto *exeRow = new QHBoxLayout; exeRow->addWidget(exe, 1); exeRow->addWidget(exeB);
    auto *model = new QLineEdit(pick(s.value("transcript/model").toString(), ThirdParty::whisperModel()));
    model->setPlaceholderText("ggml-base.bin  (a Whisper model you downloaded)");
    auto *modelB = new QPushButton("Browse...");
    auto *modelRow = new QHBoxLayout; modelRow->addWidget(model, 1); modelRow->addWidget(modelB);
    auto *lang = new QComboBox;
    const QPair<const char *, const char *> langs[] = { { "Detect automatically", "auto" }, { "English", "en" }, { "Hindi", "hi" }, { "Spanish", "es" },
        { "French", "fr" }, { "German", "de" }, { "Portuguese", "pt" }, { "Italian", "it" }, { "Russian", "ru" }, { "Japanese", "ja" },
        { "Chinese", "zh" }, { "Korean", "ko" }, { "Arabic", "ar" }, { "Turkish", "tr" }, { "Indonesian", "id" } };
    for (const auto &l : langs) lang->addItem(l.first, l.second);
    lang->setCurrentIndex(qMax(0, lang->findData(s.value("transcript/lang", "auto").toString())));
    auto *go = new QPushButton("Transcribe");
    ef->addRow("Program", exeRow); ef->addRow("Model", modelRow); ef->addRow("Language", lang); ef->addRow("", go);
    auto *privacy = new QLabel("Everything stays on your PC. No audio is uploaded. Without whisper you can still import an existing .srt file below.");
    privacy->setWordWrap(true); privacy->setStyleSheet("color: gray;");
    ef->addRow("", privacy);
    w->body()->addWidget(ebox);

    // ---- table ----
    auto *table = new QTableWidget(0, 4);
    table->setHorizontalHeaderLabels({ "Cut", "Start", "End", "Text" });
    table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    table->setColumnWidth(0, 44); table->setColumnWidth(1, 100); table->setColumnWidth(2, 100);
    w->body()->addWidget(table, 1);

    // ---- actions ----
    auto *row1 = new QHBoxLayout;
    auto *imp = new QPushButton("Import .srt...");
    auto *eSrt = new QPushButton("Export SRT"); auto *eVtt = new QPushButton("Export VTT"); auto *eTxt = new QPushButton("Export TXT");
    auto *chap = new QPushButton("Chapters...");
    auto *gap = new QSpinBox; gap->setRange(2, 120); gap->setValue(6); gap->setSuffix(" s pause");
    row1->addWidget(imp); row1->addStretch(1); row1->addWidget(eSrt); row1->addWidget(eVtt); row1->addWidget(eTxt);
    row1->addWidget(chap); row1->addWidget(gap);
    w->body()->addLayout(row1);

    auto *row2 = new QHBoxLayout;
    auto *cut = new QPushButton("Render video without the 'Cut' sections");
    auto *style = new QComboBox; style->addItems({ "Classic (white, outline)", "Yellow", "Boxed (dark box)", "Minimal" });
    auto *pos = new QComboBox; pos->addItems({ "Bottom", "Middle", "Top" });
    auto *size = new QSlider(Qt::Horizontal); size->setRange(14, 44); size->setValue(22); size->setFixedWidth(110);
    auto *burn = new QPushButton("Burn subtitles into video");
    row2->addWidget(cut); row2->addStretch(1);
    row2->addWidget(new QLabel("Subtitle style")); row2->addWidget(style); row2->addWidget(pos); row2->addWidget(size); row2->addWidget(burn);
    w->body()->addLayout(row2);

    auto *bar = new QProgressBar; bar->setRange(0, 100);
    auto *log = new QLabel; log->setWordWrap(true);
    w->body()->addWidget(bar); w->body()->addWidget(log);

    // ---- model <-> table ----
    auto readSegments = [=]{
        QList<TranscriptSegment> segs;
        for (int r = 0; r < table->rowCount(); ++r) {
            TranscriptSegment g;
            g.deleted = table->item(r, 0)->checkState() == Qt::Checked;
            g.start = parseTime(table->item(r, 1)->text());
            g.end = parseTime(table->item(r, 2)->text());
            g.text = table->item(r, 3)->text();
            segs.append(g);
        }
        return segs;
    };
    auto fill = [=](const QList<TranscriptSegment> &segs){
        table->setRowCount(0);
        for (const auto &g : segs) {
            const int r = table->rowCount();
            table->insertRow(r);
            auto *c = new QTableWidgetItem; c->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled); c->setCheckState(g.deleted ? Qt::Checked : Qt::Unchecked);
            table->setItem(r, 0, c);
            table->setItem(r, 1, new QTableWidgetItem(fmtTime(g.start, ',')));
            table->setItem(r, 2, new QTableWidgetItem(fmtTime(g.end, ',')));
            table->setItem(r, 3, new QTableWidgetItem(g.text));
        }
    };
    auto saveText = [=](const QString &suggest, const QString &filter, const QString &content){
        const QString f = QFileDialog::getSaveFileName(w, "Save", suggest, filter);
        if (f.isEmpty()) return;
        QFile file(f);
        if (file.open(QIODevice::WriteOnly)) { file.write(content.toUtf8()); log->setText("Saved " + f); }
    };
    auto baseName = [=]{ return QFileInfo(media->text()).dir().filePath(QFileInfo(media->text()).completeBaseName()); };

    // ---- wiring: files ----
    QObject::connect(mBrowse, &QPushButton::clicked, w, [=]{
        const QString f = QFileDialog::getOpenFileName(w, "Recording", StudioHost::instance().outputDir(), "Media (*.mp4 *.mkv *.mov *.webm *.avi *.wav *.mp3 *.m4a *.flac)");
        if (!f.isEmpty()) media->setText(f);
    });
    QObject::connect(mLast, &QPushButton::clicked, w, [=]{ media->setText(StudioHost::instance().lastRecording()); });
    QObject::connect(exeB, &QPushButton::clicked, w, [=]{
        const QString f = QFileDialog::getOpenFileName(w, "whisper-cli.exe", exe->text(), "Programs (*.exe);;All files (*)");
        if (!f.isEmpty()) exe->setText(f);
    });
    QObject::connect(modelB, &QPushButton::clicked, w, [=]{
        const QString f = QFileDialog::getOpenFileName(w, "Whisper model", model->text(), "Whisper models (*.bin);;All files (*)");
        if (!f.isEmpty()) model->setText(f);
    });
    QObject::connect(imp, &QPushButton::clicked, w, [=]{
        const QString f = QFileDialog::getOpenFileName(w, "Subtitles", QString(), "Subtitles (*.srt)");
        if (f.isEmpty()) return;
        QFile file(f);
        if (file.open(QIODevice::ReadOnly)) fill(parseSrt(QString::fromUtf8(file.readAll())));
    });
    QObject::connect(eSrt, &QPushButton::clicked, w, [=]{ saveText(baseName() + ".srt", "SubRip (*.srt)", toSrt(readSegments())); });
    QObject::connect(eVtt, &QPushButton::clicked, w, [=]{ saveText(baseName() + ".vtt", "WebVTT (*.vtt)", toVtt(readSegments())); });
    QObject::connect(eTxt, &QPushButton::clicked, w, [=]{ saveText(baseName() + ".txt", "Text (*.txt)", toTxt(readSegments())); });
    QObject::connect(chap, &QPushButton::clicked, w, [=]{
        const QString text = chaptersFrom(readSegments(), gap->value());
        auto *dlg = new QDialog(w);
        dlg->setWindowTitle("Chapters (paste into your video description)");
        dlg->resize(520, 380);
        auto *l = new QVBoxLayout(dlg);
        auto *edit = new QPlainTextEdit(text.isEmpty() ? "No transcript yet." : text);
        auto *copy = new QPushButton("Copy to clipboard");
        QObject::connect(copy, &QPushButton::clicked, dlg, [=]{ QApplication::clipboard()->setText(edit->toPlainText()); });
        l->addWidget(new QLabel("Chapters start where there is a pause of at least the chosen length. Titles are the first words of that sentence - edit them freely."));
        l->addWidget(edit); l->addWidget(copy);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        dlg->show();
    });

    // ---- transcription (whisper.cpp) ----
    auto *job = new FfmpegJob(w);
    auto *whisper = new QProcess(w);
    whisper->setProcessChannelMode(QProcess::MergedChannels);
    QObject::connect(job, &FfmpegJob::progress, bar, &QProgressBar::setValue);
    QObject::connect(whisper, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), w, [=](int code, QProcess::ExitStatus){
        go->setEnabled(true);
        bar->setValue(100);
        const QString srtPath = QDir(QFileInfo(media->text()).dir()).filePath(QFileInfo(media->text()).completeBaseName() + "_transcript.srt");
        QFile f(srtPath);
        if (code == 0 && f.open(QIODevice::ReadOnly)) {
            fill(parseSrt(QString::fromUtf8(f.readAll())));
            log->setText("Transcript ready - edit the text, tick 'Cut' to remove sections, then export.");
        } else {
            log->setText("Transcription failed: " + QString::fromUtf8(whisper->readAll()).right(300));
        }
    });
    QObject::connect(go, &QPushButton::clicked, w, [=]{
        QSettings q;
        q.setValue("transcript/whisper", exe->text()); q.setValue("transcript/model", model->text());
        q.setValue("transcript/lang", lang->currentData().toString());
        const StudioHost &h = StudioHost::instance();
        if (!h.hasFfmpeg()) { QMessageBox::warning(w, "Transcript", "FFmpeg is needed to prepare the audio.\nInstall it with:  winget install Gyan.FFmpeg"); return; }
        if (!QFileInfo::exists(media->text())) { QMessageBox::warning(w, "Transcript", "Choose a recording first."); return; }
        if (!QFileInfo::exists(exe->text()))   exe->setText(ThirdParty::whisperExe());          // thirdparty/whisper/
        if (!QFileInfo::exists(model->text())) model->setText(ThirdParty::whisperModel());
        if (!QFileInfo::exists(exe->text()) || !QFileInfo::exists(model->text())) {
            QMessageBox::information(w, "Transcript",
                "Offline transcription needs two downloads:\n\n"
                "1. whisper-cli.exe from the whisper.cpp releases (github.com/ggml-org/whisper.cpp)\n"
                "2. a model file, e.g. ggml-base.bin\n\n"
                "Easiest: copy both into the  thirdparty/whisper  folder - they are found automatically.\n"
                "Or select them above. You can also import an existing .srt file.");
            return;
        }
        go->setEnabled(false);
        log->setText("Preparing audio...");
        const QString wav = QDir::temp().filePath("xcam_transcript.wav");
        QObject::disconnect(job, nullptr, nullptr, nullptr);
        QObject::connect(job, &FfmpegJob::progress, bar, &QProgressBar::setValue);
        QObject::connect(job, &FfmpegJob::finished, w, [=](bool ok, const QString &err){
            if (!ok) { go->setEnabled(true); log->setText("Audio extraction failed: " + err.left(200)); return; }
            log->setText("Transcribing (this can take a few minutes)...");
            bar->setRange(0, 0);                                   // busy indicator
            const QString out = QDir(QFileInfo(media->text()).dir()).filePath(QFileInfo(media->text()).completeBaseName() + "_transcript");
            QObject::connect(whisper, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), bar, [bar]{ bar->setRange(0, 100); }, Qt::SingleShotConnection);
            whisper->start(exe->text(), { "-m", model->text(), "-f", wav, "-l", lang->currentData().toString(), "-osrt", "-of", out,
                                          "-t", QString::number(qMax(2, QThread::idealThreadCount() / 2)) });
        });
        job->run(h.ffmpegPath(), { "-i", media->text(), "-vn", "-ac", "1", "-ar", "16000", "-c:a", "pcm_s16le", wav },
                 FfmpegJob::probeDuration(h.ffmpegPath(), media->text()));
    });

    // ---- cut + burn ----
    auto runRender = [=](const QStringList &args, const QString &out){
        const StudioHost &h = StudioHost::instance();
        QObject::disconnect(job, nullptr, nullptr, nullptr);
        QObject::connect(job, &FfmpegJob::progress, bar, &QProgressBar::setValue);
        QObject::connect(job, &FfmpegJob::finished, w, [=](bool ok, const QString &err){
            log->setText(ok ? "Saved " + out : "Render failed: " + err.left(240));
            if (ok) StudioHost::instance().toast("Video saved", 1);
        });
        bar->setValue(0);
        log->setText("Rendering...");
        job->run(h.ffmpegPath(), args, FfmpegJob::probeDuration(h.ffmpegPath(), media->text()));
    };
    QObject::connect(cut, &QPushButton::clicked, w, [=]{
        const StudioHost &h = StudioHost::instance();
        if (!h.hasFfmpeg() || !QFileInfo::exists(media->text())) { QMessageBox::warning(w, "Transcript", "FFmpeg and a recording are needed."); return; }
        const double total = FfmpegJob::probeDuration(h.ffmpegPath(), media->text());
        int kept = 0;
        // does the file have audio? (probe: ask ffmpeg for audio streams)
        QProcess p; p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(h.ffmpegPath(), { "-hide_banner", "-i", media->text() }); p.waitForFinished(8000);
        const bool hasAudio = QString::fromUtf8(p.readAll()).contains("Audio:");
        const QString filter = buildCutFilter(readSegments(), total, hasAudio, &kept);
        if (filter.isEmpty()) { QMessageBox::information(w, "Transcript", "Nothing would be left. Untick some 'Cut' rows."); return; }
        const QString out = baseName() + "_cut.mp4";
        QStringList args = { "-i", media->text(), "-filter_complex", filter, "-map", "[v]" };
        if (hasAudio) args << "-map" << "[a]";
        args += FfmpegJob::videoCodecArgs(h.ffmpegPath(), 20);
        if (hasAudio) args << "-c:a" << "aac";
        args << out;
        runRender(args, out);
    });
    QObject::connect(burn, &QPushButton::clicked, w, [=]{
        const StudioHost &h = StudioHost::instance();
        if (!h.hasFfmpeg() || !QFileInfo::exists(media->text())) { QMessageBox::warning(w, "Transcript", "FFmpeg and a recording are needed."); return; }
        const QString srt = baseName() + "_edited.srt";
        QFile f(srt);
        if (!f.open(QIODevice::WriteOnly)) return;
        f.write(toSrt(readSegments()).toUtf8()); f.close();

        static const char *styles[] = {
            "PrimaryColour=&H00FFFFFF,OutlineColour=&H00000000,BorderStyle=1,Outline=2,Shadow=0",
            "PrimaryColour=&H0000FFFF,OutlineColour=&H00000000,BorderStyle=1,Outline=2,Shadow=0",
            "PrimaryColour=&H00FFFFFF,BackColour=&HA0000000,BorderStyle=3,Outline=1,Shadow=0",
            "PrimaryColour=&H00FFFFFF,OutlineColour=&H00000000,BorderStyle=1,Outline=0,Shadow=1" };
        static const int align[] = { 2, 5, 8 };
        const QString force = QString("FontName=Arial,FontSize=%1,%2,Alignment=%3,MarginV=%4")
                                  .arg(size->value()).arg(styles[qBound(0, style->currentIndex(), 3)])
                                  .arg(align[qBound(0, pos->currentIndex(), 2)]).arg(pos->currentIndex() == 1 ? 0 : 28);
        const QString out = baseName() + "_subtitled.mp4";
        QStringList args = { "-i", media->text(), "-vf", QString("subtitles='%1':force_style='%2'").arg(escapeFilterPath(srt), force) };
        args += FfmpegJob::videoCodecArgs(h.ffmpegPath(), 20);
        args << "-c:a" << "copy" << out;
        runRender(args, out);
    });

    if (!StudioHost::instance().lastRecording().isEmpty())
        media->setText(StudioHost::instance().lastRecording());
    return w;
}
