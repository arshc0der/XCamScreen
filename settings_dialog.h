// ======================= settings_dialog.h =======================
// OBS-style Settings window: General / Output & Export / Hotkeys.
#ifndef SETTINGS_DIALOG_H
#define SETTINGS_DIALOG_H

#include <QDialog>
#include <QColor>
#include "export_profile.h"

class QComboBox;
class QLineEdit;
class QCheckBox;
class QTabWidget;
class QLabel;
class QPushButton;
class QKeySequenceEdit;

struct GeneralPrefs
{
    QString outputDir;            // empty = default (Movies/XCamScreen)
    QString filePrefix;           // empty = automatic (camera / screen / camscreen / audio)
    int     countdown   = 3;      // seconds, 0 = off
    bool    hideWindow  = true;   // hide while recording the screen
    int     audioKbps   = 192;
    bool    darkTheme   = true;

    // Appearance (invalid colour / empty path = use the theme default)
    QColor  accent;
    QColor  customBg;
    QColor  previewBg;
    QString previewImage;
    int     fontSize = 0;               // 0 = system default

    // Behaviour
    bool    minimizeToTray     = false;
    bool    startWithWindows   = false;
    bool    beepOnRecord       = false;
    bool    openFolderWhenDone = false;
    bool    dateSubfolders     = false;
    QString screenshotFormat   = "png";
    int     minFreeMB          = 100;   // stop recording below this much free space
    QString nameTemplate;               // e.g. "{prefix}_{date}_{time}"

    // Capture
    bool    compatCapture   = true;     // software screen grab (fixes glitches); false = native Qt DXGI
    bool    showCursor      = true;
    bool    highlightCursor = false;
    bool    clickEffect     = true;
    QString clickColor      = "#FF3B30";
    int     clickSize       = 60;
    QString ffmpegPath;                 // for DirectShow cameras (NVIDIA Broadcast, OBS Virtual Camera)

    // Hotkeys
    QString keyRecord = "F9";
    QString keyPause  = "F8";
    QString keyPhoto  = "F10";
};

class SettingsDialog : public QDialog
{
    Q_OBJECT
public:
    enum Tab { General = 0, Appearance = 1, Behavior = 2, Capture = 3, Export = 4, Hotkeys = 5 };

    SettingsDialog(const GeneralPrefs &general, const ExportProfile &profile,
                   QWidget *parent = nullptr, Tab initialTab = General);

    GeneralPrefs  general() const;
    ExportProfile profile() const;

    void accept() override;             // validates hotkeys

private slots:
    void browseOutput();
    void onVideoContainerChanged();
    void onVideoCodecChanged();
    void onAudioContainerChanged();
    void onEncodingModeChanged();
    void restoreExportDefaults();
    void pickAccent();
    void pickWindowBg();
    void pickPreviewBg();
    void browsePreviewImage();
    void resetAppearance();
    void resetHotkeys();
    void pickClickColor();
    void browseFfmpeg();

private:
    QWidget *buildGeneralTab(const GeneralPrefs &g);
    QWidget *buildAppearanceTab(const GeneralPrefs &g);
    QWidget *buildExportTab(const ExportProfile &p);
    QWidget *buildBehaviorTab(const GeneralPrefs &g);
    QWidget *buildCaptureTab(const GeneralPrefs &g);
    void updateFfmpegStatus();
    QWidget *buildHotkeysTab(const GeneralPrefs &g);

    void fillVideoContainers(QMediaFormat::FileFormat select);
    void fillVideoCodecs(QMediaFormat::VideoCodec select);
    void fillVideoAudioCodecs(QMediaFormat::AudioCodec select);
    void fillAudioContainers(QMediaFormat::FileFormat select);
    void fillAudioCodecs(QMediaFormat::AudioCodec select);
    void updateSummary();

    template <typename T> static T dataAs(const QComboBox *box);

    QTabWidget *m_tabs = nullptr;

    // General
    QComboBox *m_theme = nullptr;
    QLineEdit *m_outputDir = nullptr;
    QLineEdit *m_prefix = nullptr;
    QComboBox *m_countdown = nullptr;
    QComboBox *m_audioKbps = nullptr;
    QCheckBox *m_hideWindow = nullptr;

    // Appearance
    QPushButton *m_accentBtn = nullptr;
    QPushButton *m_bgBtn = nullptr;
    QPushButton *m_previewBgBtn = nullptr;
    QLineEdit   *m_previewImage = nullptr;
    QColor       m_accent, m_customBg, m_previewBg;
    QComboBox   *m_fontSize = nullptr;

    // Capture
    QComboBox   *m_engine = nullptr;
    QCheckBox   *m_showCursor = nullptr;
    QCheckBox   *m_halo = nullptr;
    QCheckBox   *m_clickFx = nullptr;
    QPushButton *m_clickColorBtn = nullptr;
    QColor       m_clickColor;
    QComboBox   *m_clickSize = nullptr;
    QLineEdit   *m_ffmpegPath = nullptr;
    QLabel      *m_ffmpegStatus = nullptr;

    // Behaviour
    QCheckBox *m_minTray = nullptr;
    QCheckBox *m_autoStart = nullptr;
    QCheckBox *m_beep = nullptr;
    QCheckBox *m_openFolder = nullptr;
    QCheckBox *m_dateFolders = nullptr;
    QComboBox *m_shotFormat = nullptr;
    QComboBox *m_minFree = nullptr;
    QLineEdit *m_template = nullptr;

    // Hotkeys
    QKeySequenceEdit *m_keyRecord = nullptr;
    QKeySequenceEdit *m_keyPause = nullptr;
    QKeySequenceEdit *m_keyPhoto = nullptr;

    // Export
    QComboBox *m_vContainer = nullptr;
    QComboBox *m_vCodec = nullptr;
    QComboBox *m_vAudioCodec = nullptr;
    QComboBox *m_encMode = nullptr;
    QComboBox *m_quality = nullptr;
    QComboBox *m_aContainer = nullptr;
    QComboBox *m_aCodec = nullptr;
    QComboBox *m_sampleRate = nullptr;
    QComboBox *m_channels = nullptr;
    QLabel    *m_summary = nullptr;
    QLabel    *m_note = nullptr;
};

#endif // SETTINGS_DIALOG_H
