// ======================= settings_dialog.cpp =======================
#include "settings_dialog.h"
#include "theme.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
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
    m_tabs->addTab(buildGeneralTab(general),  ThemeManager::icon("settings"), "General");
    m_tabs->addTab(buildExportTab(profile),   ThemeManager::icon("export"),   "Output / Export");
    m_tabs->addTab(buildHotkeysTab(),         ThemeManager::icon("system"),   "Hotkeys");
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

    m_theme = new QComboBox;
    m_theme->addItem(ThemeManager::icon("moon"), "Dark  (black)", true);
    m_theme->addItem(ThemeManager::icon("sun"),  "Light  (white)", false);
    m_theme->setCurrentIndex(g.darkTheme ? 0 : 1);
    form->addRow("Theme", m_theme);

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

void SettingsDialog::browseOutput()
{
    const QString dir = QFileDialog::getExistingDirectory(this, "Choose output folder", m_outputDir->text());
    if (!dir.isEmpty())
        m_outputDir->setText(dir);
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
// Hotkeys (read-only reference)
// ---------------------------------------------------------------
QWidget *SettingsDialog::buildHotkeysTab()
{
    auto *table = new QTableWidget(this);
    const struct { const char *key; const char *what; } keys[] = {
        { "F9",      "Start / stop recording" },
        { "F10",     "Take photo (camera source)" },
        { "F11",     "Fullscreen" },
        { "F5",      "Refresh window list" },
        { "Ctrl+,",  "Settings" },
        { "Ctrl+Shift+S", "System check" },
        { "Ctrl+O",  "Open recordings folder" },
        { "Ctrl+Q",  "Quit" },
        { "F1",      "Keyboard shortcuts" },
    };
    table->setColumnCount(2);
    table->setHorizontalHeaderLabels({ "Shortcut", "Action" });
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
    return table;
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
