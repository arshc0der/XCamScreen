// ======================= camera_mainwindow.cpp =======================
#include "camera_mainwindow.h"
#include "ui_camera_mainwindow.h"
#include "overlay_window.h"
#include "theme.h"
#include "audio_meter.h"
#include "system_check_dialog.h"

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
#include <QListWidget>
#include <QToolButton>
#include <QPushButton>
#include <QDockWidget>
#include <QStandardItemModel>
#include <QStandardItem>
#include <QRegularExpression>
#include <QtMath>
#include <cmath>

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
    { "QHD  -  1440p  ·  60 fps",                   QSize(2560, 1440), 60 },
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

    // ---------- OBS-style dock layout ----------
    // Bottom row: Scenes | Sources | Audio Mixer | Controls.  Right: Video/Output + PiP (tabbed).
    tabifyDockWidget(ui->dockQuality, ui->dockPip);
    ui->dockQuality->raise();
    ui->scenes_listWidget->setContextMenuPolicy(Qt::CustomContextMenu);
    ui->audio_mode_widget->hide();
    setDockNestingEnabled(true);
    resizeDocks({ui->dockScenes, ui->dockSources, ui->dockAudio, ui->dockControls},
                {170, 380, 230, 230}, Qt::Horizontal);
    resizeDocks({ui->dockQuality}, {290}, Qt::Horizontal);
    defaultDockState = saveState();

    exportProfile = ExportProfileUtil::load();

    // ---------- UI SETUP ----------

    // Mode selector: 0 = Camera, 1 = Screen, 2 = Cam + Screen (PiP)
    ui->mode_comboBox->clear();
    // (icons are set by applyIcons() so they follow the dark / light theme)
    ui->mode_comboBox->addItem("Camera",              0);
    ui->mode_comboBox->addItem("Screen (display)",    1);
    ui->mode_comboBox->addItem("Cam + Screen (PiP)",  2);
    ui->mode_comboBox->addItem("Window",              3);
    ui->mode_comboBox->addItem("Audio only",          4);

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
    // Frame rates the source cannot deliver are greyed out by updateFpsOptions()
    ui->fps_comboBox->addItem("15 fps", 15);
    ui->fps_comboBox->addItem("24 fps (Cinema)", 24);
    ui->fps_comboBox->addItem("25 fps (PAL)", 25);
    ui->fps_comboBox->addItem("30 fps", 30);
    ui->fps_comboBox->addItem("48 fps", 48);
    ui->fps_comboBox->addItem("50 fps", 50);
    ui->fps_comboBox->addItem("60 fps (Smooth)", 60);
    ui->fps_comboBox->addItem("75 fps", 75);
    ui->fps_comboBox->addItem("90 fps", 90);
    ui->fps_comboBox->addItem("120 fps", 120);
    ui->fps_comboBox->addItem("144 fps (High refresh)", 144);

    // Defaults (overridden by saved settings below)
    selectSize(ui->resolution_comboBox, QSize(1920, 1080));
    ui->bitrate_comboBox->setCurrentIndex(0);       // Auto
    selectInt(ui->fps_comboBox, 30);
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
    ui->pip_position_comboBox->addItem("Bottom Right");
    ui->pip_position_comboBox->addItem("Bottom Left");
    ui->pip_position_comboBox->addItem("Top Right");
    ui->pip_position_comboBox->addItem("Top Left");
    ui->pip_position_comboBox->setCurrentIndex(0);

    ui->pip_size_slider->setMinimum(15);   // % of video size
    ui->pip_size_slider->setMaximum(50);
    ui->pip_size_slider->setValue(25);

    ui->pip_show_checkBox->setChecked(true);

    ui->pip_shape_comboBox->clear();
    ui->pip_shape_comboBox->addItem("Square");
    ui->pip_shape_comboBox->addItem("Circle");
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
    loadScenes();
    applyIcons();
    updateExportSummary();
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, &CameraMainWindow::applyIcons);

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

    connect(ui->window_comboBox, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &CameraMainWindow::onWindowSelectionChanged);

    // OBS-style panels
    connect(ui->settingsButton,    &QPushButton::clicked, this, [this]{ openSettings(SettingsDialog::General); });
    connect(ui->exportButton,      &QPushButton::clicked, this, [this]{ openSettings(SettingsDialog::Export); });
    connect(ui->systemCheckButton, &QPushButton::clicked, this, &CameraMainWindow::openSystemCheck);
    connect(ui->openFolderButton,  &QPushButton::clicked, this, &CameraMainWindow::openOutputFolder);
    connect(ui->exitButton,        &QPushButton::clicked, this, &CameraMainWindow::quitApplication);
    connect(ui->micMuteButton,     &QToolButton::clicked, this, &CameraMainWindow::toggleMicMute);
    connect(ui->sceneAddButton,    &QToolButton::clicked, this, &CameraMainWindow::addScene);
    connect(ui->sceneRemoveButton, &QToolButton::clicked, this, &CameraMainWindow::removeScene);
    connect(ui->scenes_listWidget, &QListWidget::itemClicked,        this, &CameraMainWindow::onSceneClicked);
    connect(ui->scenes_listWidget, &QListWidget::itemChanged,        this, &CameraMainWindow::onSceneRenamed);
    connect(ui->scenes_listWidget, &QWidget::customContextMenuRequested, this, &CameraMainWindow::showSceneMenu);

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
    resize(1280, 820);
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
    filePrefix         = s.value("output/prefix").toString();
    micMuted           = s.value("audio/muted", false).toBool();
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
    micLabel->setText(QString("%1%").arg(micVolume));
    ui->audio_meter->setMuted(micMuted);

    if (s.contains("window/geometry"))
        restoreGeometry(s.value("window/geometry").toByteArray());
    if (s.contains("window/dockState"))
        restoreState(s.value("window/dockState").toByteArray());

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
    s.setValue("output/prefix",     filePrefix);
    s.setValue("audio/muted",       micMuted);
    s.setValue("window/dockState",  saveState());
    saveScenes();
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
    QAction *settingsAct = makeAction(file, "Settings…", QKeySequence("Ctrl+,"));
    connect(settingsAct, &QAction::triggered, this, [this]{ openSettings(SettingsDialog::General); });
    QAction *exportAct = makeAction(file, "Output / Export Settings…");
    connect(exportAct, &QAction::triggered, this, [this]{ openSettings(SettingsDialog::Export); });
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

    view->addSeparator();

    // Theme (dark = black, OBS style / light = white)
    QMenu *themeMenu = view->addMenu("Theme");
    themeGroup = new QActionGroup(this);
    QAction *darkAct  = makeAction(themeMenu, "Dark  (black)",  QKeySequence(), true);
    QAction *lightAct = makeAction(themeMenu, "Light  (white)", QKeySequence(), true);
    themeGroup->addAction(darkAct);
    themeGroup->addAction(lightAct);
    darkAct->setChecked(ThemeManager::instance().isDark());
    lightAct->setChecked(!ThemeManager::instance().isDark());
    connect(darkAct,  &QAction::triggered, this, []{ ThemeManager::instance().setMode(ThemeManager::Mode::Dark); });
    connect(lightAct, &QAction::triggered, this, []{ ThemeManager::instance().setMode(ThemeManager::Mode::Light); });

    // Panels (each dock can be shown / hidden / dragged / floated like in OBS)
    QMenu *panels = view->addMenu("Panels");
    panels->addAction(ui->dockScenes->toggleViewAction());
    panels->addAction(ui->dockSources->toggleViewAction());
    panels->addAction(ui->dockAudio->toggleViewAction());
    panels->addAction(ui->dockControls->toggleViewAction());
    panels->addAction(ui->dockQuality->toggleViewAction());
    panels->addAction(ui->dockPip->toggleViewAction());
    QAction *resetAct = makeAction(view, "Reset Layout");
    connect(resetAct, &QAction::triggered, this, &CameraMainWindow::resetLayout);

    QAction *refreshWin = makeAction(view, "Refresh Window List", QKeySequence(Qt::Key_F5));
    connect(refreshWin, &QAction::triggered, this, [this]{
        refreshWindows();
        if (!isRecording && !countdownActive && ui->mode_comboBox->currentData().toInt() == 3)
            setupWindowMode();
    });

    // ---- Tools ----
    QMenu *tools = mb->addMenu("&Tools");
    QAction *sysCheck = makeAction(tools, "System Check (FPS && encoders)…", QKeySequence("Ctrl+Shift+S"));
    connect(sysCheck, &QAction::triggered, this, &CameraMainWindow::openSystemCheck);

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
        "F5\t\tRefresh window list\n"
        "Ctrl+,\t\tSettings\n"
        "Ctrl+Shift+S\tSystem check\n"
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
    sb->addPermanentWidget(sizeLabel);
    sb->addPermanentWidget(diskLabel);

    // The microphone fader / meter live in the "Audio Mixer" dock
    micSlider = ui->micVolumeSlider;
    micLabel  = ui->micPercentLabel;
    micSlider->setRange(0, 100);
    micSlider->setValue(micVolume);
    micSlider->setToolTip("Microphone volume");
    micLabel->setText(QString("%1%").arg(micVolume));

    levelMonitor = new AudioLevelMonitor(this);
    connect(levelMonitor, &AudioLevelMonitor::levelChanged, this, [this](float lv){
        // show the level *after* the fader, like a mixer
        const float gainDb = micVolume > 0 ? 20.0f * std::log10(micVolume / 100.0f) : -60.0f;
        ui->audio_meter->setLevel(micMuted ? 0.0f : qBound(0.0f, lv + gainDb / 60.0f, 1.0f));
    });

    connect(micSlider, &QSlider::valueChanged, this, [this](int v){
        micVolume = v;
        micLabel->setText(QString("%1%").arg(v));
        if (audioInput)
            audioInput->setVolume(v / 100.0f);
    });
}

void CameraMainWindow::toggleMicMute()
{
    micMuted = !micMuted;
    if (audioInput)
        audioInput->setMuted(micMuted);
    ui->audio_meter->setMuted(micMuted);
    applyIcons();
    toast(micMuted ? "Microphone muted" : "Microphone live", micMuted ? kAmber : kGreen);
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
        const QString primaryTag = (s == QGuiApplication::primaryScreen()) ? QString("  ·  primary") : QString();
        ui->screen_comboBox->addItem(
            QString("Display %1  ·  %2×%3  ·  %4 Hz%5")
                .arg(i + 1)
                .arg(qRound(s->size().width()  * s->devicePixelRatio()))
                .arg(qRound(s->size().height() * s->devicePixelRatio()))
                .arg(qRound(s->refreshRate()))
                .arg(primaryTag));
    }
    if (screenList.isEmpty())
        ui->screen_comboBox->addItem("No screen found");

    refreshWindows();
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

    const int mode = ui->mode_comboBox->itemData(idx).toInt();   // 0 cam, 1 screen, 2 cam+screen, 3 window, 4 audio
    const bool camScreenMode = (mode == 2);

    // Grey out frame rates this source cannot deliver (before the pipeline is built)
    updateFpsOptions();

    // Smooth dip-from-black transition when the user switches modes
    if (initialized)
        flashOverlay->flash(QColor(10, 14, 18), 0.92, 480, 0.0);

    // Restore the user's PiP choice *before* building the pipeline
    {
        QSignalBlocker b(ui->pip_show_checkBox);
        ui->pip_show_checkBox->setChecked(camScreenMode ? pipWanted : false);
    }

    // Audio-only mode shows a placeholder instead of the video preview
    ui->video_widget->setVisible(mode != 4);
    ui->audio_mode_widget->setVisible(mode == 4);

    switch (mode) {
    case 0:  setupCameraMode();    break;
    case 1:  setupScreenMode();    break;
    case 2:  setupCamScreenMode(); break;
    case 3:  refreshWindows(); setupWindowMode(); break;
    case 4:  setupAudioMode();     break;
    default: setupCameraMode();    break;
    }
    updateSourceEnabling();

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

    updateFpsOptions();

    const int mode = ui->mode_comboBox->currentData().toInt();
    if      (mode == 0) setupCameraMode();
    else if (mode == 2) setupCamScreenMode();
}

void CameraMainWindow::onMicSelectionChanged(int)
{
    if (!isRecording && !countdownActive)
        setupAudioFromSelection();
}

void CameraMainWindow::onWindowSelectionChanged(int)
{
    if (isRecording || countdownActive) return;
    if (ui->mode_comboBox->currentData().toInt() == 3)
        setupWindowMode();
}

void CameraMainWindow::onScreenSelectionChanged(int)
{
    if (isRecording || countdownActive) return;

    updateFpsOptions();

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

    updateFpsOptions();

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

    if (mode == 3)
        return QSize(1920, 1080);                       // window size is not known in advance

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
    if (levelMonitor)
        levelMonitor->stop();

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
    audioInput->setMuted(micMuted);
    captureSession.setAudioInput(audioInput);

    // The mixer meter only listens while audio recording is switched on
    if (levelMonitor)
        levelMonitor->start(audioDevices.at(idx));
}

// -------------------------------------------------------------
// Camera / Screen setup
// -------------------------------------------------------------
void CameraMainWindow::setupCameraMode()
{
    releaseWindowCapture();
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
    releaseWindowCapture();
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
    releaseWindowCapture();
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
    const bool audioMode = ui->mode_comboBox->currentData().toInt() == 4;
    return camera || screenCapture || windowCapture || (audioMode && audioInput);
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
        toast("Nothing available to record - check the selected source", kRed);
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

    // ---- Export format (container + codecs come from Settings -> Output / Export) ----
    const bool audioOnly = (mode == 4);
    const ExportProfile &ep = exportProfile;

    QMediaFormat fmt;
    QString ext;
    if (audioOnly) {
        fmt.setFileFormat(ep.audioContainer);
        fmt.setAudioCodec(ep.audioCodec);
        ext = ExportProfileUtil::extension(ep.audioContainer);
    } else {
        fmt.setFileFormat(ep.videoContainer);
        fmt.setVideoCodec(ep.videoCodec);
        if (ui->record_audio_checkBox->isChecked() && audioInput)
            fmt.setAudioCodec(ep.videoAudioCodec);
        ext = ExportProfileUtil::extension(ep.videoContainer);
    }

    if (!fmt.isSupported(QMediaFormat::Encode)) {
        // Safe fallback so a bad setting never blocks a recording
        fmt = QMediaFormat();
        if (audioOnly) {
            fmt.setFileFormat(QMediaFormat::Mpeg4Audio);
            fmt.setAudioCodec(QMediaFormat::AudioCodec::AAC);
            ext = "m4a";
        } else {
            fmt.setFileFormat(QMediaFormat::MPEG4);
            fmt.setVideoCodec(QMediaFormat::VideoCodec::H264);
            if (ui->record_audio_checkBox->isChecked() && audioInput)
                fmt.setAudioCodec(QMediaFormat::AudioCodec::AAC);
            ext = "mp4";
        }
        toast("Chosen export format is not available here - using the default", kAmber);
    }

    mediaRecorder->setMediaFormat(fmt);

    if (!audioOnly) {
        mediaRecorder->setEncodingMode(ep.encodingMode);
        if (ep.encodingMode == QMediaRecorder::ConstantQualityEncoding)
            mediaRecorder->setQuality(ep.quality);
        else
            mediaRecorder->setVideoBitRate(bitrate);
        if (res.isValid())
            mediaRecorder->setVideoResolution(evenSize(res));
        mediaRecorder->setVideoFrameRate(fps);
    }

    // ---- Audio settings (sample rate / channels from Settings; lossy codecs use the bitrate) ----
    mediaRecorder->setAudioSampleRate(ep.audioSampleRate);
    mediaRecorder->setAudioChannelCount(ep.audioChannels);
    const auto usedAudioCodec = audioOnly ? ep.audioCodec : ep.videoAudioCodec;
    if (audioOnly) {
        if (ExportProfileUtil::isLossless(usedAudioCodec)) {
            mediaRecorder->setEncodingMode(QMediaRecorder::ConstantQualityEncoding);
            mediaRecorder->setQuality(QMediaRecorder::VeryHighQuality);
        } else {
            mediaRecorder->setEncodingMode(QMediaRecorder::AverageBitRateEncoding);
            mediaRecorder->setAudioBitRate(audioKbps * 1000);
        }
    } else if (!ExportProfileUtil::isLossless(usedAudioCodec)) {
        mediaRecorder->setAudioBitRate(audioKbps * 1000);
    }

    static const char *kAutoPrefix[] = { "camera", "screen", "camscreen", "window", "audio" };
    QString prefix = QString::fromLatin1(kAutoPrefix[qBound(0, mode, 4)]);
    if (!filePrefix.trimmed().isEmpty()) {
        prefix = filePrefix.trimmed();
        prefix.replace(QRegularExpression("[\\\\/:*?\"<>|]"), "_");     // keep it a valid file name
    }
    const QString file = buildOutputFileName(prefix, ext);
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

    if (!ui->show_live_preview_checkBox->isChecked() && mode != 4)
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
    if (hideWhileRecording && (mode == 1 || mode == 2 || mode == 3) && QSystemTrayIcon::isSystemTrayAvailable()) {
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

    if (!ui->show_live_preview_checkBox->isChecked() && ui->mode_comboBox->currentData().toInt() != 4)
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

    updateSourceEnabling();                 // per-mode enabling of all source / quality controls
    ui->scenes_listWidget->setEnabled(!recording);
    ui->sceneAddButton->setEnabled(!recording);
    ui->sceneRemoveButton->setEnabled(!recording);
    ui->settingsButton->setEnabled(!recording);
    ui->exportButton->setEnabled(!recording);
    ui->systemCheckButton->setEnabled(!recording);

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

// =============================================================
// OBS-style additions
// =============================================================

// -------------------------------------------------------------
// Window capture / audio-only sources
// -------------------------------------------------------------
void CameraMainWindow::releaseWindowCapture()
{
    if (windowCapture) {
        windowCapture->stop();
        captureSession.setWindowCapture(nullptr);
        delete windowCapture;
        windowCapture = nullptr;
    }
}

void CameraMainWindow::releaseAllVideoSources()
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
    releaseWindowCapture();
}

void CameraMainWindow::refreshWindows()
{
    const QString prev = ui->window_comboBox->currentText();
    windowList.clear();

    QSignalBlocker block(ui->window_comboBox);
    ui->window_comboBox->clear();

    const QList<QCapturableWindow> all = QWindowCapture::capturableWindows();
    for (const QCapturableWindow &w : all) {
        const QString d = w.description().trimmed();
        if (d.isEmpty() || d.startsWith("XCamScreen"))
            continue;
        windowList.append(w);
        ui->window_comboBox->addItem(d);
    }
    if (windowList.isEmpty())
        ui->window_comboBox->addItem("No windows found");

    const int i = ui->window_comboBox->findText(prev);
    if (i >= 0)
        ui->window_comboBox->setCurrentIndex(i);
}

void CameraMainWindow::setupWindowMode()
{
    releaseAllVideoSources();

    const int idx = ui->window_comboBox->currentIndex();
    if (idx < 0 || idx >= windowList.size()) {
        ui->capture_photo_pushButton->setEnabled(false);
        if (statusLabel)
            statusLabel->setText("No window to capture - open the window you want and press F5");
        return;
    }

    windowCapture = new QWindowCapture(this);
    windowCapture->setWindow(windowList.at(idx));
    connect(windowCapture, &QWindowCapture::errorOccurred, this,
            [this](QWindowCapture::Error, const QString &msg){
                toast("Window capture: " + msg, kRed);
            });

    captureSession.setWindowCapture(windowCapture);
    captureSession.setVideoOutput(ui->video_widget);

    setupAudioFromSelection();

    windowCapture->start();
    ui->capture_photo_pushButton->setEnabled(false);
}

void CameraMainWindow::setupAudioMode()
{
    releaseAllVideoSources();
    captureSession.setVideoOutput(nullptr);

    {
        QSignalBlocker b(ui->record_audio_checkBox);
        ui->record_audio_checkBox->setChecked(true);      // audio-only needs the microphone
    }
    setupAudioFromSelection();
    ui->capture_photo_pushButton->setEnabled(false);

    ui->audio_mode_hint->setText(QString("Format: %1  (change it in Output / Export settings)")
                                     .arg(ExportProfileUtil::audioSummary(exportProfile)));
    if (!audioInput && statusLabel)
        statusLabel->setText("No microphone found");
}

// -------------------------------------------------------------
// Per-mode enabling + frame-rate capability
// -------------------------------------------------------------
void CameraMainWindow::updateSourceEnabling()
{
    const int  mode = ui->mode_comboBox->currentData().toInt();
    const bool idle = !(isRecording || countdownActive);
    const bool av   = (mode != 4);

    ui->mode_comboBox->setEnabled(idle);
    ui->camera_comboBox->setEnabled(idle && (mode == 0 || mode == 2));
    ui->screen_comboBox->setEnabled(idle && (mode == 1 || mode == 2));
    ui->window_comboBox->setEnabled(idle && mode == 3);
    ui->mic_comboBox->setEnabled(idle);

    ui->record_audio_checkBox->setEnabled(idle && av);
    ui->resolution_comboBox->setEnabled(idle && av);
    ui->fps_comboBox->setEnabled(idle && av);
    ui->bitrate_comboBox->setEnabled(idle && av);
    ui->hardware_acceleration_checkBox->setEnabled(idle);
    ui->show_live_preview_checkBox->setEnabled(idle && av);
}

void CameraMainWindow::updateFpsOptions()
{
    auto *model = qobject_cast<QStandardItemModel *>(ui->fps_comboBox->model());
    if (!model)
        return;

    const int mode = ui->mode_comboBox->currentData().toInt();
    double maxFps = 144.0;
    QString limitedBy = "source";

    if (mode == 0) {
        const int ci = ui->camera_comboBox->currentIndex();
        if (ci >= 0 && ci < cameraDevices.size()) {
            const QSize want = ui->resolution_comboBox->currentData().toSize();
            double exact = 0.0, any = 0.0;
            const auto formats = cameraDevices.at(ci).videoFormats();
            for (const QCameraFormat &f : formats) {
                any = qMax(any, double(f.maxFrameRate()));
                if (want.isValid() && f.resolution() == want)
                    exact = qMax(exact, double(f.maxFrameRate()));
            }
            maxFps = exact > 0.0 ? exact : any;
            if (maxFps <= 0.0)
                maxFps = 30.0;
            limitedBy = "camera";
        }
    } else if (mode == 1 || mode == 2) {
        const int si = ui->screen_comboBox->currentIndex();
        maxFps = (si >= 0 && si < screenList.size()) ? screenList.at(si)->refreshRate() : 60.0;
        limitedBy = "display";
    } else if (mode == 3) {
        maxFps = 0.0;
        for (QScreen *s : screenList)
            maxFps = qMax(maxFps, double(s->refreshRate()));
        if (maxFps <= 0.0)
            maxFps = 60.0;
        limitedBy = "display";
    }
    maxFps = qMax(maxFps, 24.0);

    int highestOk = -1;
    for (int i = 0; i < model->rowCount(); ++i) {
        QStandardItem *it = model->item(i);
        if (!it)
            continue;
        const bool ok = ui->fps_comboBox->itemData(i).toInt() <= maxFps + 1.0;
        it->setEnabled(ok);
        it->setToolTip(ok ? QString() : QString("Not supported by this %1 (max about %2 fps)")
                                            .arg(limitedBy).arg(qRound(maxFps)));
        if (ok)
            highestOk = i;
    }

    const int cur = ui->fps_comboBox->currentIndex();
    QStandardItem *curItem = model->item(cur);
    if (curItem && !curItem->isEnabled() && highestOk >= 0) {
        QSignalBlocker b(ui->fps_comboBox);
        ui->fps_comboBox->setCurrentIndex(highestOk);
    }
}

void CameraMainWindow::updateExportSummary()
{
    ui->export_summary_label->setText(ExportProfileUtil::summary(exportProfile));
    ui->export_summary_label->setToolTip("Audio-only: " + ExportProfileUtil::audioSummary(exportProfile));
}

// -------------------------------------------------------------
// Settings / System check
// -------------------------------------------------------------
GeneralPrefs CameraMainWindow::currentGeneral() const
{
    GeneralPrefs g;
    g.outputDir  = customOutputDir;
    g.filePrefix = filePrefix;
    g.countdown  = countdownSeconds;
    g.hideWindow = hideWhileRecording;
    g.audioKbps  = audioKbps;
    g.darkTheme  = ThemeManager::instance().isDark();
    return g;
}

void CameraMainWindow::openSettings(int tab)
{
    if (isRecording || countdownActive) {
        toast("Stop recording to change settings", kAmber);
        return;
    }

    SettingsDialog dlg(currentGeneral(), exportProfile, this, SettingsDialog::Tab(tab));
    if (dlg.exec() != QDialog::Accepted)
        return;

    const GeneralPrefs n = dlg.general();
    customOutputDir    = n.outputDir;
    filePrefix         = n.filePrefix;
    countdownSeconds   = n.countdown;
    hideWhileRecording = n.hideWindow;
    audioKbps          = n.audioKbps;

    for (QAction *a : countdownGroup->actions())
        a->setChecked(a->data().toInt() == countdownSeconds);
    for (QAction *a : audioGroup->actions())
        a->setChecked(a->data().toInt() == audioKbps);
    actHideWindow->setChecked(hideWhileRecording);

    exportProfile = dlg.profile();
    ExportProfileUtil::save(exportProfile);
    updateExportSummary();
    if (ui->mode_comboBox->currentData().toInt() == 4)
        ui->audio_mode_hint->setText(QString("Format: %1  (change it in Output / Export settings)")
                                         .arg(ExportProfileUtil::audioSummary(exportProfile)));

    ThemeManager::instance().setMode(n.darkTheme ? ThemeManager::Mode::Dark : ThemeManager::Mode::Light);
    for (QAction *a : themeGroup->actions())
        a->setChecked((a->text().startsWith("Dark")) == n.darkTheme);

    saveSettings();
    toast("Settings saved  ·  " + ExportProfileUtil::summary(exportProfile), kGreen);
}

void CameraMainWindow::openSystemCheck()
{
    if (isRecording || countdownActive) {
        toast("Stop recording before running the system check", kAmber);
        return;
    }
    SystemCheckDialog dlg(ui->screen_comboBox->currentIndex(), this);
    connect(&dlg, &SystemCheckDialog::applyRecommended, this, &CameraMainWindow::applyRecommendedSettings);
    dlg.exec();
}

void CameraMainWindow::applyRecommendedSettings(QSize resolution, int fps)
{
    if (isRecording || countdownActive)
        return;

    {
        QSignalBlocker b1(ui->resolution_comboBox);
        QSignalBlocker b2(ui->fps_comboBox);
        QSignalBlocker b3(ui->bitrate_comboBox);

        // largest listed resolution that does not exceed the recommendation
        int best = -1;
        qint64 bestArea = -1;
        const qint64 want = qint64(resolution.width()) * resolution.height();
        for (int i = 0; i < ui->resolution_comboBox->count(); ++i) {
            const QSize sz = ui->resolution_comboBox->itemData(i).toSize();
            if (!sz.isValid())
                continue;
            const qint64 a = qint64(sz.width()) * sz.height();
            if (a <= want && a > bestArea) { best = i; bestArea = a; }
        }
        if (best >= 0)
            ui->resolution_comboBox->setCurrentIndex(best);
        selectInt(ui->fps_comboBox, fps);
        ui->bitrate_comboBox->setCurrentIndex(0);          // Auto
    }

    updateFpsOptions();                                    // may lower fps if the source cannot do it
    onQualityChanged();                                    // re-selects the camera format for camera mode
    toast(QString("Applied: %1 @ %2 fps")
              .arg(ui->resolution_comboBox->currentText())
              .arg(ui->fps_comboBox->currentData().toInt()), kGreen);
}

void CameraMainWindow::resetLayout()
{
    restoreState(defaultDockState);
    for (QDockWidget *d : { ui->dockScenes, ui->dockSources, ui->dockAudio,
                            ui->dockControls, ui->dockQuality, ui->dockPip })
        d->show();
    ui->dockQuality->raise();
}

// -------------------------------------------------------------
// Theme-aware SVG icons
// -------------------------------------------------------------
void CameraMainWindow::applyIcons()
{
    auto I = [](const char *n) { return ThemeManager::icon(QString::fromLatin1(n)); };
    const QSize small(18, 18);

    // Source modes
    const char *modeIcons[] = { "camera", "screen", "camscreen", "window", "audio" };
    for (int i = 0; i < ui->mode_comboBox->count() && i < 5; ++i)
        ui->mode_comboBox->setItemIcon(i, I(modeIcons[i]));

    // PiP choices
    const char *posIcons[] = { "bottom_right", "bottom_left", "top_right", "top_left" };
    for (int i = 0; i < ui->pip_position_comboBox->count() && i < 4; ++i)
        ui->pip_position_comboBox->setItemIcon(i, I(posIcons[i]));
    ui->pip_shape_comboBox->setItemIcon(0, I("square"));
    ui->pip_shape_comboBox->setItemIcon(1, I("circle"));

    // Buttons
    auto setBtn = [&](QAbstractButton *b, const char *n) {
        b->setIcon(I(n));
        b->setIconSize(small);
    };
    setBtn(ui->start_record_pushButton, "start");
    setBtn(ui->stop_record_pushButton,  "stop");
    setBtn(ui->capture_photo_pushButton,"camera1");
    setBtn(ui->settingsButton,          "settings");
    setBtn(ui->systemCheckButton,       "system");
    setBtn(ui->openFolderButton,        "folder");
    setBtn(ui->exitButton,              "exit");
    setBtn(ui->exportButton,            "export");
    setBtn(ui->sceneAddButton,          "plus");
    setBtn(ui->sceneRemoveButton,       "minus");
    setBtn(ui->micMuteButton,           micMuted ? "mute" : "mic");

    // Check boxes
    setBtn(ui->hardware_acceleration_checkBox, "hardware");
    setBtn(ui->show_live_preview_checkBox,     "preview");
    setBtn(ui->pip_floating_checkBox,          "floating_window");
    setBtn(ui->record_audio_checkBox,          "mic");

    // Icon labels
    auto setLbl = [&](QLabel *l, const char *n, int px = 20) {
        l->setPixmap(I(n).pixmap(px, px));
        l->setScaledContents(false);
    };
    setLbl(ui->src_mode_icon,   "scene");
    setLbl(ui->src_cam_icon,    "camera");
    setLbl(ui->src_screen_icon, "screen1");
    setLbl(ui->src_window_icon, "window");
    setLbl(ui->src_mic_icon,    "mic");
    setLbl(ui->mix_mic_icon,    "mic");
    setLbl(ui->audio_mode_icon, "audio", 72);

    // Scene list
    for (int i = 0; i < ui->scenes_listWidget->count(); ++i)
        ui->scenes_listWidget->item(i)->setIcon(I("scene"));

    ui->scenes_listWidget->setIconSize(small);
    ui->sceneAddButton->setToolTip("Add a scene from the current settings");
    ui->sceneRemoveButton->setToolTip("Remove the selected scene");
    ui->micMuteButton->setToolTip(micMuted ? "Unmute microphone" : "Mute microphone");
}

// -------------------------------------------------------------
// Scenes  (a scene = saved source + quality + PiP setup you can switch to in one click)
// -------------------------------------------------------------
CameraMainWindow::Scene CameraMainWindow::captureScene(const QString &name) const
{
    Scene s;
    s.name    = name;
    s.mode    = ui->mode_comboBox->currentData().toInt();
    s.camera  = ui->camera_comboBox->currentText();
    s.mic     = ui->mic_comboBox->currentText();
    s.window  = ui->window_comboBox->currentText();
    s.screen  = ui->screen_comboBox->currentIndex();
    s.res     = ui->resolution_comboBox->currentData().toSize();
    s.fps     = ui->fps_comboBox->currentData().toInt();
    s.bitrate = ui->bitrate_comboBox->currentData().toInt();
    s.pipPos  = ui->pip_position_comboBox->currentIndex();
    s.pipSize = ui->pip_size_slider->value();
    s.pipShape= ui->pip_shape_comboBox->currentIndex();
    s.pipShow = pipWanted;
    return s;
}

void CameraMainWindow::loadScenes()
{
    QSettings s;
    scenes.clear();
    const int n = s.beginReadArray("scenes");
    for (int i = 0; i < n; ++i) {
        s.setArrayIndex(i);
        Scene sc;
        sc.name    = s.value("name").toString();
        sc.mode    = s.value("mode", 0).toInt();
        sc.camera  = s.value("camera").toString();
        sc.mic     = s.value("mic").toString();
        sc.window  = s.value("window").toString();
        sc.screen  = s.value("screen", 0).toInt();
        sc.res     = s.value("res", QSize(1920, 1080)).toSize();
        sc.fps     = s.value("fps", 30).toInt();
        sc.bitrate = s.value("bitrate", 0).toInt();
        sc.pipPos  = s.value("pipPos", 0).toInt();
        sc.pipSize = s.value("pipSize", 25).toInt();
        sc.pipShape= s.value("pipShape", 0).toInt();
        sc.pipShow = s.value("pipShow", true).toBool();
        if (!sc.name.isEmpty())
            scenes.append(sc);
    }
    s.endArray();

    if (scenes.isEmpty()) {
        const struct { const char *name; int mode; } defs[] = {
            { "Camera", 0 }, { "Screen", 1 }, { "Camera + Screen", 2 },
            { "Window", 3 }, { "Audio only", 4 },
        };
        for (const auto &d : defs) {
            Scene sc;
            sc.name = d.name;
            sc.mode = d.mode;
            scenes.append(sc);
        }
    }
    activeScene = qBound(0, QSettings().value("scenes/active", 0).toInt(), int(scenes.size()) - 1);
    populateScenesList();
}

void CameraMainWindow::saveScenes() const
{
    QSettings s;
    s.remove("scenes");
    s.beginWriteArray("scenes", scenes.size());
    for (int i = 0; i < scenes.size(); ++i) {
        s.setArrayIndex(i);
        const Scene &sc = scenes.at(i);
        s.setValue("name", sc.name);
        s.setValue("mode", sc.mode);
        s.setValue("camera", sc.camera);
        s.setValue("mic", sc.mic);
        s.setValue("window", sc.window);
        s.setValue("screen", sc.screen);
        s.setValue("res", sc.res);
        s.setValue("fps", sc.fps);
        s.setValue("bitrate", sc.bitrate);
        s.setValue("pipPos", sc.pipPos);
        s.setValue("pipSize", sc.pipSize);
        s.setValue("pipShape", sc.pipShape);
        s.setValue("pipShow", sc.pipShow);
    }
    s.endArray();
    s.setValue("scenes/active", activeScene);
}

void CameraMainWindow::populateScenesList()
{
    QSignalBlocker b(ui->scenes_listWidget);
    ui->scenes_listWidget->clear();
    for (const Scene &sc : scenes) {
        auto *it = new QListWidgetItem(ThemeManager::icon("scene"), sc.name);
        it->setFlags(it->flags() | Qt::ItemIsEditable);
        ui->scenes_listWidget->addItem(it);
    }
    if (activeScene >= 0 && activeScene < ui->scenes_listWidget->count())
        ui->scenes_listWidget->setCurrentRow(activeScene);
}

void CameraMainWindow::applyScene(int row)
{
    if (row < 0 || row >= scenes.size())
        return;
    if (isRecording || countdownActive) {
        toast("Stop recording before switching scenes", kAmber);
        QSignalBlocker b(ui->scenes_listWidget);
        ui->scenes_listWidget->setCurrentRow(activeScene);
        return;
    }

    const Scene sc = scenes.at(row);
    activeScene = row;

    {
        QSignalBlocker b1(ui->mode_comboBox);
        QSignalBlocker b2(ui->camera_comboBox);
        QSignalBlocker b3(ui->screen_comboBox);
        QSignalBlocker b4(ui->window_comboBox);
        QSignalBlocker b5(ui->mic_comboBox);
        QSignalBlocker b6(ui->resolution_comboBox);
        QSignalBlocker b7(ui->fps_comboBox);
        QSignalBlocker b8(ui->bitrate_comboBox);
        QSignalBlocker b9(ui->pip_position_comboBox);
        QSignalBlocker b10(ui->pip_size_slider);
        QSignalBlocker b11(ui->pip_shape_comboBox);

        ui->mode_comboBox->setCurrentIndex(qBound(0, sc.mode, ui->mode_comboBox->count() - 1));

        int i = ui->camera_comboBox->findText(sc.camera);
        if (i >= 0) ui->camera_comboBox->setCurrentIndex(i);
        i = ui->mic_comboBox->findText(sc.mic);
        if (i >= 0) ui->mic_comboBox->setCurrentIndex(i);
        i = ui->window_comboBox->findText(sc.window);
        if (i >= 0) ui->window_comboBox->setCurrentIndex(i);
        if (sc.screen >= 0 && sc.screen < ui->screen_comboBox->count())
            ui->screen_comboBox->setCurrentIndex(sc.screen);

        selectSize(ui->resolution_comboBox, sc.res);
        selectInt(ui->bitrate_comboBox, sc.bitrate);
        selectInt(ui->fps_comboBox, sc.fps);

        ui->pip_position_comboBox->setCurrentIndex(qBound(0, sc.pipPos, ui->pip_position_comboBox->count() - 1));
        ui->pip_size_slider->setValue(sc.pipSize);
        ui->pip_shape_comboBox->setCurrentIndex(qBound(0, sc.pipShape, ui->pip_shape_comboBox->count() - 1));
    }
    pipWanted = sc.pipShow;

    onModeChanged(ui->mode_comboBox->currentIndex());     // rebuilds the pipeline for this scene
    updateStatusText();
    toast("Scene: " + sc.name, kBlue);
}

void CameraMainWindow::onSceneClicked(QListWidgetItem *item)
{
    if (item)
        applyScene(ui->scenes_listWidget->row(item));
}

void CameraMainWindow::onSceneRenamed(QListWidgetItem *item)
{
    if (!item)
        return;
    const int row = ui->scenes_listWidget->row(item);
    if (row < 0 || row >= scenes.size())
        return;
    const QString name = item->text().trimmed();
    if (name.isEmpty()) {
        QSignalBlocker b(ui->scenes_listWidget);
        item->setText(scenes.at(row).name);              // empty names are not allowed
        return;
    }
    scenes[row].name = name;
}

void CameraMainWindow::addScene()
{
    if (isRecording || countdownActive)
        return;
    scenes.append(captureScene(QString("Scene %1").arg(scenes.size() + 1)));
    activeScene = scenes.size() - 1;
    populateScenesList();
    toast("Scene added from the current settings  (double-click to rename)", kGreen);
}

void CameraMainWindow::removeScene()
{
    if (isRecording || countdownActive)
        return;
    const int row = ui->scenes_listWidget->currentRow();
    if (row < 0 || row >= scenes.size())
        return;
    if (scenes.size() <= 1) {
        toast("Keep at least one scene", kAmber);
        return;
    }
    scenes.removeAt(row);
    activeScene = qBound(0, row - 1, int(scenes.size()) - 1);
    populateScenesList();
}

void CameraMainWindow::showSceneMenu(const QPoint &pos)
{
    QListWidgetItem *item = ui->scenes_listWidget->itemAt(pos);
    if (!item)
        return;
    const int row = ui->scenes_listWidget->row(item);

    QMenu menu(this);
    QAction *update = menu.addAction("Update from current settings");
    QAction *rename = menu.addAction("Rename");
    QAction *remove = menu.addAction("Delete");
    QAction *chosen = menu.exec(ui->scenes_listWidget->viewport()->mapToGlobal(pos));

    if (chosen == update) {
        if (isRecording || countdownActive)
            return;
        scenes[row] = captureScene(scenes.at(row).name);
        toast("Scene updated: " + scenes.at(row).name, kGreen);
    } else if (chosen == rename) {
        ui->scenes_listWidget->editItem(item);
    } else if (chosen == remove) {
        ui->scenes_listWidget->setCurrentRow(row);
        removeScene();
    }
}
