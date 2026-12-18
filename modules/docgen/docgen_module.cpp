// ======================= docgen_module.cpp =======================
#include "docgen_module.h"
#include "../core/ffmpeg_job.h"
#include "../core/module_window.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImage>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QSplitter>
#include <QTableWidget>
#include <QTextBrowser>
#include <QTextDocument>
#include <QUrl>
#include <algorithm>
#include <memory>

namespace {
struct Step
{
    bool    include = true;
    double  t = 0;                // seconds in the video
    QString title;
    QString text;
    QString image;                // screenshot file
    double  x = -1, y = -1;       // click position 0..1 (-1 = unknown)
};

QString stamp(double s)
{
    const int t = int(s);
    return QString("%1:%2").arg(t / 60, 2, 10, QChar('0')).arg(t % 60, 2, 10, QChar('0'));
}

QString htmlEscape(const QString &s) { return s.toHtmlEscaped(); }
}

QList<LayerAnim> DocgenModule::animation() const
{
    return {
        { "l2", LayerAnim::Type::Reveal, 1, 0, 3000, 0.00 },
        { "l3", LayerAnim::Type::Reveal, 1, 0, 3000, 0.20 },
        { "l4", LayerAnim::Type::Reveal, 1, 0, 3000, 0.40 },
        { "l5", LayerAnim::Type::Pulse, 0.08, 0, 2000, 0.0, 50, 48 },
    };
}

QWidget *DocgenModule::createWindow()
{
    auto *w = new ModuleWindow(this, QSize(1180, 800));
    QSettings s;
    auto steps = std::make_shared<QList<Step>>();

    // ---- source ----
    auto *srcRow = new QHBoxLayout;
    auto *video = new QLineEdit; video->setPlaceholderText("Recording (a .cursor.json file next to it provides the click steps)");
    auto *browse = new QPushButton("Browse..."); auto *last = new QPushButton("Use last recording");
    auto *gen = new QPushButton("Create steps from clicks");
    srcRow->addWidget(video, 1); srcRow->addWidget(browse); srcRow->addWidget(last); srcRow->addWidget(gen);
    w->body()->addLayout(srcRow);

    auto *split = new QSplitter(Qt::Horizontal);

    // ---- steps table ----
    auto *left = new QWidget; auto *ll = new QVBoxLayout(left); ll->setContentsMargins(0, 0, 0, 0);
    auto *table = new QTableWidget(0, 4);
    table->setHorizontalHeaderLabels({ "Use", "Time", "Title", "Description" });
    table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    table->setColumnWidth(0, 40); table->setColumnWidth(1, 60); table->setColumnWidth(2, 150);
    ll->addWidget(table, 1);
    auto *brow = new QHBoxLayout;
    auto *add = new QPushButton("Add step at time..."); auto *del = new QPushButton("Remove selected");
    auto *shots = new QPushButton("Capture screenshots");
    auto *mark = new QCheckBox("Mark the click with a red circle"); mark->setChecked(true);
    brow->addWidget(add); brow->addWidget(del); brow->addStretch(1); brow->addWidget(mark); brow->addWidget(shots);
    ll->addLayout(brow);
    auto *bar = new QProgressBar; bar->setRange(0, 100);
    auto *status = new QLabel;
    ll->addWidget(bar); ll->addWidget(status);
    split->addWidget(left);

    // ---- branding + preview ----
    auto *right = new QWidget; auto *rl = new QVBoxLayout(right); rl->setContentsMargins(0, 0, 0, 0);
    auto *bbox = new QGroupBox("Document");
    auto *bf = new QFormLayout(bbox);
    auto *title = new QLineEdit(s.value("docgen/title", "How to ...").toString());
    auto *author = new QLineEdit(s.value("docgen/author").toString()); author->setPlaceholderText("Company or author (optional)");
    auto *logo = new QLineEdit(s.value("docgen/logo").toString()); logo->setPlaceholderText("Logo image (optional)");
    auto *logoB = new QPushButton("Browse...");
    auto *logoRow = new QHBoxLayout; logoRow->addWidget(logo, 1); logoRow->addWidget(logoB);
    auto *colorBtn = new QPushButton("Accent color");
    auto accentP = std::make_shared<QColor>(s.value("docgen/accent", "#FF6B4A").toString());
    bf->addRow("Title", title); bf->addRow("Author", author); bf->addRow("Logo", logoRow); bf->addRow("", colorBtn);
    rl->addWidget(bbox);
    auto *preview = new QTextBrowser;
    preview->setOpenLinks(false);
    rl->addWidget(preview, 1);
    auto *erow = new QHBoxLayout;
    auto *eMd = new QPushButton("Markdown"); auto *eHtml = new QPushButton("HTML"); auto *ePdf = new QPushButton("PDF");
    auto *ePpt = new QPushButton("PowerPoint");
    ePpt->setToolTip("Needs Microsoft PowerPoint");
    erow->addWidget(new QLabel("Export:")); erow->addWidget(eMd); erow->addWidget(eHtml); erow->addWidget(ePdf); erow->addWidget(ePpt);
    rl->addLayout(erow);
    split->addWidget(right);
    split->setStretchFactor(0, 3); split->setStretchFactor(1, 2);
    w->body()->addWidget(split, 1);

    auto docDir = [=]{ return QFileInfo(video->text()).dir().filePath(QFileInfo(video->text()).completeBaseName() + "_docs"); };

    // ---- table <-> steps ----
    auto syncFromTable = [=]{
        for (int r = 0; r < table->rowCount() && r < steps->size(); ++r) {
            (*steps)[r].include = table->item(r, 0)->checkState() == Qt::Checked;
            (*steps)[r].title = table->item(r, 2)->text();
            (*steps)[r].text = table->item(r, 3)->text();
        }
    };
    auto fillTable = [=]{
        QSignalBlocker b(table);
        table->setRowCount(0);
        for (const Step &st : *steps) {
            const int r = table->rowCount();
            table->insertRow(r);
            auto *c = new QTableWidgetItem; c->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled);
            c->setCheckState(st.include ? Qt::Checked : Qt::Unchecked);
            table->setItem(r, 0, c);
            auto *t = new QTableWidgetItem(stamp(st.t)); t->setFlags(Qt::ItemIsEnabled);
            table->setItem(r, 1, t);
            table->setItem(r, 2, new QTableWidgetItem(st.title));
            table->setItem(r, 3, new QTableWidgetItem(st.text));
        }
    };

    // ---- HTML (preview, html export, pdf) ----
    auto buildHtml = [=](bool forFiles) {
        const QString ac = accentP->name();
        QString h = QString("<html><head><meta charset='utf-8'><style>"
                            "body{font-family:Segoe UI,Arial,sans-serif;color:#222;} h1{color:%1;} h2{color:%1;margin-top:26px;}"
                            ".t{color:#777;font-size:11px;} img{border:1px solid #ccc;} .f{color:#888;font-size:11px;margin-top:30px;}"
                            "</style></head><body>").arg(ac);
        if (!logo->text().isEmpty() && QFileInfo::exists(logo->text()))
            h += QString("<img src='%1' height='48' style='border:none'><br>").arg(QUrl::fromLocalFile(logo->text()).toString());
        h += QString("<h1>%1</h1>").arg(htmlEscape(title->text()));
        if (!author->text().isEmpty()) h += QString("<p class='t'>%1</p>").arg(htmlEscape(author->text()));
        int n = 0;
        for (const Step &st : *steps) {
            if (!st.include) continue;
            ++n;
            h += QString("<h2>Step %1: %2</h2><p class='t'>at %3</p><p>%4</p>").arg(n).arg(htmlEscape(st.title)).arg(stamp(st.t)).arg(htmlEscape(st.text));
            if (!st.image.isEmpty() && QFileInfo::exists(st.image)) {
                const QString src = forFiles ? QString("images/%1").arg(QFileInfo(st.image).fileName()) : QUrl::fromLocalFile(st.image).toString();
                h += QString("<p><img src='%1' width='560'></p>").arg(src);
            }
        }
        h += "<p class='f'>Created with XCamScreen Studio from a screen recording.</p></body></html>";
        return h;
    };
    auto refreshPreview = [=]{ syncFromTable(); preview->setHtml(buildHtml(false)); };
    QObject::connect(table, &QTableWidget::itemChanged, w, [=]{ refreshPreview(); });
    QObject::connect(title, &QLineEdit::textChanged, w, [=](const QString &t){ QSettings().setValue("docgen/title", t); refreshPreview(); });
    QObject::connect(author, &QLineEdit::textChanged, w, [=](const QString &t){ QSettings().setValue("docgen/author", t); refreshPreview(); });
    QObject::connect(logo, &QLineEdit::textChanged, w, [=](const QString &t){ QSettings().setValue("docgen/logo", t); refreshPreview(); });
    QObject::connect(logoB, &QPushButton::clicked, w, [=]{
        const QString f = QFileDialog::getOpenFileName(w, "Logo", QString(), "Images (*.png *.jpg *.jpeg *.svg)");
        if (!f.isEmpty()) logo->setText(f);
    });
    QObject::connect(colorBtn, &QPushButton::clicked, w, [=]{
        const QColor c = QColorDialog::getColor(*accentP, w, "Accent color");
        if (c.isValid()) { *accentP = c; QSettings().setValue("docgen/accent", c.name()); refreshPreview(); }
    });

    // ---- creating steps ----
    auto loadFromClicks = [=]{
        steps->clear();
        QFile f(video->text() + ".cursor.json");
        if (!f.open(QIODevice::ReadOnly)) {
            fillTable(); refreshPreview();
            QMessageBox::information(w, "Documentation", "No click data (.cursor.json) was found next to this recording.\n\n"
                "Turn on 'Save cursor positions and clicks' in Cursor Studio and record again, or add steps manually with 'Add step at time'.");
            return;
        }
        const QJsonArray ev = QJsonDocument::fromJson(f.readAll()).object().value("events").toArray();
        double lastT = -10;
        for (const QJsonValue &v : ev) {
            const QJsonObject o = v.toObject();
            if (o.value("type").toString() != "click" || o.value("button").toString() == "middle") continue;
            const double t = o.value("t").toDouble() / 1000.0;
            if (t - lastT < 1.2) { lastT = t; continue; }                 // clicks within 1.2 s are one step
            lastT = t;
            Step st;
            st.t = qMax(0.0, t - 0.15);                                    // show the screen just before the click
            st.x = o.value("x").toDouble(); st.y = o.value("y").toDouble();
            st.title = QString("Click %1").arg(steps->size() + 1);
            const QString win = o.value("window").toString().trimmed();
            st.text = QString("%1 click%2 at %3% across, %4% down the screen.")
                          .arg(o.value("button").toString() == "right" ? "Right" : "Left")
                          .arg(win.isEmpty() ? QString() : QString(" in \"%1\"").arg(win))
                          .arg(int(st.x * 100)).arg(int(st.y * 100));
            steps->append(st);
        }
        fillTable(); refreshPreview();
        status->setText(QString("%1 steps found. Edit the texts, then capture screenshots.").arg(steps->size()));
    };
    QObject::connect(browse, &QPushButton::clicked, w, [=]{
        const QString f = QFileDialog::getOpenFileName(w, "Recording", StudioHost::instance().outputDir(), "Video (*.mp4 *.mkv *.mov *.webm *.avi)");
        if (!f.isEmpty()) { video->setText(f); loadFromClicks(); }
    });
    QObject::connect(last, &QPushButton::clicked, w, [=]{
        const QString f = StudioHost::instance().lastRecording();
        if (!f.isEmpty()) { video->setText(f); loadFromClicks(); }
    });
    QObject::connect(gen, &QPushButton::clicked, w, loadFromClicks);
    QObject::connect(add, &QPushButton::clicked, w, [=]{
        bool ok = false;
        const QString t = QInputDialog::getText(w, "Add step", "Time in the video (seconds, e.g. 12.5):", QLineEdit::Normal, "0", &ok);
        if (!ok) return;
        Step st; st.t = t.toDouble(); st.title = QString("Step %1").arg(steps->size() + 1); st.text = "Describe what happens here.";
        steps->append(st);
        std::sort(steps->begin(), steps->end(), [](const Step &a, const Step &b){ return a.t < b.t; });
        fillTable(); refreshPreview();
    });
    QObject::connect(del, &QPushButton::clicked, w, [=]{
        syncFromTable();
        const auto rows = table->selectionModel()->selectedRows();
        for (int i = rows.size() - 1; i >= 0; --i) steps->removeAt(rows[i].row());
        fillTable(); refreshPreview();
    });

    // ---- screenshots (sequential FFmpeg) ----
    auto *job = new FfmpegJob(w);
    auto capture = std::make_shared<std::function<void(int)>>();
    *capture = [=](int i){
        if (i >= steps->size()) { bar->setValue(100); status->setText("Screenshots ready."); refreshPreview(); return; }
        Step &st = (*steps)[i];
        if (!st.include) { (*capture)(i + 1); return; }
        const QString out = QDir(docDir() + "/images").filePath(QString("step_%1.jpg").arg(i + 1, 2, 10, QChar('0')));
        QObject::disconnect(job, nullptr, nullptr, nullptr);
        QObject::connect(job, &FfmpegJob::finished, w, [=](bool ok, const QString &err){
            if (!ok) { status->setText("Screenshot failed: " + err.left(160)); return; }
            if (mark->isChecked() && (*steps)[i].x >= 0) {
                QImage img(out);
                if (!img.isNull()) {
                    QPainter p(&img);
                    p.setRenderHint(QPainter::Antialiasing, true);
                    const QPointF c((*steps)[i].x * img.width(), (*steps)[i].y * img.height());
                    p.setPen(QPen(QColor("#FF3B30"), qMax(3.0, img.width() / 320.0)));
                    p.setBrush(QColor(255, 59, 48, 50));
                    p.drawEllipse(c, img.width() / 40.0, img.width() / 40.0);
                    p.end();
                    img.save(out, "JPG", 92);
                }
            }
            (*steps)[i].image = out;
            bar->setValue(int(100.0 * (i + 1) / steps->size()));
            (*capture)(i + 1);
        });
        job->run(StudioHost::instance().ffmpegPath(), { "-ss", QString::number(st.t, 'f', 3), "-i", video->text(), "-frames:v", "1", "-q:v", "3", out }, 0);
    };
    QObject::connect(shots, &QPushButton::clicked, w, [=]{
        if (!StudioHost::instance().hasFfmpeg()) { QMessageBox::warning(w, "Documentation", "FFmpeg is needed:  winget install Gyan.FFmpeg"); return; }
        if (!QFileInfo::exists(video->text()) || steps->isEmpty()) { QMessageBox::warning(w, "Documentation", "Choose a recording and create steps first."); return; }
        syncFromTable();
        QDir().mkpath(docDir() + "/images");
        status->setText("Capturing screenshots...");
        (*capture)(0);
    });

    // ---- exports ----
    auto needDir = [=]{ if (video->text().isEmpty()) { QMessageBox::warning(w, "Documentation", "Choose a recording first."); return false; } QDir().mkpath(docDir() + "/images"); return true; };
    QObject::connect(eHtml, &QPushButton::clicked, w, [=]{
        if (!needDir()) return; syncFromTable();
        QFile f(docDir() + "/index.html");
        if (f.open(QIODevice::WriteOnly)) { f.write(buildHtml(true).toUtf8()); status->setText("Saved " + f.fileName()); }
    });
    QObject::connect(eMd, &QPushButton::clicked, w, [=]{
        if (!needDir()) return; syncFromTable();
        QString md = "# " + title->text() + "\n\n";
        if (!author->text().isEmpty()) md += "_" + author->text() + "_\n\n";
        int n = 0;
        for (const Step &st : *steps) {
            if (!st.include) continue;
            md += QString("## Step %1: %2\n\n*at %3*\n\n%4\n\n").arg(++n).arg(st.title).arg(stamp(st.t)).arg(st.text);
            if (!st.image.isEmpty()) md += QString("![%1](images/%2)\n\n").arg(st.title, QFileInfo(st.image).fileName());
        }
        QFile f(docDir() + "/README.md");
        if (f.open(QIODevice::WriteOnly)) { f.write(md.toUtf8()); status->setText("Saved " + f.fileName()); }
    });
    QObject::connect(ePdf, &QPushButton::clicked, w, [=]{
        if (!needDir()) return; syncFromTable();
        const QString out = docDir() + "/" + QFileInfo(video->text()).completeBaseName() + ".pdf";
        QTextDocument doc;
        doc.setHtml(buildHtml(false));
        QPdfWriter pdf(out);
        pdf.setPageSize(QPageSize(QPageSize::A4));
        pdf.setResolution(110);
        doc.print(&pdf);
        status->setText("Saved " + out);
    });
    QObject::connect(ePpt, &QPushButton::clicked, w, [=]{
        if (!needDir()) return; syncFromTable();
#ifdef Q_OS_WIN
        const QString out = docDir() + "/" + QFileInfo(video->text()).completeBaseName() + ".pptx";
        QJsonArray arr;
        for (const Step &st : *steps) {
            if (!st.include) continue;
            QJsonObject o; o["title"] = st.title; o["text"] = st.text + "  (" + stamp(st.t) + ")"; o["image"] = QDir::toNativeSeparators(st.image);
            arr.append(o);
        }
        QJsonObject root; root["title"] = title->text(); root["author"] = author->text(); root["out"] = QDir::toNativeSeparators(out);
        root["logo"] = QDir::toNativeSeparators(logo->text()); root["steps"] = arr;
        const QString json = docDir() + "/_ppt.json", ps = docDir() + "/_ppt.ps1";
        QFile jf(json); if (jf.open(QIODevice::WriteOnly)) jf.write(QJsonDocument(root).toJson());
        QFile pf(ps);
        if (pf.open(QIODevice::WriteOnly | QIODevice::Text)) {
            pf.write(
                "param([string]$Json)\n$ErrorActionPreference='Stop'\n"
                "$d = Get-Content -Raw -Encoding UTF8 $Json | ConvertFrom-Json\n"
                "$ppt = New-Object -ComObject PowerPoint.Application\n"
                "try {\n"
                " $pres = $ppt.Presentations.Add(-1); $pres.PageSetup.SlideWidth = 960; $pres.PageSetup.SlideHeight = 540\n"
                " $s = $pres.Slides.Add(1, 12)\n"
                " $t = $s.Shapes.AddTextbox(1, 60, 170, 840, 100); $t.TextFrame.TextRange.Text = $d.title; $t.TextFrame.TextRange.Font.Size = 44; $t.TextFrame.TextRange.Font.Bold = -1\n"
                " if ($d.author) { $a = $s.Shapes.AddTextbox(1, 60, 290, 840, 40); $a.TextFrame.TextRange.Text = $d.author; $a.TextFrame.TextRange.Font.Size = 22 }\n"
                " if ($d.logo -and (Test-Path $d.logo)) { $null = $s.Shapes.AddPicture($d.logo, 0, -1, 60, 40, -1, 60) }\n"
                " $i = 2\n"
                " foreach ($st in $d.steps) {\n"
                "  $s = $pres.Slides.Add($i, 12)\n"
                "  $h = $s.Shapes.AddTextbox(1, 40, 18, 880, 50); $h.TextFrame.TextRange.Text = $st.title; $h.TextFrame.TextRange.Font.Size = 30; $h.TextFrame.TextRange.Font.Bold = -1\n"
                "  if ($st.image -and (Test-Path $st.image)) { $p = $s.Shapes.AddPicture($st.image, 0, -1, 40, 76, -1, -1); $p.LockAspectRatio = -1; if ($p.Height -gt 360) { $p.Height = 360 }; $p.Left = (960 - $p.Width) / 2 }\n"
                "  $n = $s.Shapes.AddTextbox(1, 40, 450, 880, 70); $n.TextFrame.TextRange.Text = $st.text; $n.TextFrame.TextRange.Font.Size = 18\n"
                "  $i++\n"
                " }\n"
                " $pres.SaveAs($d.out); $pres.Close()\n"
                "} finally { $ppt.Quit() }\n");
            pf.close();
        }
        status->setText("PowerPoint is building the deck...");
        auto *p = new QProcess(w);
        QObject::connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), w, [=](int code, QProcess::ExitStatus){
            status->setText(code == 0 ? "Saved " + out : "PowerPoint export failed (is Microsoft PowerPoint installed?)");
            p->deleteLater();
        });
        p->start("powershell.exe", { "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", ps, "-Json", json });
#else
        QMessageBox::information(w, "Documentation", "PowerPoint export is available on Windows with Microsoft PowerPoint.");
#endif
    });

    if (!StudioHost::instance().lastRecording().isEmpty()) {
        video->setText(StudioHost::instance().lastRecording());
        if (QFileInfo::exists(video->text() + ".cursor.json")) loadFromClicks();
    }
    refreshPreview();
    return w;
}
