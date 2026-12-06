// ======================= settings_dialog.h =======================
// OBS-style Settings window: General / Output & Export / Hotkeys.
#ifndef SETTINGS_DIALOG_H
#define SETTINGS_DIALOG_H

#include <QDialog>
#include "export_profile.h"

class QComboBox;
class QLineEdit;
class QCheckBox;
class QTabWidget;
class QLabel;

struct GeneralPrefs
{
    QString outputDir;            // empty = default (Movies/XCamScreen)
    QString filePrefix;           // empty = automatic (camera / screen / camscreen / audio)
    int     countdown   = 3;      // seconds, 0 = off
    bool    hideWindow  = true;   // hide while recording the screen
    int     audioKbps   = 192;
    bool    darkTheme   = true;
};

class SettingsDialog : public QDialog
{
    Q_OBJECT
public:
    enum Tab { General = 0, Export = 1, Hotkeys = 2 };

    SettingsDialog(const GeneralPrefs &general, const ExportProfile &profile,
                   QWidget *parent = nullptr, Tab initialTab = General);

    GeneralPrefs  general() const;
    ExportProfile profile() const;

private slots:
    void browseOutput();
    void onVideoContainerChanged();
    void onVideoCodecChanged();
    void onAudioContainerChanged();
    void onEncodingModeChanged();
    void restoreExportDefaults();

private:
    QWidget *buildGeneralTab(const GeneralPrefs &g);
    QWidget *buildExportTab(const ExportProfile &p);
    QWidget *buildHotkeysTab();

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
