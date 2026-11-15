// ======================= camera_mainwindow.h =======================
#ifndef CAMERA_MAINWINDOW_H
#define CAMERA_MAINWINDOW_H

#include <QMainWindow>
#include <QMediaCaptureSession>
#include <QMediaRecorder>
#include <QCamera>
#include <QCameraFormat>
#include <QScreenCapture>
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

class QCloseEvent;
class QResizeEvent;
class QShowEvent;
class QLabel;
class QSlider;
class QMediaDevices;
class OverlayWindow;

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
    QAction      *actHideWindow   = nullptr;
    QAction      *actFullscreen   = nullptr;
    QAction      *actOnTop        = nullptr;
    QActionGroup *presetGroup     = nullptr;
    QActionGroup *countdownGroup  = nullptr;
    QActionGroup *audioGroup      = nullptr;

    // Status bar
    QLabel  *statusLabel = nullptr;
    QLabel  *sizeLabel   = nullptr;
    QLabel  *diskLabel   = nullptr;
    QLabel  *micLabel    = nullptr;
    QSlider *micSlider   = nullptr;

    QList<QCameraDevice> cameraDevices;
    QList<QAudioDevice>  audioDevices;
    QList<QScreen*>      screenList;
};

#endif // CAMERA_MAINWINDOW_H
