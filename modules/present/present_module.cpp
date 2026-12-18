// ======================= present_module.cpp =======================
#include "present_module.h"
#include "slide_deck.h"
#include "slideshow_window.h"
#include "../core/module_window.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPixmap>
#include <QPushButton>
#include <QScreen>
#include <QSplitter>
#include <QTextEdit>
#include <QTimer>
#include <QVBoxLayout>

QList<LayerAnim> PresentModule::animation() const
{
    return {
        { "l2", LayerAnim::Type::Blink, 1, 0, 2600, 0.0 },
        { "l3", LayerAnim::Type::BarY, 0.7, 0, 1800, 0.0, 41, 39 },
        { "l4", LayerAnim::Type::Orbit, 7.0, 4.0, 3000, 0.0 },
    };
}

QWidget *PresentModule::createWindow()
{
    auto *w = new ModuleWindow(this, QSize(1100, 740));
    auto *deck = new SlideDeck(w);
    auto *show = new SlideshowWindow;                    // top-level, owned manually
    QObject::connect(w, &QObject::destroyed, show, &QObject::deleteLater);

    // ---- top row ----
    auto *top = new QHBoxLayout;
    auto *openBtn = new QPushButton("Open presentation...");
    auto *status  = new QLabel("PowerPoint (.pptx / .ppt), PDF or images.");
    status->setStyleSheet("color: gray;");
    top->addWidget(openBtn);
    top->addWidget(status, 1);
    w->body()->addLayout(top);

    // ---- thumbnails | preview + notes ----
    auto *split = new QSplitter(Qt::Horizontal);
    auto *thumbs = new QListWidget;
    thumbs->setViewMode(QListView::IconMode);
    thumbs->setIconSize(QSize(176, 99));
    thumbs->setResizeMode(QListView::Adjust);
    thumbs->setMovement(QListView::Static);
    thumbs->setSpacing(8);
    thumbs->setMinimumWidth(240);
    split->addWidget(thumbs);

    auto *right = new QWidget;
    auto *rl = new QVBoxLayout(right);
    rl->setContentsMargins(0, 0, 0, 0);
    auto *preview = new QLabel("No slides yet");
    preview->setAlignment(Qt::AlignCenter);
    preview->setMinimumHeight(260);
    preview->setStyleSheet("background: #0E1118; color: gray; border-radius: 10px;");
    rl->addWidget(preview, 3);
    auto *notesTitle = new QLabel("Presenter notes");
    notesTitle->setStyleSheet("font-weight: 700;");
    auto *notes = new QTextEdit;
    notes->setReadOnly(true);
    notes->setPlaceholderText("Notes of the selected slide appear here (they are not shown to the audience).");
    rl->addWidget(notesTitle);
    rl->addWidget(notes, 1);
    split->addWidget(right);
    split->setStretchFactor(1, 1);
    w->body()->addWidget(split, 1);

    // ---- options + actions ----
    auto *opts = new QHBoxLayout;
    auto *screenBox = new QComboBox;
    const auto screens = QGuiApplication::screens();
    for (int i = 0; i < screens.size(); ++i)
        screenBox->addItem(QString("Display %1  (%2 x %3)").arg(i + 1).arg(screens[i]->size().width()).arg(screens[i]->size().height()));
    auto *fullscreen = new QCheckBox("Full screen");
    fullscreen->setChecked(true);
    auto *fade = new QCheckBox("Fade transition");
    fade->setChecked(true);
    opts->addWidget(new QLabel("Present on"));
    opts->addWidget(screenBox);
    opts->addWidget(fullscreen);
    opts->addWidget(fade);
    opts->addStretch(1);
    w->body()->addLayout(opts);

    auto *actions = new QHBoxLayout;
    auto *startBtn  = new QPushButton("Start slideshow");
    auto *recordBtn = new QPushButton("Present and record");
    startBtn->setEnabled(false);
    recordBtn->setEnabled(false);
    auto *timer = new QLabel("00:00");
    timer->setStyleSheet("font-size: 14pt; font-weight: 700;");
    actions->addWidget(timer);
    actions->addStretch(1);
    actions->addWidget(startBtn);
    actions->addWidget(recordBtn);
    w->body()->addLayout(actions);

    auto *keys = new QLabel("In the slideshow:  Right / Space / click = next    Left / right-click = back    L laser    P pen    H highlighter    "
                            "E eraser    C clear    B black    W white    N notes    F fullscreen    Esc exit.   "
                            "Webcam bubble: use the Cam + Screen source, it floats above the slides and is recorded.");
    keys->setWordWrap(true);
    keys->setStyleSheet("color: gray;");
    w->body()->addWidget(keys);

    // ---- helpers ----
    auto refreshList = [=]{
        thumbs->clear();
        int i = 1;
        for (const Slide &s : deck->slides()) {
            auto *it = new QListWidgetItem(QIcon(QPixmap(s.imagePath).scaled(176, 99, Qt::KeepAspectRatio, Qt::SmoothTransformation)),
                                           QString::number(i++));
            thumbs->addItem(it);
        }
        if (thumbs->count() > 0) thumbs->setCurrentRow(0);
        startBtn->setEnabled(!deck->isEmpty());
        recordBtn->setEnabled(!deck->isEmpty());
    };
    QObject::connect(thumbs, &QListWidget::currentRowChanged, w, [=](int row){
        if (row < 0 || row >= deck->slides().size()) return;
        const Slide &s = deck->slides()[row];
        const QPixmap pm(s.imagePath);
        preview->setPixmap(pm.scaled(preview->size() - QSize(8, 8), Qt::KeepAspectRatio, Qt::SmoothTransformation));
        notes->setPlainText(s.notes);
    });

    QObject::connect(deck, &SlideDeck::status, w, [=](const QString &t){ status->setText(t); });
    QObject::connect(deck, &SlideDeck::loaded, w, [=](bool ok, const QString &err){
        openBtn->setEnabled(true);
        if (!ok) {
            status->setText("Could not open the presentation.");
            QMessageBox::warning(w, "Presentation", err);
            return;
        }
        status->setText(QString("%1  -  %2 slides").arg(deck->title()).arg(deck->slides().size()));
        refreshList();
        show->setSlides(deck->slides());
    });

    QObject::connect(openBtn, &QPushButton::clicked, w, [=]{
        QString filter = "Presentations (*.pptx *.ppt *.pdf *.png *.jpg *.jpeg *.bmp *.webp);;PowerPoint (*.pptx *.ppt);;PDF (*.pdf);;Images (*.png *.jpg *.jpeg *.bmp *.webp)";
        const QStringList files = QFileDialog::getOpenFileNames(w, "Open presentation", QString(), filter);
        if (files.isEmpty()) return;
        const QString suffix = QFileInfo(files.first()).suffix().toLower();
        openBtn->setEnabled(false);
        status->setText("Opening...");
        if (suffix == "pptx" || suffix == "ppt")      deck->loadPowerPoint(files.first());
        else if (suffix == "pdf")                      deck->loadPdf(files.first());
        else                                           deck->loadImages(files);
    });

    // ---- presenting ----
    auto *clock = new QElapsedTimer;
    auto *tick = new QTimer(w);
    tick->setInterval(500);
    QObject::connect(tick, &QTimer::timeout, w, [=]{
        const qint64 s = clock->elapsed() / 1000;
        timer->setText(QString("%1:%2").arg(s / 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0')));
    });
    auto begin = [=]{
        const auto scr = QGuiApplication::screens();
        QScreen *target = scr.value(screenBox->currentIndex(), QGuiApplication::primaryScreen());
        const int first = qMax(0, thumbs->currentRow());
        clock->start();
        tick->start();
        show->setSlides(deck->slides());
        show->start(target, fullscreen->isChecked(), fade->isChecked(), first);
    };
    QObject::connect(show, &SlideshowWindow::slideChanged, w, [=](int i){
        thumbs->setCurrentRow(i);                    // presenter view in this window follows the slideshow
    });
    QObject::connect(show, &SlideshowWindow::finished, w, [=]{
        tick->stop();
        w->show(); w->raise();
        if (StudioHost::instance().isRecording())
            StudioHost::instance().toast("Slideshow finished - the recording is still running", 0);
    });
    QObject::connect(startBtn, &QPushButton::clicked, w, begin);
    QObject::connect(recordBtn, &QPushButton::clicked, w, [=]{
        StudioHost &host = StudioHost::instance();
        if (host.isRecording()) { begin(); return; }
        // start the recording first, then open the slideshow
        auto *conn = new QMetaObject::Connection;
        *conn = QObject::connect(&host, &StudioHost::recordingStarted, w, [=](const QString &){
            QObject::disconnect(*conn);
            delete conn;
            QTimer::singleShot(600, w, begin);
        });
        if (host.services.startRecording) host.services.startRecording();
        else { QObject::disconnect(*conn); delete conn; begin(); }
    });
    return w;
}
