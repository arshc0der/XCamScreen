// ======================= settings_dialog.cpp =======================
#include "settings_dialog.h"
#include "theme.h"
#include "dshow_camera.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeySequenceEdit>
#include <QMessageBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>

template <typename T>
T SettingsDialog::dataAs(const QComboBox *box)
{
    return static_cast<T>(box->currentData().toInt());
}

SettingsDialog::SettingsDialog(const GeneralPrefs &general, const ExportProfile &profile,
                               QWidget *parent, Tab initialTab)
    : QDialog(parent)
{
    setWindowTitle("Settings");
    setWindowIcon(ThemeManager::icon("settings"));
    setMinimumSize(560, 520);

    m_tabs = new QTabWidget(this);
    m_tabs->addTab(buildGeneralTab(general),    ThemeManager::icon("settings"), "General");
    m_tabs->addTab(buildAppearanceTab(general), ThemeManager::icon("palette"),  "Appearance");
    m_tabs->addTab(buildBehaviorTab(general),   ThemeManager::icon("scene"),    "Behavior");
    m_tabs->addTab(buildCaptureTab(general),    ThemeManager::icon("screen"),   "Capture");
    m_tabs->addTab(buildExportTab(profile),     ThemeManager::icon("export"),   "Output / Export");
    m_tabs->addTab(buildHotkeysTab(general),    ThemeManager::icon("system"),   "Hotkeys");
    m_tabs->setCurrentIndex(int(initialTab));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *root = new QVBoxLayout(this);
    root->addWidget(m_tabs);
    root->addWidget(buttons);
}

// ---------------------------------------------------------------
// General
// ---------------------------------------------------------------
QWidget *SettingsDialog::buildGeneralTab(const GeneralPrefs &g)
{
    auto *page = new QWidget;
    auto *form = new QFormLayout(page);
    form->setContentsMargins(16, 16, 16, 16);
    form->setVerticalSpacing(12);

    m_outputDir = new QLineEdit(g.outputDir);
    m_outputDir->setPlaceholderText("Default: Videos/XCamScreen");
    auto *browse = new QPushButton(ThemeManager::icon("folder"), "Browse…");
    connect(browse, &QPushButton::clicked, this, &SettingsDialog::browseOutput);
    auto *dirRow = new QHBoxLayout;
    dirRow->addWidget(m_outputDir, 1);
    dirRow->addWidget(browse);
    form->addRow("Save recordings to", dirRow);

    m_prefix = new QLineEdit(g.filePrefix);
    m_prefix->setPlaceholderText("Automatic (camera / screen / camscreen / audio)");
    form->addRow("File name prefix", m_prefix);

    m_countdown = new QComboBox;
    const struct { const char *t; int v; } cd[] = { {"Off", 0}, {"3 seconds", 3}, {"5 seconds", 5}, {"10 seconds", 10} };
    for (const auto &o : cd) m_countdown->addItem(o.t, o.v);
    m_countdown->setCurrentIndex(qMax(0, m_countdown->findData(g.countdown)));
    form->addRow("Countdown before recording", m_countdown);

    m_audioKbps = new QComboBox;
    const int rates[] = { 96, 128, 192, 256, 320 };
    for (int r : rates) m_audioKbps->addItem(QString("%1 kbps").arg(r), r);
    m_audioKbps->setCurrentIndex(qMax(0, m_audioKbps->findData(g.audioKbps)));
    form->addRow("Lossy audio bitrate", m_audioKbps);

    m_hideWindow = new QCheckBox("Hide this window while recording the screen");
    m_hideWindow->setChecked(g.hideWindow);
    form->addRow("", m_hideWindow);

    return page;
}

// ---------------------------------------------------------------
// Appearance
// ---------------------------------------------------------------
static void paintSwatch(QPushButton *b, const QColor &c, const QString &defaultText)
{
    if (c.isValid()) {
        b->setText(c.name().toUpper());
        b->setStyleSheet(QString("QPushButton { background-color: %1; color: %2; border: 1px solid #888888; }")
                             .arg(c.name(), c.lightness() < 128 ? "#FFFFFF" : "#000000"));
    } else {
        b->setText(defaultText);
        b->setStyleSheet(QString());
    }
}

QWidget *SettingsDialog::buildAppearanceTab(const GeneralPrefs &g)
{
    auto *page = new QWidget;
    auto *form = new QFormLayout(page);
    form->setContentsMargins(16, 16, 16, 16);
    form->setVerticalSpacing(12);

    m_accent    = g.accent;
    m_customBg  = g.customBg;
    m_previewBg = g.previewBg;

    m_theme = new QComboBox;
    m_theme->addItem(ThemeManager::icon("moon"), "Dark  (black)", true);
    m_theme->addItem(ThemeManager::icon("sun"),  "Light  (white)", false);
    m_theme->setCurrentIndex(g.darkTheme ? 0 : 1);
    form->addRow("Theme", m_theme);

    m_accentBtn = new QPushButton;
    connect(m_accentBtn, &QPushButton::clicked, this, &SettingsDialog::pickAccent);
    paintSwatch(m_accentBtn, m_accent, "Default");
    form->addRow("Accent color", m_accentBtn);

    // quick accent presets
    auto *presetRow = new QHBoxLayout;
    const struct { const char *name; const char *hex; } presets[] = {
        { "Blue", "#4A90E2" }, { "Green", "#34C759" }, { "Teal", "#30B0C7" },
        { "Purple", "#AF52DE" }, { "Orange", "#FF9F0A" }, { "Red", "#FF3B30" },
    };
    for (const auto &pr : presets) {
        auto *b = new QPushButton;
        b->setFixedSize(28, 28);
        b->setToolTip(pr.name);
        b->setStyleSheet(QString("QPushButton { background-color: %1; border: 1px solid #888888; border-radius: 14px; padding: 0; }"
                                 "QPushButton:hover { border: 2px solid white; }").arg(pr.hex));
        const QColor col(pr.hex);
        connect(b, &QPushButton::clicked, this, [this, col]{ m_accent = col; paintSwatch(m_accentBtn, m_accent, "Default"); });
        presetRow->addWidget(b);
    }
    presetRow->addStretch(1);
    form->addRow("Accent presets", presetRow);

    m_fontSize = new QComboBox;
    m_fontSize->addItem("System default", 0);
    for (int s : { 9, 10, 11, 12, 13, 14, 16 })
        m_fontSize->addItem(QString("%1 pt").arg(s), s);
    m_fontSize->setCurrentIndex(qMax(0, m_fontSize->findData(g.fontSize)));
    form->addRow("Interface text size", m_fontSize);

    m_bgBtn = new QPushButton;
    connect(m_bgBtn, &QPushButton::clicked, this, &SettingsDialog::pickWindowBg);
    paintSwatch(m_bgBtn, m_customBg, "Theme default");
    form->addRow("Window background", m_bgBtn);

    m_previewBgBtn = new QPushButton;
    connect(m_previewBgBtn, &QPushButton::clicked, this, &SettingsDialog::pickPreviewBg);
    paintSwatch(m_previewBgBtn, m_previewBg, "Theme default");
    form->addRow("Preview background", m_previewBgBtn);

    m_previewImage = new QLineEdit(g.previewImage);
    m_previewImage->setPlaceholderText("None  (shown behind the preview when nothing is being captured)");
    auto *browse = new QPushButton(ThemeManager::icon("folder"), "Browse…");
    auto *clear  = new QPushButton("Clear");
    connect(browse, &QPushButton::clicked, this, &SettingsDialog::browsePreviewImage);
    connect(clear,  &QPushButton::clicked, m_previewImage, &QLineEdit::clear);
    auto *imgRow = new QHBoxLayout;
    imgRow->addWidget(m_previewImage, 1);
    imgRow->addWidget(browse);
    imgRow->addWidget(clear);
    form->addRow("Background image", imgRow);

    auto *reset = new QPushButton("Reset appearance to defaults");
    connect(reset, &QPushButton::clicked, this, &SettingsDialog::resetAppearance);
    form->addRow("", reset);

    auto *note = new QLabel("Colors apply when you press OK. The window frame (title bar) is black in "
                            "dark mode and white in light mode.");
    note->setWordWrap(true);
    form->addRow("", note);
    return page;
}

void SettingsDialog::pickAccent()
{
    const QColor c = QColorDialog::getColor(m_accent.isValid() ? m_accent : QColor("#4A90E2"), this, "Accent color");
    if (c.isValid()) { m_accent = c; paintSwatch(m_accentBtn, m_accent, "Default"); }
}

void SettingsDialog::pickWindowBg()
{
    const QColor c = QColorDialog::getColor(m_customBg.isValid() ? m_customBg : QColor("#0B0B0B"), this, "Window background");
    if (c.isValid()) { m_customBg = c; paintSwatch(m_bgBtn, m_customBg, "Theme default"); }
}

void SettingsDialog::pickPreviewBg()
{
    const QColor c = QColorDialog::getColor(m_previewBg.isValid() ? m_previewBg : QColor("#000000"), this, "Preview background");
    if (c.isValid()) { m_previewBg = c; paintSwatch(m_previewBgBtn, m_previewBg, "Theme default"); }
}

void SettingsDialog::browsePreviewImage()
{
    const QString f = QFileDialog::getOpenFileName(this, "Choose a background image", m_previewImage->text(),
                                                   "Images (*.png *.jpg *.jpeg *.bmp *.webp)");
    if (!f.isEmpty())
        m_previewImage->setText(f);
}

void SettingsDialog::resetAppearance()
{
    m_accent = m_customBg = m_previewBg = QColor();
    paintSwatch(m_accentBtn, m_accent, "Default");
    paintSwatch(m_bgBtn, m_customBg, "Theme default");
    paintSwatch(m_previewBgBtn, m_previewBg, "Theme default");
    m_previewImage->clear();
    m_fontSize->setCurrentIndex(0);
}

void SettingsDialog::browseOutput()
{
    const QString dir = QFileDialog::getExistingDirectory(this, "Choose output folder", m_outputDir->text());
    if (!dir.isEmpty())
        m_outputDir->setText(dir);
}

// ---------------------------------------------------------------
// Behavior
// ---------------------------------------------------------------
QWidget *SettingsDialog::buildBehaviorTab(const GeneralPrefs &g)
{
    auto *page = new QWidget;
    auto *form = new QFormLayout(page);
    form->setContentsMargins(16, 16, 16, 16);
    form->setVerticalSpacing(12);

    m_minTray = new QCheckBox("Closing the window keeps XCamScreen running in the system tray");
    m_minTray->setChecked(g.minimizeToTray);
    form->addRow("Window", m_minTray);

    m_autoStart = new QCheckBox("Start XCamScreen (in the tray) when Windows starts");
    m_autoStart->setChecked(g.startWithWindows);
#ifndef Q_OS_WIN
    m_autoStart->setEnabled(false);
    m_autoStart->setToolTip("Available on Windows only");
#endif
    form->addRow("", m_autoStart);

    m_beep = new QCheckBox("Play a beep when recording starts and stops");
    m_beep->setChecked(g.beepOnRecord);
    form->addRow("Recording", m_beep);

    m_openFolder = new QCheckBox("Open the folder when a recording is finished");
    m_openFolder->setChecked(g.openFolderWhenDone);
    form->addRow("", m_openFolder);

    m_dateFolders = new QCheckBox("Save files into a sub-folder per day  (2026-12-07)");
    m_dateFolders->setChecked(g.dateSubfolders);
    form->addRow("Files", m_dateFolders);

    m_template = new QLineEdit(g.nameTemplate);
    m_template->setPlaceholderText("Automatic   -   or e.g.  {prefix}_{date}_{time}_{res}");
    m_template->setToolTip("Tokens: {prefix} {mode} {date} {time} {res} {fps}");
    form->addRow("File name pattern", m_template);

    auto *hint = new QLabel("Tokens:  {prefix}  {mode}  {date}  {time}  {res}  {fps}");
    form->addRow("", hint);

    m_shotFormat = new QComboBox;
    m_shotFormat->addItem("PNG (lossless)", QString("png"));
    m_shotFormat->addItem("JPG (smaller files)", QString("jpg"));
    m_shotFormat->setCurrentIndex(qMax(0, m_shotFormat->findData(g.screenshotFormat)));
    form->addRow("Screenshot format", m_shotFormat);

    m_minFree = new QComboBox;
    const struct { const char *t; int mb; } limits[] = {
        { "100 MB (default)", 100 }, { "250 MB", 250 }, { "500 MB", 500 },
        { "1 GB", 1024 }, { "2 GB", 2048 }, { "5 GB", 5120 },
    };
    for (const auto &f : limits) m_minFree->addItem(f.t, f.mb);
    m_minFree->setCurrentIndex(qMax(0, m_minFree->findData(g.minFreeMB)));
    form->addRow("Stop when free disk space is below", m_minFree);

    return page;
}

// ---------------------------------------------------------------
// Capture
// ---------------------------------------------------------------
QWidget *SettingsDialog::buildCaptureTab(const GeneralPrefs &g)
{
    auto *page = new QWidget;
    auto *form = new QFormLayout(page);
    form->setContentsMargins(16, 16, 16, 16);
    form->setVerticalSpacing(12);

    m_engine = new QComboBox;
    m_engine->addItem("Compatibility  (recommended - avoids graphics glitches)", true);
    m_engine->addItem("Native Qt capture  (DXGI)", false);
    m_engine->setCurrentIndex(g.compatCapture ? 0 : 1);
    form->addRow("Screen capture engine", m_engine);
    auto *engineHint = new QLabel("If your recordings show colored stripes or broken blocks when the mouse moves, "
                                  "use Compatibility. Cursor, highlight and click effects need it.");
    engineHint->setWordWrap(true);
    form->addRow("", engineHint);

    m_showCursor = new QCheckBox("Show the mouse cursor in recordings");
    m_showCursor->setChecked(g.showCursor);
    form->addRow("Cursor", m_showCursor);

    m_halo = new QCheckBox("Highlight the cursor with a yellow halo");
    m_halo->setChecked(g.highlightCursor);
    form->addRow("", m_halo);

    m_clickFx = new QCheckBox("Click effect: show a ripple wherever you click");
    m_clickFx->setChecked(g.clickEffect);
    form->addRow("Clicks", m_clickFx);

    m_clickColor = QColor(g.clickColor);
    if (!m_clickColor.isValid()) m_clickColor = QColor("#FF3B30");
    m_clickColorBtn = new QPushButton;
    connect(m_clickColorBtn, &QPushButton::clicked, this, &SettingsDialog::pickClickColor);
    paintSwatch(m_clickColorBtn, m_clickColor, "Red");
    auto *presetRow = new QHBoxLayout;
    presetRow->addWidget(m_clickColorBtn, 1);
    const struct { const char *name; const char *hex; } presets[] = {
        { "Red", "#FF3B30" }, { "Orange", "#FF9F0A" }, { "Yellow", "#FFD60A" },
        { "Green", "#34C759" }, { "Blue", "#0A84FF" }, { "Pink", "#FF2D92" },
    };
    for (const auto &pr : presets) {
        auto *b = new QPushButton;
        b->setFixedSize(26, 26);
        b->setToolTip(pr.name);
        b->setStyleSheet(QString("QPushButton { background-color: %1; border: 1px solid #888888; border-radius: 13px; padding: 0; }"
                                 "QPushButton:hover { border: 2px solid white; }").arg(pr.hex));
        const QColor col(pr.hex);
        connect(b, &QPushButton::clicked, this, [this, col]{ m_clickColor = col; paintSwatch(m_clickColorBtn, m_clickColor, "Red"); });
        presetRow->addWidget(b);
    }
    form->addRow("Click effect color", presetRow);

    m_clickSize = new QComboBox;
    m_clickSize->addItem("Small", 40);
    m_clickSize->addItem("Medium", 60);
    m_clickSize->addItem("Large", 90);
    m_clickSize->addItem("Extra large", 130);
    m_clickSize->setCurrentIndex(qMax(0, m_clickSize->findData(g.clickSize)));
    form->addRow("Click effect size", m_clickSize);

    // ---- DirectShow cameras ----
    m_ffmpegPath = new QLineEdit(g.ffmpegPath);
    m_ffmpegPath->setPlaceholderText("Automatic  (next to XCamScreen.exe, or on PATH)");
    auto *browse = new QPushButton(ThemeManager::icon("folder"), "Browse…");
    connect(browse, &QPushButton::clicked, this, &SettingsDialog::browseFfmpeg);
    connect(m_ffmpegPath, &QLineEdit::textChanged, this, [this](const QString &){ updateFfmpegStatus(); });
    auto *ffRow = new QHBoxLayout;
    ffRow->addWidget(m_ffmpegPath, 1);
    ffRow->addWidget(browse);
    form->addRow("FFmpeg program", ffRow);

    m_ffmpegStatus = new QLabel;
    m_ffmpegStatus->setWordWrap(true);
    form->addRow("", m_ffmpegStatus);
    auto *ffHint = new QLabel("Needed for NVIDIA Broadcast, OBS Virtual Camera and other DirectShow-only cameras "
                              "(they are invisible to Qt). Install it with:  winget install Gyan.FFmpeg");
    ffHint->setWordWrap(true);
    form->addRow("", ffHint);
    updateFfmpegStatus();

    return page;
}

void SettingsDialog::pickClickColor()
{
    const QColor c = QColorDialog::getColor(m_clickColor, this, "Click effect color");
    if (c.isValid()) { m_clickColor = c; paintSwatch(m_clickColorBtn, m_clickColor, "Red"); }
}

void SettingsDialog::browseFfmpeg()
{
    const QString f = QFileDialog::getOpenFileName(this, "Select ffmpeg.exe", m_ffmpegPath->text(),
                                                   "Programs (*.exe);;All files (*)");
    if (!f.isEmpty())
        m_ffmpegPath->setText(f);
}

void SettingsDialog::updateFfmpegStatus()
{
    if (!m_ffmpegStatus)
        return;
    const QString found = DirectShowCamera::findFfmpeg(m_ffmpegPath->text().trimmed());
    m_ffmpegStatus->setText(found.isEmpty() ? QString("FFmpeg was not found - DirectShow cameras are disabled.")
                                            : QString("Found: %1").arg(QDir::toNativeSeparators(found)));
}

// ---------------------------------------------------------------
// Output / Export
// ---------------------------------------------------------------
QWidget *SettingsDialog::buildExportTab(const ExportProfile &p)
{
    auto *page = new QWidget;
    auto *root = new QVBoxLayout(page);
    root->setContentsMargins(12, 12, 12, 12);

    m_note = new QLabel("Only formats this computer can actually encode are listed.");
    m_note->setWordWrap(true);
    root->addWidget(m_note);

    // ---- video ----
    auto *vBox = new QGroupBox("Video recording");
    auto *vForm = new QFormLayout(vBox);
    m_vContainer  = new QComboBox;
    m_vCodec      = new QComboBox;
    m_vAudioCodec = new QComboBox;
    m_encMode     = new QComboBox;
    m_quality     = new QComboBox;

    m_encMode->addItem("Average bitrate (recommended)", int(QMediaRecorder::AverageBitRateEncoding));
    m_encMode->addItem("Constant bitrate",              int(QMediaRecorder::ConstantBitRateEncoding));
    m_encMode->addItem("Constant quality",              int(QMediaRecorder::ConstantQualityEncoding));
    m_quality->addItem("Very low",  int(QMediaRecorder::VeryLowQuality));
    m_quality->addItem("Low",       int(QMediaRecorder::LowQuality));
    m_quality->addItem("Normal",    int(QMediaRecorder::NormalQuality));
    m_quality->addItem("High",      int(QMediaRecorder::HighQuality));
    m_quality->addItem("Very high", int(QMediaRecorder::VeryHighQuality));

    vForm->addRow("Format (container)", m_vContainer);
    vForm->addRow("Video codec",        m_vCodec);
    vForm->addRow("Audio codec",        m_vAudioCodec);
    vForm->addRow("Encoding mode",      m_encMode);
    vForm->addRow("Quality",            m_quality);
    root->addWidget(vBox);

    // ---- audio only ----
    auto *aBox = new QGroupBox("Audio-only recording (Audio source mode)");
    auto *aForm = new QFormLayout(aBox);
    m_aContainer = new QComboBox;
    m_aCodec     = new QComboBox;
    aForm->addRow("Format", m_aContainer);
    aForm->addRow("Audio codec", m_aCodec);
    root->addWidget(aBox);

    // ---- audio params ----
    auto *pBox = new QGroupBox("Audio parameters");
    auto *pForm = new QFormLayout(pBox);
    m_sampleRate = new QComboBox;
    m_sampleRate->addItem("44.1 kHz (CD)", 44100);
    m_sampleRate->addItem("48 kHz (video standard)", 48000);
    m_channels = new QComboBox;
    m_channels->addItem("Stereo", 2);
    m_channels->addItem("Mono", 1);
    pForm->addRow("Sample rate", m_sampleRate);
    pForm->addRow("Channels", m_channels);
    root->addWidget(pBox);

    m_summary = new QLabel;
    m_summary->setStyleSheet("font-weight: 600;");
    root->addWidget(m_summary);

    auto *restore = new QPushButton("Restore defaults");
    connect(restore, &QPushButton::clicked, this, &SettingsDialog::restoreExportDefaults);
    auto *rrow = new QHBoxLayout;
    rrow->addStretch(1);
    rrow->addWidget(restore);
    root->addLayout(rrow);
    root->addStretch(1);

    // ---- initial values ----
    {
        QSignalBlocker b1(m_vContainer), b2(m_vCodec), b3(m_vAudioCodec), b4(m_aContainer), b5(m_aCodec);
        fillVideoContainers(p.videoContainer);
        fillVideoCodecs(p.videoCodec);
        fillVideoAudioCodecs(p.videoAudioCodec);
        fillAudioContainers(p.audioContainer);
        fillAudioCodecs(p.audioCodec);
    }
    m_encMode->setCurrentIndex(qMax(0, m_encMode->findData(int(p.encodingMode))));
    m_quality->setCurrentIndex(qMax(0, m_quality->findData(int(p.quality))));
    m_sampleRate->setCurrentIndex(qMax(0, m_sampleRate->findData(p.audioSampleRate)));
    m_channels->setCurrentIndex(qMax(0, m_channels->findData(p.audioChannels)));

    connect(m_vContainer, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int){ onVideoContainerChanged(); });
    connect(m_vCodec,     QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int){ onVideoCodecChanged(); });
    connect(m_vAudioCodec,QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int){ updateSummary(); });
    connect(m_aContainer, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int){ onAudioContainerChanged(); });
    connect(m_aCodec,     QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int){ updateSummary(); });
    connect(m_encMode,    QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int){ onEncodingModeChanged(); });

    onEncodingModeChanged();
    updateSummary();
    return page;
}

void SettingsDialog::fillVideoContainers(QMediaFormat::FileFormat select)
{
    m_vContainer->clear();
    for (auto f : ExportProfileUtil::videoContainers())
        m_vContainer->addItem(ExportProfileUtil::containerText(f), int(f));
    const int idx = m_vContainer->findData(int(select));
    if (idx >= 0) m_vContainer->setCurrentIndex(idx);
    m_vContainer->setEnabled(m_vContainer->count() > 0);
}

void SettingsDialog::fillVideoCodecs(QMediaFormat::VideoCodec select)
{
    m_vCodec->clear();
    if (m_vContainer->count() > 0) {
        const auto c = dataAs<QMediaFormat::FileFormat>(m_vContainer);
        for (auto v : ExportProfileUtil::videoCodecsFor(c))
            m_vCodec->addItem(ExportProfileUtil::videoCodecText(v), int(v));
    }
    const int idx = m_vCodec->findData(int(select));
    if (idx >= 0) m_vCodec->setCurrentIndex(idx);
    m_vCodec->setEnabled(m_vCodec->count() > 0);
}

void SettingsDialog::fillVideoAudioCodecs(QMediaFormat::AudioCodec select)
{
    m_vAudioCodec->clear();
    if (m_vContainer->count() > 0 && m_vCodec->count() > 0) {
        const auto c = dataAs<QMediaFormat::FileFormat>(m_vContainer);
        const auto v = dataAs<QMediaFormat::VideoCodec>(m_vCodec);
        for (auto a : ExportProfileUtil::audioCodecsFor(c, v))
            m_vAudioCodec->addItem(ExportProfileUtil::audioCodecText(a), int(a));
    }
    const int idx = m_vAudioCodec->findData(int(select));
    if (idx >= 0) m_vAudioCodec->setCurrentIndex(idx);
    m_vAudioCodec->setEnabled(m_vAudioCodec->count() > 0);
}

void SettingsDialog::fillAudioContainers(QMediaFormat::FileFormat select)
{
    m_aContainer->clear();
    for (auto f : ExportProfileUtil::audioContainers())
        m_aContainer->addItem(ExportProfileUtil::containerText(f), int(f));
    const int idx = m_aContainer->findData(int(select));
    if (idx >= 0) m_aContainer->setCurrentIndex(idx);
    m_aContainer->setEnabled(m_aContainer->count() > 0);
}

void SettingsDialog::fillAudioCodecs(QMediaFormat::AudioCodec select)
{
    m_aCodec->clear();
    if (m_aContainer->count() > 0) {
        const auto c = dataAs<QMediaFormat::FileFormat>(m_aContainer);
        for (auto a : ExportProfileUtil::audioCodecsFor(c, QMediaFormat::VideoCodec::Unspecified))
            m_aCodec->addItem(ExportProfileUtil::audioCodecText(a), int(a));
    }
    const int idx = m_aCodec->findData(int(select));
    if (idx >= 0) m_aCodec->setCurrentIndex(idx);
    m_aCodec->setEnabled(m_aCodec->count() > 0);
}

void SettingsDialog::onVideoContainerChanged()
{
    QSignalBlocker b1(m_vCodec), b2(m_vAudioCodec);
    fillVideoCodecs(QMediaFormat::VideoCodec::H264);        // keeps H.264 when the new container allows it
    fillVideoAudioCodecs(QMediaFormat::AudioCodec::AAC);
    updateSummary();
}

void SettingsDialog::onVideoCodecChanged()
{
    QSignalBlocker b(m_vAudioCodec);
    const auto keep = m_vAudioCodec->count() > 0
                          ? dataAs<QMediaFormat::AudioCodec>(m_vAudioCodec)
                          : QMediaFormat::AudioCodec::AAC;
    fillVideoAudioCodecs(keep);
    updateSummary();
}

void SettingsDialog::onAudioContainerChanged()
{
    QSignalBlocker b(m_aCodec);
    fillAudioCodecs(QMediaFormat::AudioCodec::AAC);
    updateSummary();
}

void SettingsDialog::onEncodingModeChanged()
{
    // Quality only matters in constant-quality mode
    m_quality->setEnabled(dataAs<QMediaRecorder::EncodingMode>(m_encMode)
                          == QMediaRecorder::ConstantQualityEncoding);
}

void SettingsDialog::restoreExportDefaults()
{
    ExportProfile d;                                   // MP4 / H.264 / AAC, 48 kHz stereo
    {
        QSignalBlocker b1(m_vContainer), b2(m_vCodec), b3(m_vAudioCodec), b4(m_aContainer), b5(m_aCodec);
        fillVideoContainers(d.videoContainer);
        fillVideoCodecs(d.videoCodec);
        fillVideoAudioCodecs(d.videoAudioCodec);
        fillAudioContainers(d.audioContainer);
        fillAudioCodecs(d.audioCodec);
    }
    m_encMode->setCurrentIndex(qMax(0, m_encMode->findData(int(d.encodingMode))));
    m_quality->setCurrentIndex(qMax(0, m_quality->findData(int(d.quality))));
    m_sampleRate->setCurrentIndex(qMax(0, m_sampleRate->findData(d.audioSampleRate)));
    m_channels->setCurrentIndex(qMax(0, m_channels->findData(d.audioChannels)));
    updateSummary();
}

void SettingsDialog::updateSummary()
{
    if (!m_summary)
        return;
    const ExportProfile p = profile();
    m_summary->setText(QString("Video: %1      Audio-only: %2")
                           .arg(ExportProfileUtil::summary(p), ExportProfileUtil::audioSummary(p)));
    if (m_vContainer->count() == 0)
        m_note->setText("No video encoder was found on this system.");
}

// ---------------------------------------------------------------
// Hotkeys (the three recording keys are editable)
// ---------------------------------------------------------------
QWidget *SettingsDialog::buildHotkeysTab(const GeneralPrefs &g)
{
    auto *page = new QWidget;
    auto *root = new QVBoxLayout(page);
    root->setContentsMargins(16, 16, 16, 16);

    auto *form = new QFormLayout;
    form->setVerticalSpacing(12);
    m_keyRecord = new QKeySequenceEdit(QKeySequence(g.keyRecord));
    m_keyPause  = new QKeySequenceEdit(QKeySequence(g.keyPause));
    m_keyPhoto  = new QKeySequenceEdit(QKeySequence(g.keyPhoto));
    form->addRow("Start / stop recording", m_keyRecord);
    form->addRow("Pause / resume",         m_keyPause);
    form->addRow("Photo / screenshot",     m_keyPhoto);
    root->addLayout(form);

    auto *reset = new QPushButton("Reset hotkeys to defaults");
    connect(reset, &QPushButton::clicked, this, &SettingsDialog::resetHotkeys);
    auto *rrow = new QHBoxLayout;
    rrow->addWidget(reset);
    rrow->addStretch(1);
    root->addLayout(rrow);

    auto *table = new QTableWidget;
    const struct { const char *key; const char *what; } keys[] = {
        { "F7",           "Add a marker while recording" },
        { "F11",          "Fullscreen" },
        { "F5",           "Refresh window list" },
        { "Ctrl+1 ... 9", "Switch to scene 1 ... 9" },
        { "Ctrl+,",       "Settings" },
        { "Ctrl+Shift+S", "System check" },
        { "Ctrl+Shift+R", "Recording Manager" },
        { "Ctrl+O",       "Open recordings folder" },
        { "Ctrl+Q",       "Quit" },
        { "F1",           "Keyboard shortcuts" },
    };
    table->setColumnCount(2);
    table->setHorizontalHeaderLabels({ "Fixed shortcut", "Action" });
    table->setRowCount(int(sizeof(keys) / sizeof(keys[0])));
    for (int i = 0; i < table->rowCount(); ++i) {
        table->setItem(i, 0, new QTableWidgetItem(keys[i].key));
        table->setItem(i, 1, new QTableWidgetItem(keys[i].what));
    }
    table->verticalHeader()->hide();
    table->horizontalHeader()->setStretchLastSection(true);
    table->setColumnWidth(0, 150);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionMode(QAbstractItemView::NoSelection);
    root->addWidget(table, 1);
    return page;
}

void SettingsDialog::resetHotkeys()
{
    m_keyRecord->setKeySequence(QKeySequence("F9"));
    m_keyPause->setKeySequence(QKeySequence("F8"));
    m_keyPhoto->setKeySequence(QKeySequence("F10"));
}

void SettingsDialog::accept()
{
    const QString a = m_keyRecord->keySequence().toString(QKeySequence::PortableText);
    const QString b = m_keyPause->keySequence().toString(QKeySequence::PortableText);
    const QString c = m_keyPhoto->keySequence().toString(QKeySequence::PortableText);
    const bool clash = (!a.isEmpty() && (a == b || a == c)) || (!b.isEmpty() && b == c);
    if (clash) {
        m_tabs->setCurrentIndex(int(Hotkeys));
        QMessageBox::warning(this, "Hotkeys", "Two actions use the same hotkey. Please give each action its own key.");
        return;
    }
    QDialog::accept();
}

// ---------------------------------------------------------------
// Results
// ---------------------------------------------------------------
GeneralPrefs SettingsDialog::general() const
{
    GeneralPrefs g;
    g.outputDir  = m_outputDir->text().trimmed();
    g.filePrefix = m_prefix->text().trimmed();
    g.countdown  = m_countdown->currentData().toInt();
    g.hideWindow = m_hideWindow->isChecked();
    g.audioKbps  = m_audioKbps->currentData().toInt();
    g.darkTheme  = m_theme->currentData().toBool();
    g.accent       = m_accent;
    g.customBg     = m_customBg;
    g.previewBg    = m_previewBg;
    g.previewImage = m_previewImage->text().trimmed();
    g.fontSize     = m_fontSize->currentData().toInt();

    g.minimizeToTray     = m_minTray->isChecked();
    g.startWithWindows   = m_autoStart->isChecked();
    g.beepOnRecord       = m_beep->isChecked();
    g.openFolderWhenDone = m_openFolder->isChecked();
    g.dateSubfolders     = m_dateFolders->isChecked();
    g.screenshotFormat   = m_shotFormat->currentData().toString();
    g.minFreeMB          = m_minFree->currentData().toInt();
    g.nameTemplate       = m_template->text().trimmed();

    g.compatCapture   = m_engine->currentData().toBool();
    g.showCursor      = m_showCursor->isChecked();
    g.highlightCursor = m_halo->isChecked();
    g.clickEffect     = m_clickFx->isChecked();
    g.clickColor      = m_clickColor.name();
    g.clickSize       = m_clickSize->currentData().toInt();
    g.ffmpegPath      = m_ffmpegPath->text().trimmed();

    g.keyRecord = m_keyRecord->keySequence().toString(QKeySequence::PortableText);
    g.keyPause  = m_keyPause->keySequence().toString(QKeySequence::PortableText);
    g.keyPhoto  = m_keyPhoto->keySequence().toString(QKeySequence::PortableText);
    return g;
}

ExportProfile SettingsDialog::profile() const
{
    ExportProfile p;
    if (m_vContainer->count() > 0)  p.videoContainer  = dataAs<QMediaFormat::FileFormat>(m_vContainer);
    if (m_vCodec->count() > 0)      p.videoCodec      = dataAs<QMediaFormat::VideoCodec>(m_vCodec);
    if (m_vAudioCodec->count() > 0) p.videoAudioCodec = dataAs<QMediaFormat::AudioCodec>(m_vAudioCodec);
    else                            p.videoAudioCodec = QMediaFormat::AudioCodec::Unspecified;
    p.encodingMode = dataAs<QMediaRecorder::EncodingMode>(m_encMode);
    p.quality      = dataAs<QMediaRecorder::Quality>(m_quality);
    if (m_aContainer->count() > 0)  p.audioContainer  = dataAs<QMediaFormat::FileFormat>(m_aContainer);
    if (m_aCodec->count() > 0)      p.audioCodec      = dataAs<QMediaFormat::AudioCodec>(m_aCodec);
    p.audioSampleRate = m_sampleRate->currentData().toInt();
    p.audioChannels   = m_channels->currentData().toInt();
    return p;
}
