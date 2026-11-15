// ======================= camera_mainwindow.cpp =======================
#include "camera_mainwindow.h"
#include "ui_camera_mainwindow.h"
#include "overlay_window.h"

#include <QStandardPaths>
#include <QDateTime>
#include <QUrl>
#include <QMessageBox>
#include <QMediaDevices>
#include <QMediaFormat>
#include <QGuiApplication>
#include <QScreen>
#include <QDir>
#include <QFileInfo>
#include <QFileDialog>
#include <QStorageInfo>
#include <QDesktopServices>
#include <QProcess>
#include <QStyle>
#include <QApplication>
#include <QCloseEvent>
#include <QShowEvent>
#include <QPropertyAnimation>
#include <QResizeEvent>
#include <QRegion>
#include <QComboBox>
#include <QCheckBox>
#include <QSlider>
#include <QLabel>
#include <QMenuBar>
#include <QStatusBar>
#include <QSettings>
#include <QSignalBlocker>
#include <QEventLoop>
#include <QPainter>
#include <QPixmap>
#include <QLocale>
#include <QVideoWidget>
#include <QtGlobal>

namespace {

const QColor kBlue ("#4A90E2");
const QColor kGreen("#34C759");
const QColor kRed  ("#FF3B30");
const QColor kAmber("#FF9F0A");

constexpr qint64 kLowDiskWarnBytes = 500LL * 1024 * 1024;
constexpr qint64 kLowDiskStopBytes = 100LL * 1024 * 1024;
constexpr qint64 kMinStartBytes    = 300LL * 1024 * 1024;

struct Preset { const char *name; QSize res; int fps; };
const Preset kPresets[] = {
    { "Lightweight  -  720p  ·  30 fps",            QSize(1280,  720), 30 },
    { "Balanced  -  1080p  ·  30 fps",              QSize(1920, 1080), 30 },
    { "High quality  -  1080p  ·  60 fps",          QSize(1920, 1080), 60 },
    { "Ultra  -  4K  ·  30 fps",                    QSize(3840, 2160), 30 },
    { "Native  -  match source  ·  30 fps",         QSize(),           30 },
};

QString clockText(qint64 secs)
{
    const qint64 h = secs / 3600, m = (secs % 3600) / 60, s = secs % 60;
    if (h > 0)
        return QString("%1:%2:%3").arg(h).arg(m, 2, 10, QChar('0')).arg(s, 2, 10, QChar('0'));
    return QString("%1:%2").arg(m, 2, 10, QChar('0')).arg(s, 2, 10, QChar('0'));
}

QString sizeText(qint64 bytes)
{
    return QLocale().formattedDataSize(bytes, 1, QLocale::DataSizeTraditionalFormat);
}

void selectSize(QComboBox *box, const QSize &size)
{
    for (int i = 0; i < box->count(); ++i) {
        if (box->itemData(i).toSize() == size) { box->setCurrentIndex(i); return; }
    }
}

void selectInt(QComboBox *box, int value)
{
    for (int i = 0; i < box->count(); ++i) {
        if (box->itemData(i).toInt() == value) { box->setCurrentIndex(i); return; }
    }
}

QSize evenSize(QSize s)
{
    return QSize(s.width() & ~1, s.height() & ~1);   // H.264 needs even dimensions
}

} // namespace

// -------------------------------------------------------------
// Constructor / Destructor
// -------------------------------------------------------------
CameraMainWindow::CameraMainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::CameraMainWindow)
{
    ui->setupUi(this);

    // ---------- UI SETUP ----------

    // Mode selector: 0 = Camera, 1 = Screen, 2 = Cam + Screen (PiP)
    ui->mode_comboBox->clear();
    ui->mode_comboBox->addItem(QIcon(":/res/icons/camera.png"),    "Camera", 0);
    ui->mode_comboBox->addItem(QIcon(":/res/icons/screen.png"),    "Screen", 1);
    ui->mode_comboBox->addItem(QIcon(":/res/icons/camscreen.png"), "Cam + Screen (PiP)", 2);

    ui->video_widget->setAspectRatioMode(Qt::KeepAspectRatio);

    // Resolution (invalid QSize = "match the source", no rescaling)
    ui->resolution_comboBox->clear();
    ui->resolution_comboBox->addItem("Match source (native)", QSize());
    ui->resolution_comboBox->addItem("640×480",               QSize(640, 480));
    ui->resolution_comboBox->addItem("1280×720 (HD)",         QSize(1280, 720));
    ui->resolution_comboBox->addItem("1920×1080 (Full HD)",   QSize(1920, 1080));
    ui->resolution_comboBox->addItem("2560×1440 (QHD)",       QSize(2560, 1440));
    ui->resolution_comboBox->addItem("3840×2160 (4K)",        QSize(3840, 2160));

    // Bitrate (0 = Auto, computed from resolution × fps)
    ui->bitrate_comboBox->clear();
    ui->bitrate_comboBox->addItem("Auto (recommended)", 0);
    ui->bitrate_comboBox->addItem("4 Mbps",   4'000'000);
    ui->bitrate_comboBox->addItem("6 Mbps",   6'000'000);
    ui->bitrate_comboBox->addItem("8 Mbps",   8'000'000);
    ui->bitrate_comboBox->addItem("10 Mbps", 10'000'000);
    ui->bitrate_comboBox->addItem("15 Mbps", 15'000'000);
    ui->bitrate_comboBox->addItem("20 Mbps (High)",  20'000'000);
    ui->bitrate_comboBox->addItem("35 Mbps (4K / Ultra)", 35'000'000);

    // FPS
    ui->fps_comboBox->clear();
    ui->fps_comboBox->addItem("24 fps (Cinema)", 24);
    ui->fps_comboBox->addItem("30 fps", 30);
    ui->fps_comboBox->addItem("60 fps (Smooth)", 60);

    // Defaults (overridden by saved settings below)
    selectSize(ui->resolution_comboBox, QSize(1920, 1080));
    ui->bitrate_comboBox->setCurrentIndex(0);       // Auto
    ui->fps_comboBox->setCurrentIndex(1);           // 30 fps
    ui->record_audio_checkBox->setChecked(true);
    ui->hardware_acceleration_checkBox->setChecked(true);
    ui->show_live_preview_checkBox->setChecked(true);

    ui->record_timer_label->setTextFormat(Qt::RichText);
    ui->record_timer_label->hide();

    // Helpful tooltips
    ui->resolution_comboBox->setToolTip("Output video size. 'Match source' avoids any rescaling.");
    ui->bitrate_comboBox->setToolTip("Auto picks a bitrate that fits resolution and frame rate.");
    ui->hardware_acceleration_checkBox->setToolTip("Use the GPU video encoder. Applies on next launch.");
    ui->record_audio_checkBox->setToolTip("Record the selected microphone.");
    ui->capture_photo_pushButton->setToolTip("Take a photo (F10)");
    ui->start_record_pushButton->setToolTip("Start / stop recording (F9)");

    // ---------- PiP controls ----------
    ui->pip_position_comboBox->clear();
    ui->pip_position_comboBox->addItem(QIcon(":/res/icons/bottom_right.png"), "Bottom Right");
    ui->pip_position_comboBox->addItem(QIcon(":/res/icons/bottom_left.png"),  "Bottom Left");
    ui->pip_position_comboBox->addItem(QIcon(":/res/icons/top_right.png"),    "Top Right");
    ui->pip_position_comboBox->addItem(QIcon(":/res/icons/top_left.png"),     "Top Left");
    ui->pip_position_comboBox->setCurrentIndex(0);

    ui->pip_size_slider->setMinimum(15);   // % of video size
    ui->pip_size_slider->setMaximum(50);
    ui->pip_size_slider->setValue(25);

    ui->pip_show_checkBox->setChecked(true);

    ui->pip_shape_comboBox->clear();
    ui->pip_shape_comboBox->addItem(QIcon(":/res/icons/square.png"), "Square");
    ui->pip_shape_comboBox->addItem(QIcon(":/res/icons/circle.png"), "Circle");
    ui->pip_shape_comboBox->setCurrentIndex(0);

    ui->pip_floating_checkBox->setChecked(false);
    ui->pip_floating_checkBox->setToolTip(
        "Floating camera bubble. It sits on your desktop, so it IS captured in the recording.");

    // Embedded PiP video widget
    pipVideoWidget = new QVideoWidget(ui->pip_overlay_widget);
    pipVideoWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    pipVideoWidget->setAspectRatioMode(Qt::KeepAspectRatioByExpanding);
    pipVideoWidget->setGeometry(ui->pip_overlay_widget->rect());
    pipVideoWidget->show();
    ui->pip_overlay_widget->hide();

    // ---------- OVERLAYS ----------
    toastOverlay     = new OverlayWindow(OverlayWindow::Kind::Toast,     ui->video_widget);
    countdownOverlay = new OverlayWindow(OverlayWindow::Kind::Countdown, ui->video_widget);
    flashOverlay     = new OverlayWindow(OverlayWindow::Kind::Flash,     ui->video_widget);
    connect(toastOverlay, &OverlayWindow::clicked, this, &CameraMainWindow::revealLastRecording);

    // ---------- MEDIA SETUP ----------
    mediaRecorder = new QMediaRecorder(this);
    captureSession.setRecorder(mediaRecorder);
    connect(mediaRecorder, &QMediaRecorder::recorderStateChanged,
            this, &CameraMainWindow::onRecorderStateChanged);
    connect(mediaRecorder, &QMediaRecorder::errorOccurred,
            this, &CameraMainWindow::onRecorderError);

    mediaDevices = new QMediaDevices(this);

    recordTimer = new QTimer(this);
    recordTimer->setInterval(250);
    connect(recordTimer, &QTimer::timeout, this, &CameraMainWindow::updateRecordTime);

    healthTimer = new QTimer(this);
    healthTimer->setInterval(2000);
    connect(healthTimer, &QTimer::timeout, this, &CameraMainWindow::onHealthTick);

    countdownTimer = new QTimer(this);
    countdownTimer->setInterval(1000);
    connect(countdownTimer, &QTimer::timeout, this, &CameraMainWindow::onCountdownTick);

    // ---------- CHROME ----------
    createMenus();
    createStatusWidgets();
    createTrayIcon();
    refreshDevices();
    loadSettings();            // restores last-used devices & options

    // ---------- CONNECTIONS (after restore, so nothing fires early) ----------
    connect(ui->mode_comboBox, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &CameraMainWindow::onModeChanged);
    connect(ui->camera_comboBox, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &CameraMainWindow::onCameraSelectionChanged);
    connect(ui->mic_comboBox, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &CameraMainWindow::onMicSelectionChanged);
    connect(ui->screen_comboBox, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &CameraMainWindow::onScreenSelectionChanged);

    connect(ui->resolution_comboBox, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int){ onQualityChanged(); });
    connect(ui->fps_comboBox, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int){ onQualityChanged(); });
    connect(ui->bitrate_comboBox, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int){ onQualityChanged(); });

    connect(ui->capture_photo_pushButton, &QPushButton::clicked, this, &CameraMainWindow::capturePhoto);
    connect(ui->start_record_pushButton,  &QPushButton::clicked, this, &CameraMainWindow::startRecording);
    connect(ui->stop_record_pushButton,   &QPushButton::clicked, this, &CameraMainWindow::stopRecording);

    connect(ui->record_audio_checkBox, &QCheckBox::toggled,
            this, [this](bool){ setupAudioFromSelection(); });

    connect(ui->hardware_acceleration_checkBox, &QCheckBox::toggled, this, [this](bool on){
        QSettings().setValue("recording/hardware", on);
        toast("Hardware encoding " + QString(on ? "enabled" : "disabled") + " - applies next launch",
              kAmber);
    });

    // PiP controls -> embedded overlay
    connect(ui->pip_show_checkBox, &QCheckBox::toggled, this, [this](bool on){
        if (ui->mode_comboBox->currentData().toInt() == 2)
            pipWanted = on;
        updatePipOverlayGeometry();
    });
    connect(ui->pip_size_slider, &QSlider::valueChanged,
            this, [this](int){ updatePipOverlayGeometry(); });
    connect(ui->pip_position_comboBox, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int){ updatePipOverlayGeometry(); });
    connect(ui->pip_shape_comboBox, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int){
                updatePipOverlayGeometry();
                if (pipFloatWindow)
                    pipFloatWindow->setCircleShape(ui->pip_shape_comboBox->currentIndex() == 1);
            });

    connect(ui->pip_floating_checkBox, &QCheckBox::toggled, this, [this](bool enabled){
        const int  mode       = ui->mode_comboBox->currentData().toInt();
        const bool pipChecked = ui->pip_show_checkBox->isChecked();

        if (!(mode == 2 && pipChecked)) {
            if (pipFloatWindow) pipFloatWindow->hide();
            ui->pip_overlay_widget->hide();
            return;
        }

        if (enabled) {
            ui->pip_overlay_widget->hide();
            showFloatingPip();
        } else {
            if (pipFloatWindow) pipFloatWindow->hide();
            pipSession.setVideoOutput(pipVideoWidget);
            updatePipOverlayGeometry();
        }
    });

    // Hot-plug: react when a webcam / mic is connected or removed
    connect(mediaDevices, &QMediaDevices::videoInputsChanged, this, &CameraMainWindow::onDevicesChanged);
    connect(mediaDevices, &QMediaDevices::audioInputsChanged, this, &CameraMainWindow::onDevicesChanged);

    // Initial mode (restored from last session)
    QTimer::singleShot(80, this, [this]{
        QSettings s;
        int idx = qBound(0, s.value("ui/mode", 0).toInt(), ui->mode_comboBox->count() - 1);
        {
            QSignalBlocker block(ui->mode_comboBox);
            ui->mode_comboBox->setCurrentIndex(idx);
        }
        onModeChanged(idx);
        initialized = true;
    });

    setWindowTitle("XCamScreen (Camera / Screen Recorder)");
    resize(1100, 720);
}

CameraMainWindow::~CameraMainWindow()
{
    if (pipFloatWindow) {
        pipFloatWindow->close();
        delete pipFloatWindow;
        pipFloatWindow = nullptr;
    }
    delete ui;
}

// -------------------------------------------------------------
// Window events
// -------------------------------------------------------------
void CameraMainWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event);

    // Smooth fade-in on first launch
    if (!shownOnce) {
        shownOnce = true;
        setWindowOpacity(0.0);
        auto *anim = new QPropertyAnimation(this, "windowOpacity");
        anim->setDuration(320);
        anim->setStartValue(0.0);
        anim->setEndValue(1.0);
        anim->setEasingCurve(QEasingCurve::OutCubic);
        anim->start(QAbstractAnimation::DeleteWhenStopped);
    }
}

void CameraMainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    updatePipOverlayGeometry();
}

void CameraMainWindow::closeEvent(QCloseEvent *event)
{
    if (!forceQuit && (isRecording || countdownActive)) {
        auto r = QMessageBox::question(
            this, "Recording in progress",
            "A recording is still running.\nStop and save it, then exit?",
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (r == QMessageBox::No) {
            event->ignore();
            return;
        }
    }

    // Wait until the MP4 is fully finalised - otherwise the file can be corrupt.
    stopRecordingAndWait(8000);

    saveSettings();

    if (pipFloatWindow) pipFloatWindow->close();
    if (trayIcon) trayIcon->hide();
    event->accept();
}

void CameraMainWindow::quitApplication()
{
    forceQuit = true;
    if (close())
        qApp->quit();
    else
        forceQuit = false;
}

// -------------------------------------------------------------
// Settings persistence
// -------------------------------------------------------------
void CameraMainWindow::loadSettings()
{
    QSettings s;

    customOutputDir    = s.value("output/dir").toString();
    countdownSeconds   = s.value("recording/countdown", 3).toInt();
    audioKbps          = s.value("audio/kbps", 192).toInt();
    micVolume          = qBound(0, s.value("audio/volume", 80).toInt(), 100);
    hideWhileRecording = s.value("recording/hideWindow", true).toBool();

    {
        QSignalBlocker b1(ui->resolution_comboBox);
        QSignalBlocker b2(ui->bitrate_comboBox);
        QSignalBlocker b3(ui->fps_comboBox);
        QSignalBlocker b4(ui->record_audio_checkBox);
        QSignalBlocker b5(ui->hardware_acceleration_checkBox);
        QSignalBlocker b6(ui->show_live_preview_checkBox);
        QSignalBlocker b7(ui->pip_position_comboBox);
        QSignalBlocker b8(ui->pip_size_slider);
        QSignalBlocker b9(ui->pip_shape_comboBox);
        QSignalBlocker b10(ui->camera_comboBox);
        QSignalBlocker b11(ui->mic_comboBox);
        QSignalBlocker b12(ui->screen_comboBox);

        if (s.contains("video/resolution")) selectSize(ui->resolution_comboBox, s.value("video/resolution").toSize());
        if (s.contains("video/bitrate"))    selectInt (ui->bitrate_comboBox,    s.value("video/bitrate").toInt());
        if (s.contains("video/fps"))        selectInt (ui->fps_comboBox,        s.value("video/fps").toInt());

        ui->record_audio_checkBox->setChecked(s.value("audio/enabled", true).toBool());
        ui->hardware_acceleration_checkBox->setChecked(s.value("recording/hardware", true).toBool());
        ui->show_live_preview_checkBox->setChecked(s.value("ui/livePreview", true).toBool());

        ui->pip_position_comboBox->setCurrentIndex(
            qBound(0, s.value("pip/position", 0).toInt(), ui->pip_position_comboBox->count() - 1));
        ui->pip_size_slider->setValue(s.value("pip/size", 25).toInt());
        ui->pip_shape_comboBox->setCurrentIndex(
            qBound(0, s.value("pip/shape", 0).toInt(), ui->pip_shape_comboBox->count() - 1));

        const int camIdx = ui->camera_comboBox->findText(s.value("devices/camera").toString());
        if (camIdx >= 0) ui->camera_comboBox->setCurrentIndex(camIdx);
        const int micIdx = ui->mic_comboBox->findText(s.value("devices/mic").toString());
        if (micIdx >= 0) ui->mic_comboBox->setCurrentIndex(micIdx);
        const int scrIdx = s.value("devices/screen", 0).toInt();
        if (scrIdx >= 0 && scrIdx < ui->screen_comboBox->count())
            ui->screen_comboBox->setCurrentIndex(scrIdx);

        {
            QSignalBlocker bm(micSlider);
            micSlider->setValue(micVolume);
        }
    }
    micLabel->setText(QString("Mic %1%").arg(micVolume));

    if (s.contains("window/geometry"))
        restoreGeometry(s.value("window/geometry").toByteArray());

    // Sync menu check-marks with the restored values
    for (QAction *a : countdownGroup->actions())
        a->setChecked(a->data().toInt() == countdownSeconds);
    for (QAction *a : audioGroup->actions())
        a->setChecked(a->data().toInt() == audioKbps);
    actHideWindow->setChecked(hideWhileRecording);

    updateStatusText();
}

void CameraMainWindow::saveSettings()
{
    QSettings s;
    s.setValue("window/geometry",   saveGeometry());
    s.setValue("ui/mode",           ui->mode_comboBox->currentIndex());
    s.setValue("ui/livePreview",    ui->show_live_preview_checkBox->isChecked());
    s.setValue("video/resolution",  ui->resolution_comboBox->currentData().toSize());
    s.setValue("video/bitrate",     ui->bitrate_comboBox->currentData().toInt());
    s.setValue("video/fps",         ui->fps_comboBox->currentData().toInt());
    s.setValue("audio/enabled",     ui->record_audio_checkBox->isChecked());
    s.setValue("audio/kbps",        audioKbps);
    s.setValue("audio/volume",      micVolume);
    s.setValue("recording/hardware",    ui->hardware_acceleration_checkBox->isChecked());
    s.setValue("recording/countdown",   countdownSeconds);
    s.setValue("recording/hideWindow",  hideWhileRecording);
    s.setValue("pip/position",      ui->pip_position_comboBox->currentIndex());
    s.setValue("pip/size",          ui->pip_size_slider->value());
    s.setValue("pip/shape",         ui->pip_shape_comboBox->currentIndex());
    s.setValue("devices/camera",    ui->camera_comboBox->currentText());
    s.setValue("devices/mic",       ui->mic_comboBox->currentText());
    s.setValue("devices/screen",    ui->screen_comboBox->currentIndex());
    s.setValue("output/dir",        customOutputDir);
}

// -------------------------------------------------------------
// Menus
// -------------------------------------------------------------
QAction *CameraMainWindow::makeAction(QMenu *menu, const QString &text,
                                      const QKeySequence &key, bool checkable)
{
    auto *a = new QAction(text, this);
    if (!key.isEmpty())
        a->setShortcut(key);
    a->setCheckable(checkable);
    menu->addAction(a);
    return a;
}

void CameraMainWindow::createMenus()
{
    QMenuBar *mb = menuBar();

    // ---- File ----
    QMenu *file = mb->addMenu("&File");
    QAction *openDir = makeAction(file, "Open Recordings Folder", QKeySequence("Ctrl+O"));
    connect(openDir, &QAction::triggered, this, &CameraMainWindow::openOutputFolder);
    QAction *chooseDir = makeAction(file, "Choose Output Folder…");
    connect(chooseDir, &QAction::triggered, this, &CameraMainWindow::chooseOutputFolder);
    file->addSeparator();
    QAction *quit = makeAction(file, "Quit", QKeySequence("Ctrl+Q"));
    connect(quit, &QAction::triggered, this, &CameraMainWindow::quitApplication);

    // ---- Recording ----
    QMenu *rec = mb->addMenu("&Recording");
    actToggleRecord = makeAction(rec, "Start Recording", QKeySequence(Qt::Key_F9));
    connect(actToggleRecord, &QAction::triggered, this, &CameraMainWindow::toggleRecording);
    actPhoto = makeAction(rec, "Take Photo", QKeySequence(Qt::Key_F10));
    connect(actPhoto, &QAction::triggered, this, &CameraMainWindow::capturePhoto);
    rec->addSeparator();

    // Quality presets
    QMenu *presets = rec->addMenu("Quality Preset");
    presetGroup = new QActionGroup(this);
    presetGroup->setExclusionPolicy(QActionGroup::ExclusionPolicy::ExclusiveOptional);
    for (int i = 0; i < int(sizeof(kPresets) / sizeof(kPresets[0])); ++i) {
        QAction *a = makeAction(presets, kPresets[i].name, QKeySequence(), true);
        presetGroup->addAction(a);
        connect(a, &QAction::triggered, this, [this, i]{ applyPreset(i); });
    }

    // Audio quality
    QMenu *audioMenu = rec->addMenu("Audio Quality");
    audioGroup = new QActionGroup(this);
    const struct { const char *text; int kbps; } audioOpts[] = {
        { "Standard  -  128 kbps AAC", 128 },
        { "High  -  192 kbps AAC",     192 },
        { "Studio  -  320 kbps AAC",   320 },
    };
    for (const auto &o : audioOpts) {
        QAction *a = makeAction(audioMenu, o.text, QKeySequence(), true);
        a->setData(o.kbps);
        a->setChecked(o.kbps == audioKbps);
        audioGroup->addAction(a);
        connect(a, &QAction::triggered, this, [this, kbps = o.kbps]{
            audioKbps = kbps;
            toast(QString("Audio quality: %1 kbps").arg(kbps), kBlue);
        });
    }

    // Countdown
    QMenu *cd = rec->addMenu("Countdown Before Recording");
    countdownGroup = new QActionGroup(this);
    const struct { const char *text; int secs; } cdOpts[] = {
        { "Off", 0 }, { "3 seconds", 3 }, { "5 seconds", 5 }, { "10 seconds", 10 },
    };
    for (const auto &o : cdOpts) {
        QAction *a = makeAction(cd, o.text, QKeySequence(), true);
        a->setData(o.secs);
        a->setChecked(o.secs == countdownSeconds);
        countdownGroup->addAction(a);
        connect(a, &QAction::triggered, this, [this, secs = o.secs]{ countdownSeconds = secs; });
    }

    actHideWindow = makeAction(rec, "Hide Window While Recording Screen", QKeySequence(), true);
    actHideWindow->setChecked(hideWhileRecording);
    actHideWindow->setToolTip("Keeps this window out of your screen recording.");
    connect(actHideWindow, &QAction::toggled, this, [this](bool on){ hideWhileRecording = on; });

    // ---- View ----
    QMenu *view = mb->addMenu("&View");
    actFullscreen = makeAction(view, "Fullscreen", QKeySequence(Qt::Key_F11));
    connect(actFullscreen, &QAction::triggered, this, &CameraMainWindow::toggleFullscreenPreview);
    actOnTop = makeAction(view, "Always on Top", QKeySequence(), true);
    connect(actOnTop, &QAction::toggled, this, [this](bool on){
        setWindowFlag(Qt::WindowStaysOnTopHint, on);
        show();
    });

    // ---- Help ----
    QMenu *help = mb->addMenu("&Help");
    QAction *keys = makeAction(help, "Keyboard Shortcuts", QKeySequence(Qt::Key_F1));
    connect(keys, &QAction::triggered, this, &CameraMainWindow::showShortcuts);
    QAction *privacy = makeAction(help, "Privacy Policy");
    connect(privacy, &QAction::triggered, this, []{
        QDesktopServices::openUrl(QUrl("https://github.com/arshc0der/XCamScreen/blob/main/docs/Privacy-Policy.md"));
    });
    help->addSeparator();
    QAction *about = makeAction(help, "About XCamScreen");
    connect(about, &QAction::triggered, this, &CameraMainWindow::showAbout);
}

void CameraMainWindow::showShortcuts()
{
    QMessageBox::information(this, "Keyboard Shortcuts",
        "F9\t\tStart / stop recording\n"
        "F10\t\tTake photo (camera mode)\n"
        "F11\t\tFullscreen\n"
        "Ctrl+O\t\tOpen recordings folder\n"
        "Ctrl+Q\t\tQuit\n"
        "F1\t\tThis help\n\n"
        "Floating camera bubble:\n"
        "Drag = move,  Scroll = resize,  Double-click = square / circle");
}

void CameraMainWindow::showAbout()
{
    QMessageBox::about(this, "About XCamScreen",
        QString("<h3>XCamScreen %1</h3>"
                "<p>Fast, offline, privacy-focused camera and screen recorder.<br>"
                "No accounts, no uploads, no tracking.</p>"
                "<p>MIT License &copy; 2025 Arsh</p>")
            .arg(QCoreApplication::applicationVersion()));
}

void CameraMainWindow::toggleFullscreenPreview()
{
    if (isFullScreen()) showNormal();
    else                showFullScreen();
}

// -------------------------------------------------------------
// Status bar
// -------------------------------------------------------------
void CameraMainWindow::createStatusWidgets()
{
    QStatusBar *sb = ui->statusbar;
    sb->setSizeGripEnabled(false);

    statusLabel = new QLabel("Ready");
    sb->addWidget(statusLabel, 1);

    sizeLabel = new QLabel;
    diskLabel = new QLabel;
    micLabel  = new QLabel(QString("Mic %1%").arg(micVolume));

    micSlider = new QSlider(Qt::Horizontal);
    micSlider->setObjectName("micVolumeSlider");
    micSlider->setRange(0, 100);
    micSlider->setValue(micVolume);
    micSlider->setFixedWidth(110);
    micSlider->setToolTip("Microphone volume");

    sb->addPermanentWidget(sizeLabel);
    sb->addPermanentWidget(diskLabel);
    sb->addPermanentWidget(micLabel);
    sb->addPermanentWidget(micSlider);

    connect(micSlider, &QSlider::valueChanged, this, [this](int v){
        micVolume = v;
        micLabel->setText(QString("Mic %1%").arg(v));
        if (audioInput)
            audioInput->setVolume(v / 100.0f);
    });
}

void CameraMainWindow::updateStatusText()
{
    if (!statusLabel || isRecording)
        return;

    const QSize res = ui->resolution_comboBox->currentData().toSize();
    const QString resText = res.isValid() ? QString("%1×%2").arg(res.width()).arg(res.height())
                                          : QString("native");
    statusLabel->setText(QString("Ready   ·   %1   ·   %2 fps   ·   %3")
                             .arg(resText)
                             .arg(ui->fps_comboBox->currentData().toInt())
                             .arg(ui->bitrate_comboBox->currentText()));
}

void CameraMainWindow::toast(const QString &message, const QColor &accent, const QString &reveal)
{
    revealPath = reveal;

    // If the window is hidden (recording to tray) use a system notification instead.
    if (!isVisible() || isMinimized()) {
        if (trayIcon && trayIcon->isVisible())
            trayIcon->showMessage("XCamScreen", message, QSystemTrayIcon::Information, 4000);
        return;
    }
    toastOverlay->showToast(message, accent, reveal.isEmpty() ? 3500 : 7000, !reveal.isEmpty());
}

// -------------------------------------------------------------
// Tray Icon
// -------------------------------------------------------------
QIcon CameraMainWindow::trayIconFor(bool recording) const
{
    QPixmap pm = QIcon(":/res/logo.png").pixmap(64, 64);
    if (pm.isNull())
        pm = style()->standardIcon(QStyle::SP_ComputerIcon).pixmap(64, 64);

    if (recording) {
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(Qt::white, 3));
        p.setBrush(kRed);
        p.drawEllipse(QRectF(36, 36, 26, 26));
    }
    return QIcon(pm);
}

void CameraMainWindow::createTrayIcon()
{
    trayIcon = new QSystemTrayIcon(this);
    trayIcon->setIcon(trayIconFor(false));
    trayIcon->setToolTip("XCamScreen");

    trayMenu = new QMenu(this);
    actionShow  = new QAction("Show Window", this);
    actionStart = new QAction("Start Recording", this);
    actionStop  = new QAction("Stop Recording", this);
    actionQuit  = new QAction("Quit", this);
    actionStop->setEnabled(false);

    trayMenu->addAction(actionShow);
    trayMenu->addSeparator();
    trayMenu->addAction(actionStart);
    trayMenu->addAction(actionStop);
    trayMenu->addSeparator();
    trayMenu->addAction(actionQuit);

    trayIcon->setContextMenu(trayMenu);
    trayIcon->show();

    connect(trayIcon, &QSystemTrayIcon::activated, this, &CameraMainWindow::trayIconActivated);

    connect(actionShow, &QAction::triggered, this, [this]{
        showNormal();
        raise();
        activateWindow();
    });
    connect(actionStart, &QAction::triggered, this, &CameraMainWindow::startRecording);
    connect(actionStop,  &QAction::triggered, this, &CameraMainWindow::stopRecording);
    connect(actionQuit,  &QAction::triggered, this, &CameraMainWindow::quitApplication);
}

void CameraMainWindow::trayIconActivated(QSystemTrayIcon::ActivationReason reason)
{
    if (reason == QSystemTrayIcon::Trigger) {
        if (isHidden() || isMinimized()) {
            showNormal();
            raise();
            activateWindow();
        } else {
            hide();
        }
    }
}

// -------------------------------------------------------------
// Device refresh / hot-plug
// -------------------------------------------------------------
void CameraMainWindow::refreshDevices()
{
    cameraDevices = QMediaDevices::videoInputs();
    audioDevices  = QMediaDevices::audioInputs();
    screenList    = QGuiApplication::screens();

    QSignalBlocker b1(ui->camera_comboBox);
    QSignalBlocker b2(ui->mic_comboBox);
    QSignalBlocker b3(ui->screen_comboBox);

    // Cameras (select the system default first)
    ui->camera_comboBox->clear();
    int defCam = 0;
    for (int i = 0; i < cameraDevices.size(); ++i) {
        ui->camera_comboBox->addItem(cameraDevices[i].description());
        if (cameraDevices[i].isDefault()) defCam = i;
    }
    if (cameraDevices.isEmpty())
        ui->camera_comboBox->addItem("No camera found");
    else
        ui->camera_comboBox->setCurrentIndex(defCam);

    // Microphones
    ui->mic_comboBox->clear();
    int defMic = 0;
    for (int i = 0; i < audioDevices.size(); ++i) {
        ui->mic_comboBox->addItem(audioDevices[i].description());
        if (audioDevices[i].isDefault()) defMic = i;
    }
    if (audioDevices.isEmpty())
        ui->mic_comboBox->addItem("No microphone found");
    else
        ui->mic_comboBox->setCurrentIndex(defMic);

    // Screens (show real pixel size, not DPI-scaled size)
    ui->screen_comboBox->clear();
    for (int i = 0; i < screenList.size(); ++i) {
        QScreen *s = screenList.at(i);
        ui->screen_comboBox->addItem(
            QString("Screen %1 (%2×%3)")
                .arg(i + 1)
                .arg(qRound(s->size().width()  * s->devicePixelRatio()))
                .arg(qRound(s->size().height() * s->devicePixelRatio())));
    }
    if (screenList.isEmpty())
        ui->screen_comboBox->addItem("No screen found");
}

void CameraMainWindow::onDevicesChanged()
{
    if (isRecording || countdownActive)
        return;

    const QString prevCam = ui->camera_comboBox->currentText();
    const QString prevMic = ui->mic_comboBox->currentText();

    refreshDevices();

    {
        QSignalBlocker b1(ui->camera_comboBox);
        QSignalBlocker b2(ui->mic_comboBox);
        int c = ui->camera_comboBox->findText(prevCam);
        if (c >= 0) ui->camera_comboBox->setCurrentIndex(c);
        int m = ui->mic_comboBox->findText(prevMic);
        if (m >= 0) ui->mic_comboBox->setCurrentIndex(m);
    }

    const bool wasInitialized = initialized;
    initialized = false;                       // no mode-switch animation for hot-plug
    onModeChanged(ui->mode_comboBox->currentIndex());
    initialized = wasInitialized;
    toast("Devices updated", kBlue);
}

// -------------------------------------------------------------
// Mode & selection handlers
// -------------------------------------------------------------
void CameraMainWindow::onModeChanged(int idx)
{
    if (isRecording || countdownActive)
        return;                              // don't change mode while recording

    const int mode = ui->mode_comboBox->itemData(idx).toInt();   // 0 cam, 1 screen, 2 cam+screen
    const bool camScreenMode = (mode == 2);

    // Smooth dip-from-black transition when the user switches modes
    if (initialized)
        flashOverlay->flash(QColor(10, 14, 18), 0.92, 480, 0.0);

    // Restore the user's PiP choice *before* building the pipeline
    {
        QSignalBlocker b(ui->pip_show_checkBox);
        ui->pip_show_checkBox->setChecked(camScreenMode ? pipWanted : false);
    }

    switch (mode) {
    case 0:  setupCameraMode();    break;
    case 1:  setupScreenMode();    break;
    case 2:  setupCamScreenMode(); break;
    default: setupCameraMode();    break;
    }

    ui->pip_show_checkBox->setEnabled(camScreenMode);
    ui->pip_position_comboBox->setEnabled(camScreenMode);
    ui->pip_size_slider->setEnabled(camScreenMode);
    ui->pip_shape_comboBox->setEnabled(camScreenMode);
    ui->pip_floating_checkBox->setEnabled(camScreenMode);

    if (!camScreenMode) {
        if (pipFloatWindow) pipFloatWindow->hide();
        ui->pip_overlay_widget->hide();
    }

    actPhoto->setEnabled(mode == 0);
    updateStatusText();
}

void CameraMainWindow::onCameraSelectionChanged(int)
{
    if (isRecording || countdownActive) return;

    const int mode = ui->mode_comboBox->currentData().toInt();
    if      (mode == 0) setupCameraMode();
    else if (mode == 2) setupCamScreenMode();
}

void CameraMainWindow::onMicSelectionChanged(int)
{
    if (!isRecording && !countdownActive)
        setupAudioFromSelection();
}

void CameraMainWindow::onScreenSelectionChanged(int)
{
    if (isRecording || countdownActive) return;

    const int mode = ui->mode_comboBox->currentData().toInt();
    if      (mode == 1) setupScreenMode();
    else if (mode == 2) setupCamScreenMode();
}

void CameraMainWindow::onQualityChanged()
{
    // Manual change -> no preset is "active" any more
    if (QAction *a = presetGroup->checkedAction())
        a->setChecked(false);

    if (isRecording || countdownActive)
        return;

    // Re-select the best matching camera format for the new target
    if (ui->mode_comboBox->currentData().toInt() == 0 && camera)
        setupCameraMode();

    updateStatusText();
}

void CameraMainWindow::applyPreset(int index)
{
    if (index < 0 || index >= int(sizeof(kPresets) / sizeof(kPresets[0])))
        return;
    if (isRecording || countdownActive)
        return;

    const Preset &p = kPresets[index];
    {
        QSignalBlocker b1(ui->resolution_comboBox);
        QSignalBlocker b2(ui->fps_comboBox);
        QSignalBlocker b3(ui->bitrate_comboBox);
        selectSize(ui->resolution_comboBox, p.res);
        selectInt (ui->fps_comboBox, p.fps);
        ui->bitrate_comboBox->setCurrentIndex(0);       // Auto
    }

    if (ui->mode_comboBox->currentData().toInt() == 0 && camera)
        setupCameraMode();

    updateStatusText();
    toast(QString("Preset: %1").arg(QString::fromUtf8(p.name)), kBlue);
}

// -------------------------------------------------------------
// Camera format selection  (this is a big quality win: without it Qt
// uses the driver's default format, which is often 640×480)
// -------------------------------------------------------------
QCameraFormat CameraMainWindow::pickCameraFormat(const QCameraDevice &dev, QSize target, int fps) const
{
    const QSize want = target.isValid() ? target : QSize(1920, 1080);

    QCameraFormat best;
    double bestScore = 1e30;

    const auto formats = dev.videoFormats();
    for (const QCameraFormat &f : formats) {
        const QSize s = f.resolution();

        double score = qAbs(double(s.width()) * s.height() -
                            double(want.width()) * want.height());

        // Strongly prefer formats that can actually deliver the requested fps
        if (f.maxFrameRate() + 0.5f < fps)
            score += 1e9 * (fps - f.maxFrameRate());

        if (score < bestScore) {
            bestScore = score;
            best = f;
        }
    }
    return best;
}

void CameraMainWindow::startCameraWithBestFormat(QCamera *cam, const QCameraDevice &dev,
                                                 QSize target, int fps)
{
    const QCameraFormat fmt = pickCameraFormat(dev, target, fps);
    if (!fmt.isNull())
        cam->setCameraFormat(fmt);

    if (cam->isFocusModeSupported(QCamera::FocusModeAuto))
        cam->setFocusMode(QCamera::FocusModeAuto);

    cam->start();
}

QSize CameraMainWindow::sourceSize() const
{
    const int mode = ui->mode_comboBox->currentData().toInt();

    if (mode == 0 && camera) {
        const QSize s = camera->cameraFormat().resolution();
        if (s.isValid())
            return evenSize(s);
        return QSize(1920, 1080);
    }

    const int idx = ui->screen_comboBox->currentIndex();
    if (idx >= 0 && idx < screenList.size()) {
        QScreen *s = screenList.at(idx);
        return evenSize(QSize(qRound(s->size().width()  * s->devicePixelRatio()),
                              qRound(s->size().height() * s->devicePixelRatio())));
    }
    return QSize(1920, 1080);
}

// ~0.1 bits per pixel is a good H.264 default for mixed content
int CameraMainWindow::recommendedBitrate(QSize size, int fps) const
{
    const double bps = double(size.width()) * size.height() * fps * 0.10;
    return int(qBound(2'000'000.0, bps, 40'000'000.0));
}

// -------------------------------------------------------------
// Audio
// -------------------------------------------------------------
void CameraMainWindow::setupAudioFromSelection()
{
    if (audioInput) {
        captureSession.setAudioInput(nullptr);
        delete audioInput;
        audioInput = nullptr;
    }

    if (!ui->record_audio_checkBox->isChecked())
        return;

    const int idx = ui->mic_comboBox->currentIndex();
    if (idx < 0 || idx >= audioDevices.size())
        return;

    audioInput = new QAudioInput(audioDevices.at(idx), this);
    audioInput->setVolume(micVolume / 100.0f);      // user-controlled (was hard-coded to 55%)
    captureSession.setAudioInput(audioInput);
}

// -------------------------------------------------------------
// Camera / Screen setup
// -------------------------------------------------------------
void CameraMainWindow::setupCameraMode()
{
    if (pipFloatWindow) {
        pipFloatWindow->close();
        delete pipFloatWindow;
        pipFloatWindow = nullptr;
    }

    pipSession.setCamera(nullptr);
    pipSession.setVideoOutput(nullptr);
    ui->pip_overlay_widget->hide();

    if (screenCapture) {
        screenCapture->stop();
        captureSession.setScreenCapture(nullptr);
        delete screenCapture;
        screenCapture = nullptr;
    }
    if (camera) {
        camera->stop();
        captureSession.setCamera(nullptr);
        delete camera;
        camera = nullptr;
    }
    if (imageCapture) {
        captureSession.setImageCapture(nullptr);
        delete imageCapture;
        imageCapture = nullptr;
    }

    const int idx = ui->camera_comboBox->currentIndex();
    if (idx < 0 || idx >= cameraDevices.size()) {
        ui->capture_photo_pushButton->setEnabled(false);
        actPhoto->setEnabled(false);
        statusLabel->setText("No camera found - connect a webcam or switch to Screen mode");
        return;
    }

    camera       = new QCamera(cameraDevices.at(idx), this);
    imageCapture = new QImageCapture(this);
    imageCapture->setQuality(QImageCapture::VeryHighQuality);
    imageCapture->setFileFormat(QImageCapture::JPEG);

    connect(imageCapture, &QImageCapture::imageSaved, this,
            [this](int, const QString &fileName){
                toast("Photo saved  -  click to show in folder", kGreen, fileName);
            });
    connect(imageCapture, &QImageCapture::errorOccurred, this,
            [this](int, QImageCapture::Error, const QString &err){
                toast("Photo failed: " + err, kRed);
            });

    captureSession.setCamera(camera);
    captureSession.setImageCapture(imageCapture);
    captureSession.setVideoOutput(ui->video_widget);

    setupAudioFromSelection();

    const QSize target = ui->resolution_comboBox->currentData().toSize();
    startCameraWithBestFormat(camera, cameraDevices.at(idx), target,
                              ui->fps_comboBox->currentData().toInt());

    ui->capture_photo_pushButton->setEnabled(true);
    actPhoto->setEnabled(true);
}

void CameraMainWindow::setupScreenMode()
{
    if (pipFloatWindow) {
        pipFloatWindow->close();
        delete pipFloatWindow;
        pipFloatWindow = nullptr;
    }

    pipSession.setCamera(nullptr);
    pipSession.setVideoOutput(nullptr);
    ui->pip_overlay_widget->hide();

    if (camera) {
        camera->stop();
        captureSession.setCamera(nullptr);
        delete camera;
        camera = nullptr;
    }
    if (imageCapture) {
        captureSession.setImageCapture(nullptr);
        delete imageCapture;
        imageCapture = nullptr;
    }
    if (screenCapture) {
        screenCapture->stop();
        captureSession.setScreenCapture(nullptr);
        delete screenCapture;
        screenCapture = nullptr;
    }

    const int idx = ui->screen_comboBox->currentIndex();
    if (idx < 0 || idx >= screenList.size()) {
        ui->capture_photo_pushButton->setEnabled(false);
        return;
    }

    screenCapture = new QScreenCapture(this);
    screenCapture->setScreen(screenList.at(idx));

    captureSession.setScreenCapture(screenCapture);
    captureSession.setVideoOutput(ui->video_widget);

    setupAudioFromSelection();

    screenCapture->start();
    ui->capture_photo_pushButton->setEnabled(false);   // no still photos from a screen
}

// -------------------------------------------------------------
// Cam + Screen: screen is recorded; the camera bubble is a floating
// window on the desktop (so it is captured) or an embedded preview.
// -------------------------------------------------------------
void CameraMainWindow::setupCamScreenMode()
{
    if (pipFloatWindow) {
        pipFloatWindow->close();
        delete pipFloatWindow;
        pipFloatWindow = nullptr;
    }

    if (camera) {
        camera->stop();
        pipSession.setCamera(nullptr);
        captureSession.setCamera(nullptr);
        delete camera;
        camera = nullptr;
    }
    if (imageCapture) {
        captureSession.setImageCapture(nullptr);
        delete imageCapture;
        imageCapture = nullptr;
    }
    if (screenCapture) {
        screenCapture->stop();
        captureSession.setScreenCapture(nullptr);
        delete screenCapture;
        screenCapture = nullptr;
    }

    // Main video = Screen
    const int screenIdx = ui->screen_comboBox->currentIndex();
    if (screenIdx < 0 || screenIdx >= screenList.size()) {
        ui->capture_photo_pushButton->setEnabled(false);
        return;
    }

    screenCapture = new QScreenCapture(this);
    screenCapture->setScreen(screenList.at(screenIdx));

    captureSession.setScreenCapture(screenCapture);
    captureSession.setVideoOutput(ui->video_widget);
    setupAudioFromSelection();
    screenCapture->start();

    ui->capture_photo_pushButton->setEnabled(false);

    // Separate camera session -> PiP
    const int camIdx = ui->camera_comboBox->currentIndex();
    if (camIdx < 0 || camIdx >= cameraDevices.size()) {
        ui->pip_overlay_widget->hide();
        pipSession.setCamera(nullptr);
        pipSession.setVideoOutput(nullptr);
        toast("No camera found - recording screen only", kAmber);
        return;
    }

    camera = new QCamera(cameraDevices.at(camIdx), this);
    pipSession.setCamera(camera);

    if (ui->pip_floating_checkBox->isChecked() && ui->pip_show_checkBox->isChecked()) {
        ui->pip_overlay_widget->hide();
        showFloatingPip();
    } else {
        pipSession.setVideoOutput(pipVideoWidget);
        updatePipOverlayGeometry();
    }

    // A small bubble does not need more than 720p30
    startCameraWithBestFormat(camera, cameraDevices.at(camIdx), QSize(1280, 720),
                              qMin(30, ui->fps_comboBox->currentData().toInt()));
}

// -------------------------------------------------------------
// PiP overlay geometry (embedded preview)
// -------------------------------------------------------------
void CameraMainWindow::updatePipOverlayGeometry()
{
    if (!ui->pip_overlay_widget || !pipVideoWidget)
        return;

    const int  mode            = ui->mode_comboBox->currentData().toInt();
    const bool pipChecked      = ui->pip_show_checkBox->isChecked();
    const bool floatingChecked = ui->pip_floating_checkBox->isChecked();

    const bool showEmbedded = (mode == 2) && pipChecked && !floatingChecked;

    if (!showEmbedded) {
        ui->pip_overlay_widget->hide();
        ui->pip_overlay_widget->clearMask();
        return;
    }

    const QRect area = ui->video_widget->geometry();
    if (area.width() <= 0 || area.height() <= 0) {
        ui->pip_overlay_widget->hide();
        return;
    }

    const int percent = qBound(10, ui->pip_size_slider->value(), 80);

    int w = area.width()  * percent / 100;
    int h = area.height() * percent / 100;

    if (w * 9 > h * 16) w = h * 16 / 9;
    else                h = w * 9 / 16;

    const int posIdx = ui->pip_position_comboBox->currentIndex();
    const int margin = 10;
    int x, y;

    switch (posIdx) {
    case 1:  x = area.left() + margin;           y = area.bottom() - h - margin; break;
    case 2:  x = area.right() - w - margin;      y = area.top() + margin;        break;
    case 3:  x = area.left() + margin;           y = area.top() + margin;        break;
    default: x = area.right() - w - margin;      y = area.bottom() - h - margin; break;
    }

    ui->pip_overlay_widget->setGeometry(QRect(x, y, w, h));
    ui->pip_overlay_widget->raise();
    ui->pip_overlay_widget->show();
    pipVideoWidget->setGeometry(ui->pip_overlay_widget->rect());

    if (ui->pip_shape_comboBox->currentIndex() == 1)
        ui->pip_overlay_widget->setMask(QRegion(ui->pip_overlay_widget->rect(), QRegion::Ellipse));
    else
        ui->pip_overlay_widget->clearMask();
}

// -------------------------------------------------------------
// Floating PiP window creation / update
// -------------------------------------------------------------
void CameraMainWindow::showFloatingPip()
{
    if (!pipFloatWindow) {
        pipFloatWindow = new PipFloatWindow();

        // Place it on the screen that is being captured, in the chosen corner
        const int scrIdx = ui->screen_comboBox->currentIndex();
        QScreen *screen = (scrIdx >= 0 && scrIdx < screenList.size())
                              ? screenList.at(scrIdx)
                              : QGuiApplication::primaryScreen();
        const QRect s = screen->geometry();

        const int percent = qBound(10, ui->pip_size_slider->value(), 40);
        int w = s.width() * percent / 100;
        int h = w * 9 / 16;
        pipFloatWindow->resize(w, h);

        pipFloatWindow->setCircleShape(ui->pip_shape_comboBox->currentIndex() == 1);

        const int margin = 24;
        const int fw = pipFloatWindow->width(), fh = pipFloatWindow->height();
        int x, y;
        switch (ui->pip_position_comboBox->currentIndex()) {
        case 1:  x = s.left() + margin;              y = s.bottom() - fh - margin; break;
        case 2:  x = s.right() - fw - margin;        y = s.top() + margin;         break;
        case 3:  x = s.left() + margin;              y = s.top() + margin;         break;
        default: x = s.right() - fw - margin;        y = s.bottom() - fh - margin; break;
        }
        pipFloatWindow->move(x, y);
    }

    pipSession.setVideoOutput(pipFloatWindow->videoWidget());
    pipFloatWindow->show();
    pipFloatWindow->raise();
}

// -------------------------------------------------------------
// Output paths
// -------------------------------------------------------------
QString CameraMainWindow::outputDir() const
{
    if (!customOutputDir.isEmpty() && QFileInfo(customOutputDir).isDir())
        return customOutputDir;

    QString base = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    if (base.isEmpty())
        base = QDir::homePath();
    return QDir(base).filePath("XCamScreen");
}

QString CameraMainWindow::buildOutputFileName(const QString &prefix, const QString &ext)
{
    QDir dir(outputDir());
    if (!dir.exists())
        dir.mkpath(".");

    return dir.filePath(QString("%1_%2.%3")
                            .arg(prefix,
                                 QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss"),
                                 ext));
}

void CameraMainWindow::chooseOutputFolder()
{
    const QString dir = QFileDialog::getExistingDirectory(
        this, "Choose where recordings and photos are saved", outputDir());
    if (dir.isEmpty())
        return;

    customOutputDir = dir;
    toast("Saving to: " + dir, kBlue);
}

void CameraMainWindow::openOutputFolder()
{
    QDir d(outputDir());
    if (!d.exists())
        d.mkpath(".");
    QDesktopServices::openUrl(QUrl::fromLocalFile(d.absolutePath()));
}

void CameraMainWindow::revealLastRecording()
{
    const QString path = revealPath.isEmpty() ? lastRecordingPath : revealPath;
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        openOutputFolder();
        return;
    }
#ifdef Q_OS_WIN
    QProcess::startDetached("explorer.exe", { "/select," + QDir::toNativeSeparators(path) });
#else
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
#endif
}

// -------------------------------------------------------------
// Photo capture (with camera-flash animation)
// -------------------------------------------------------------
void CameraMainWindow::capturePhoto()
{
    if (!imageCapture || !camera)
        return;

    QString file = buildOutputFileName("photo", "jpg");
    // Photos go next to videos unless the user chose a custom folder
    imageCapture->captureToFile(file);

    flashOverlay->flash(Qt::white, 0.85, 380, 0.12);
}

// -------------------------------------------------------------
// Recording
// -------------------------------------------------------------
bool CameraMainWindow::hasCaptureSource() const
{
    return camera || screenCapture;
}

void CameraMainWindow::toggleRecording()
{
    if (isRecording || countdownActive) stopRecording();
    else                                startRecording();
}

void CameraMainWindow::startRecording()
{
    if (isRecording || countdownActive)
        return;

    if (!hasCaptureSource()) {
        toast("No camera or screen available to record", kRed);
        return;
    }

    // Disk space pre-check
    QDir().mkpath(outputDir());
    const QStorageInfo si(outputDir());
    if (si.isValid() && si.bytesAvailable() < kMinStartBytes) {
        QMessageBox::warning(this, "Not enough disk space",
            QString("Only %1 free in the output folder.\n"
                    "Free up space or choose another folder (File → Choose Output Folder).")
                .arg(sizeText(si.bytesAvailable())));
        return;
    }

    if (countdownSeconds <= 0) {
        beginRecording();
        return;
    }

    countdownActive    = true;
    countdownRemaining = countdownSeconds;

    ui->start_record_pushButton->setEnabled(false);
    ui->start_record_pushButton->setText("Starting...");
    ui->stop_record_pushButton->setEnabled(true);        // acts as "cancel"
    actToggleRecord->setText("Cancel Countdown");
    actionStart->setEnabled(false);
    actionStop->setEnabled(true);

    countdownOverlay->showCountdown(countdownRemaining);
    countdownTimer->start();
}

void CameraMainWindow::onCountdownTick()
{
    --countdownRemaining;
    if (countdownRemaining > 0) {
        countdownOverlay->showCountdown(countdownRemaining);
        return;
    }

    countdownTimer->stop();
    countdownOverlay->dismiss();
    countdownActive = false;
    beginRecording();
}

void CameraMainWindow::cancelCountdown()
{
    countdownTimer->stop();
    countdownOverlay->dismiss();
    countdownActive = false;

    setUiRecordingState(false);
    toast("Recording cancelled", kAmber);
}

void CameraMainWindow::beginRecording()
{
    if (!mediaRecorder || isRecording)
        return;

    const int  mode           = ui->mode_comboBox->currentData().toInt();
    const bool camScreenMode  = (mode == 2);
    const bool pipChecked     = ui->pip_show_checkBox->isChecked();

    // ---- Video settings ----
    const QSize res = ui->resolution_comboBox->currentData().toSize();   // invalid = native
    const int   fps = ui->fps_comboBox->currentData().toInt();
    int bitrate     = ui->bitrate_comboBox->currentData().toInt();
    if (bitrate <= 0)
        bitrate = recommendedBitrate(res.isValid() ? evenSize(res) : sourceSize(), fps);

    QMediaFormat fmt;
    fmt.setFileFormat(QMediaFormat::MPEG4);
    fmt.setVideoCodec(QMediaFormat::VideoCodec::H264);
    if (ui->record_audio_checkBox->isChecked() && audioInput)
        fmt.setAudioCodec(QMediaFormat::AudioCodec::AAC);

    mediaRecorder->setMediaFormat(fmt);
    mediaRecorder->setEncodingMode(QMediaRecorder::AverageBitRateEncoding);
    if (res.isValid())
        mediaRecorder->setVideoResolution(evenSize(res));
    mediaRecorder->setVideoBitRate(bitrate);
    mediaRecorder->setVideoFrameRate(fps);

    // ---- Audio settings: 48 kHz stereo AAC (was driver default / 55% volume) ----
    mediaRecorder->setAudioSampleRate(48000);
    mediaRecorder->setAudioChannelCount(2);
    mediaRecorder->setAudioBitRate(audioKbps * 1000);

    const QString prefix = camera && mode == 0 ? "camera" : (camScreenMode ? "camscreen" : "screen");
    const QString file   = buildOutputFileName(prefix, "mp4");
    mediaRecorder->setOutputLocation(QUrl::fromLocalFile(file));
    lastRecordingPath = file;

    // ---- PiP: only a *floating* bubble is part of the recording (it is on the
    //      desktop, so the screen capture sees it). An embedded preview is not.
    if (camScreenMode && pipChecked) {
        if (!ui->pip_floating_checkBox->isChecked()) {
            QSignalBlocker b(ui->pip_floating_checkBox);
            ui->pip_floating_checkBox->setChecked(true);
            ui->pip_overlay_widget->hide();
            toast("Camera bubble switched to Floating so it is included in the recording", kAmber);
        }
        showFloatingPip();
    }

    if (!ui->show_live_preview_checkBox->isChecked())
        captureSession.setVideoOutput(nullptr);

    recordingFailed = false;
    lowDiskWarned   = false;

    mediaRecorder->record();

    elapsed.start();
    ui->record_timer_label->setText("<span style='color:#FF3B30'>●</span> 0:00");
    ui->record_timer_label->show();
    recordTimer->start();
    healthTimer->start();
    isRecording = true;
    setUiRecordingState(true);

    // Keep this window out of a screen recording
    windowHiddenForRec = false;
    if (hideWhileRecording && mode != 0 && QSystemTrayIcon::isSystemTrayAvailable()) {
        windowHiddenForRec = true;
        hide();
        trayIcon->showMessage("XCamScreen", "Recording started. Click the tray icon to stop.",
                              QSystemTrayIcon::Information, 3000);
    }
}

void CameraMainWindow::stopRecording()
{
    if (countdownActive) {
        cancelCountdown();
        return;
    }
    if (!mediaRecorder || !isRecording)
        return;

    // Finalisation happens in onRecorderStateChanged(StoppedState)
    mediaRecorder->stop();
}

// Used on exit so the MP4 is fully written before the process ends.
bool CameraMainWindow::stopRecordingAndWait(int timeoutMs)
{
    if (countdownActive) {
        cancelCountdown();
        return true;
    }
    if (!isRecording)
        return true;

    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);

    connect(mediaRecorder, &QMediaRecorder::recorderStateChanged, &loop,
            [&loop](QMediaRecorder::RecorderState s){
                if (s == QMediaRecorder::StoppedState)
                    loop.quit();
            });
    connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);

    mediaRecorder->stop();
    if (mediaRecorder->recorderState() != QMediaRecorder::StoppedState) {
        timeout.start(timeoutMs);
        loop.exec();
    }

    if (isRecording)
        finalizeRecording();
    return !isRecording;
}

void CameraMainWindow::onRecorderStateChanged(QMediaRecorder::RecorderState state)
{
    if (state == QMediaRecorder::StoppedState && isRecording)
        finalizeRecording();
}

void CameraMainWindow::onRecorderError(QMediaRecorder::Error error, const QString &errorString)
{
    if (error == QMediaRecorder::NoError)
        return;

    recordingFailed = true;

    // If a GPU encoder was in use, fall back to software on the next launch.
    const bool hwWasOn = ui->hardware_acceleration_checkBox->isChecked();
    if (hwWasOn)
        QSettings().setValue("recording/hardware", false);

    if (windowHiddenForRec || isHidden()) {
        showNormal();
        raise();
        activateWindow();
    }

    QMessageBox::warning(this, "Recording problem",
        "The recording stopped because of an error:\n\n" + errorString +
        (hwWasOn ? "\n\nHardware encoding has been switched off for the next launch "
                   "in case the GPU encoder caused this."
                 : QString()));

    if (isRecording && mediaRecorder->recorderState() == QMediaRecorder::StoppedState)
        finalizeRecording();
    else if (isRecording)
        mediaRecorder->stop();
}

void CameraMainWindow::finalizeRecording()
{
    if (!isRecording)
        return;

    isRecording = false;
    recordTimer->stop();
    healthTimer->stop();
    ui->record_timer_label->hide();
    sizeLabel->clear();
    diskLabel->clear();
    setWindowTitle("XCamScreen (Camera / Screen Recorder)");

    const qint64 secs = elapsed.elapsed() / 1000;

    // Close floating PiP and restore embedded mode
    if (pipFloatWindow) {
        pipSession.setVideoOutput(pipVideoWidget);
        updatePipOverlayGeometry();
        pipFloatWindow->close();
        delete pipFloatWindow;
        pipFloatWindow = nullptr;

        QSignalBlocker b(ui->pip_floating_checkBox);
        ui->pip_floating_checkBox->setChecked(false);
    }

    if (!ui->show_live_preview_checkBox->isChecked())
        captureSession.setVideoOutput(ui->video_widget);

    setUiRecordingState(false);

    if (windowHiddenForRec) {
        windowHiddenForRec = false;
        showNormal();
        raise();
        activateWindow();
    }

    const QString path = mediaRecorder->actualLocation().toLocalFile().isEmpty()
                             ? lastRecordingPath
                             : mediaRecorder->actualLocation().toLocalFile();
    lastRecordingPath = path;

    if (!recordingFailed) {
        const qint64 bytes = QFileInfo(path).size();
        toast(QString("Saved  ·  %1  ·  %2  -  click to show in folder")
                  .arg(clockText(secs), sizeText(bytes)),
              kGreen, path);
    }
    updateStatusText();
}

void CameraMainWindow::updateRecordTime()
{
    const qint64 ms   = elapsed.elapsed();
    const qint64 secs = ms / 1000;
    const bool   dot  = ((ms / 500) % 2) == 0;          // blinking REC dot

    ui->record_timer_label->setText(
        QString("<span style='color:%1'>●</span> %2")
            .arg(dot ? "#FF3B30" : "#5A1F1B", clockText(secs)));

    setWindowTitle(QString("● REC %1  -  XCamScreen").arg(clockText(secs)));
    if (trayIcon)
        trayIcon->setToolTip(QString("XCamScreen - recording %1").arg(clockText(secs)));
}

// Every 2 s: file size, free disk space and low-disk protection
void CameraMainWindow::onHealthTick()
{
    if (!isRecording)
        return;

    const QString path = mediaRecorder->actualLocation().toLocalFile();
    if (path.isEmpty())
        return;

    sizeLabel->setText("Size: " + sizeText(QFileInfo(path).size()) + "   ");

    const QStorageInfo si(QFileInfo(path).absolutePath());
    if (!si.isValid())
        return;

    const qint64 avail = si.bytesAvailable();
    diskLabel->setText("Free: " + sizeText(avail) + "   ");

    if (avail < kLowDiskStopBytes) {
        toast("Disk almost full - recording stopped to protect your file", kRed);
        stopRecording();
    } else if (avail < kLowDiskWarnBytes && !lowDiskWarned) {
        lowDiskWarned = true;
        toast("Low disk space: " + sizeText(avail) + " left", kAmber);
    }
}

// -------------------------------------------------------------
// UI state when recording
// -------------------------------------------------------------
void CameraMainWindow::setUiRecordingState(bool recording)
{
    ui->start_record_pushButton->setEnabled(!recording);
    ui->stop_record_pushButton->setEnabled(recording);

    ui->mode_comboBox->setEnabled(!recording);
    ui->resolution_comboBox->setEnabled(!recording);
    ui->bitrate_comboBox->setEnabled(!recording);
    ui->fps_comboBox->setEnabled(!recording);
    ui->record_audio_checkBox->setEnabled(!recording);
    ui->hardware_acceleration_checkBox->setEnabled(!recording);
    ui->show_live_preview_checkBox->setEnabled(!recording);

    ui->camera_comboBox->setEnabled(!recording);
    ui->mic_comboBox->setEnabled(!recording);
    ui->screen_comboBox->setEnabled(!recording);

    ui->start_record_pushButton->setText(recording ? "Recording..." : "Start Recording");

    actToggleRecord->setText(recording ? "Stop Recording" : "Start Recording");
    actionStart->setEnabled(!recording);
    actionStop->setEnabled(recording);

    if (trayIcon)
        trayIcon->setIcon(trayIconFor(recording));
    if (!recording && trayIcon)
        trayIcon->setToolTip("XCamScreen");

    if (recording)
        statusLabel->setText("Recording...   (F9 to stop)");
}
