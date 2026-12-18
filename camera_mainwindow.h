// ======================= camera_mainwindow.h =======================
#ifndef CAMERA_MAINWINDOW_H
#define CAMERA_MAINWINDOW_H

#include <QMainWindow>
#include <QMediaCaptureSession>
#include <QMediaRecorder>
#include <QCamera>
#include <QCameraFormat>
#include <QScreenCapture>
#include <QWindowCapture>
#include <QCapturableWindow>
#include <QImageCapture>
#include <QAudioInput>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QElapsedTimer>
#include <QList>
#include <QCameraDevice>
#include <QAudioDevice>
#include <QScreen>
#include <QMenu>
#include <QActionGroup>
#include <QVideoWidget>
#include "pip_float_window.h"
#include "export_profile.h"
#include "system_stats.h"
#include "video_fx.h"
#include "screen_grab.h"
#include "dshow_camera.h"
#include "modules/core/studio_hub.h"
#include <QPointer>
#include "settings_dialog.h"

class QCloseEvent;
class QResizeEvent;
class QShowEvent;
class QLabel;
class QSlider;
class QMediaDevices;
class OverlayWindow;
class AudioLevelMonitor;
class FaceTracker;
class PreviewOverlay;
class QVideoFrame;
class QListWidgetItem;

namespace Ui {
class CameraMainWindow;
}

class CameraMainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit CameraMainWindow(QWidget *parent = nullptr);
    ~CameraMainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;

private slots:
    void trayIconActivated(QSystemTrayIcon::ActivationReason reason);

    void onModeChanged(int idx);
    void onCameraSelectionChanged(int index);
    void onMicSelectionChanged(int index);
    void onScreenSelectionChanged(int index);
    void onWindowSelectionChanged(int index);
    void onQualityChanged();
    void onDevicesChanged();

    void capturePhoto();
    void startRecording();          // handles countdown, then beginRecording()
    void stopRecording();           // also cancels a running countdown
    void toggleRecording();
    void updateRecordTime();
    void onCountdownTick();
    void onHealthTick();

    void onRecorderStateChanged(QMediaRecorder::RecorderState state);
    void onRecorderError(QMediaRecorder::Error error, const QString &errorString);

    void applyPreset(int index);
    void chooseOutputFolder();
    void openOutputFolder();
    void revealLastRecording();
    void toggleFullscreenPreview();
    void quitApplication();
    void showShortcuts();
    void showAbout();

    // ---- OBS-style additions ----
    void openSettings(int tab = 0);
    void openSystemCheck();
    void applyRecommendedSettings(QSize resolution, int fps);
    void refreshWindows();
    void resetLayout();
    void applyIcons();
    void onSceneClicked(QListWidgetItem *item);
    void onSceneRenamed(QListWidgetItem *item);
    void addScene();
    void removeScene();
    void showSceneMenu(const QPoint &pos);
    void toggleMicMute();
    void pauseResumeRecording();
    void applyPreviewBackground();
    void onPreviewFrame(const QVideoFrame &frame);
    void updateStats();
    void openRecordingManager();
    void exportSettingsFile();
    void importSettingsFile();
    void addMarker();
    void updateFxFromUi();

private:
    // ---- construction helpers ----
    void createTrayIcon();
    void createMenus();
    void createStatusWidgets();
    void refreshDevices();
    void loadSettings();
    void saveSettings();
    QAction *makeAction(QMenu *menu, const QString &text,
                        const QKeySequence &key = QKeySequence(), bool checkable = false);

    // ---- capture pipeline ----
    void setupAudioFromSelection();
    void setupCameraMode();
    void setupScreenMode();
    void setupCamScreenMode();          // Screen + camera bubble (PiP)
    void setupWindowMode();             // Capture one application window
    void setupAudioMode();              // Audio-only recording
    void releaseWindowCapture();
    void releaseAllVideoSources();
    void updateFpsOptions();            // greys out frame rates the source cannot deliver
    void updateSourceEnabling();        // per-mode enabling of the source combos
    void updateExportSummary();
    void setupFeatureDocks();           // tracking, guides, camera controls, stats
    void updateCameraControls();
    void loadExtraPrefs();              // behaviour / hotkey preferences
    void saveExtraPrefs() const;
    void applyHotkeys();
    void applyBehavior();               // start-with-Windows etc.

    // ---- video effects (background replacement, filters) ----
    void setupFxDocks();
    void setupCameraFx(int cameraIndex);
    void releaseFx();
    FxSettings collectFxSettings() const;
    void loadFxPrefs();
    void saveFxPrefs() const;
    bool fxWanted() const;

    // ---- compatibility screen capture / DirectShow cameras / restart ----
    void setupCaptureEngines();
    void setupScreenGrab(int screenIndex);
    void releaseGrab();
    GrabOptions grabOptionsFromPrefs() const;
    void applyCaptureOptions();
    void setupCameraDshow(int dshowIndex);
    void rebuildCameraCombo();
    void refreshDshowCameras();
    void onDshowListed(const QStringList &names);
    void restartApplication();
    void setupStudio();                 // Studio modules, hub, dock and menu
    qint64 recordedMs() const;          // recording time without paused periods
    GeneralPrefs currentGeneral() const;

    // ---- scenes ----
    struct Scene {
        QString name;
        int     mode = 0;
        QString camera, mic, window;
        int     screen = 0;
        QSize   res = QSize(1920, 1080);
        int     fps = 30;
        int     bitrate = 0;
        int     pipPos = 0, pipSize = 25, pipShape = 0;
        bool    pipShow = true;
    };
    Scene captureScene(const QString &name) const;
    void  applyScene(int row);
    void  loadScenes();
    void  saveScenes() const;
    void  populateScenesList();
    void startCameraWithBestFormat(QCamera *cam, const QCameraDevice &dev,
                                   QSize target, int fps);
    QCameraFormat pickCameraFormat(const QCameraDevice &dev, QSize target, int fps) const;
    QSize sourceSize() const;
    int   recommendedBitrate(QSize size, int fps) const;

    // ---- recording ----
    void beginRecording();
    void cancelCountdown();
    void finalizeRecording();
    bool stopRecordingAndWait(int timeoutMs);
    bool hasCaptureSource() const;

    // ---- PiP ----
    void updatePipOverlayGeometry();    // embedded PiP overlay
    void showFloatingPip();

    // ---- UI helpers ----
    QString outputDir() const;
    QString buildOutputFileName(const QString &prefix, const QString &ext);
    void setUiRecordingState(bool recording);
    void updateStatusText();
    void toast(const QString &message, const QColor &accent,
               const QString &revealPath = QString());
    QIcon trayIconFor(bool recording) const;

private:
    Ui::CameraMainWindow *ui = nullptr;

    // Main recording session
    QMediaRecorder       *mediaRecorder      = nullptr;
    QCamera              *camera             = nullptr;
    QScreenCapture       *screenCapture      = nullptr;
    QWindowCapture       *windowCapture      = nullptr;
    QImageCapture        *imageCapture       = nullptr;
    QAudioInput          *audioInput         = nullptr;
    QMediaCaptureSession  captureSession;

    // Separate session for PiP camera preview
    QMediaCaptureSession  pipSession;
    QVideoWidget         *pipVideoWidget     = nullptr;   // embedded PiP
    PipFloatWindow       *pipFloatWindow     = nullptr;   // floating PiP

    // Hot-plug detection
    QMediaDevices        *mediaDevices       = nullptr;

    // Overlays (animated, non-blocking feedback)
    OverlayWindow        *toastOverlay       = nullptr;
    OverlayWindow        *countdownOverlay   = nullptr;
    OverlayWindow        *flashOverlay       = nullptr;

    // Timers
    QTimer       *recordTimer    = nullptr;   // 250 ms: clock + blinking REC dot
    QTimer       *healthTimer    = nullptr;   // 2 s: file size + free disk space
    QTimer       *countdownTimer = nullptr;   // 1 s
    QElapsedTimer elapsed;

    // State
    bool    isRecording        = false;
    bool    countdownActive    = false;
    bool    recordingFailed    = false;
    bool    lowDiskWarned      = false;
    bool    windowHiddenForRec = false;
    bool    forceQuit          = false;
    bool    initialized        = false;
    bool    shownOnce          = false;
    bool    pipWanted          = true;
    int     countdownRemaining = 0;
    int     countdownSeconds   = 3;
    int     audioKbps          = 192;
    int     micVolume          = 80;        // percent
    bool    hideWhileRecording = true;
    bool    micMuted           = false;
    int     autoStopMinutes    = 0;              // 0 = off
    GeneralPrefs prefsExtra;                     // behaviour, naming and hotkey preferences
    int     markerCount        = 0;
    VideoFxPipeline *fxPipeline    = nullptr;
    bool    fxActive           = false;          // camera currently runs through the effects pipeline
    QImage  lastFxImage;
    ScreenGrabPipeline *grabPipeline = nullptr;
    bool    grabActive         = false;          // screen is captured by the compatibility engine
    DirectShowCamera *dshowCam = nullptr;
    QStringList dshowCameras;                    // DirectShow-only cameras (NVIDIA Broadcast, OBS Virtual Camera...)
    QString ffmpegExe;
    QAction *actClickFx        = nullptr;
    StudioHub *studioHub       = nullptr;
    QDockWidget *dockStudio    = nullptr;
    QAction *actHalo           = nullptr;
    QColor  fxColor            = QColor("#1E88E5");
    QString fxImagePath;
    bool    settingsImported   = false;          // an imported file must not be overwritten on exit
    FaceTracker    *faceTracker    = nullptr;
    PreviewOverlay *previewOverlay = nullptr;
    SystemStats     sysStats;
    QTimer         *statsTimer     = nullptr;
    QElapsedTimer   previewClock;
    int             previewFrames  = 0;
    qint64          lastStatSize   = -1;
    QPointer<QCamera> camControlsFor;
    QActionGroup   *autoStopGroup  = nullptr;
    bool    isPaused           = false;
    qint64  pausedTotalMs      = 0;
    QElapsedTimer pauseClock;
    QString filePrefix;                     // empty = automatic
    ExportProfile exportProfile;
    AudioLevelMonitor *levelMonitor = nullptr;
    QByteArray defaultDockState;
    QList<Scene> scenes;
    int     activeScene = -1;
    QString customOutputDir;
    QString lastRecordingPath;
    QString revealPath;

    // Tray
    QSystemTrayIcon *trayIcon    = nullptr;
    QMenu           *trayMenu    = nullptr;
    QAction         *actionShow  = nullptr;
    QAction         *actionStart = nullptr;
    QAction         *actionStop  = nullptr;
    QAction         *actionQuit  = nullptr;

    // Menu actions
    QAction      *actToggleRecord = nullptr;
    QAction      *actPhoto        = nullptr;
    QAction      *actPause        = nullptr;
    QAction      *actMarker       = nullptr;
    QAction      *actHideWindow   = nullptr;
    QAction      *actFullscreen   = nullptr;
    QAction      *actOnTop        = nullptr;
    QActionGroup *presetGroup     = nullptr;
    QActionGroup *countdownGroup  = nullptr;
    QActionGroup *audioGroup      = nullptr;
    QActionGroup *themeGroup      = nullptr;

    // Status bar
    QLabel  *statusLabel = nullptr;
    QLabel  *sizeLabel   = nullptr;
    QLabel  *diskLabel   = nullptr;
    QLabel  *micLabel    = nullptr;
    QSlider *micSlider   = nullptr;

    QList<QCameraDevice> cameraDevices;
    QList<QAudioDevice>  audioDevices;
    QList<QScreen*>      screenList;
    QList<QCapturableWindow> windowList;
};

#endif // CAMERA_MAINWINDOW_H
