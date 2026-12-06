// ======================= system_check_dialog.h =======================
// "What can this computer do?" - hardware, displays, cameras, encoders,
// a real screen-capture benchmark and recommended recording settings.
#ifndef SYSTEM_CHECK_DIALOG_H
#define SYSTEM_CHECK_DIALOG_H

#include <QDialog>
#include <QElapsedTimer>
#include <QSize>

class QTextBrowser;
class QPushButton;
class QProgressBar;
class QLabel;
class QTimer;
class QScreenCapture;
class QMediaCaptureSession;
class QVideoSink;

class SystemCheckDialog : public QDialog
{
    Q_OBJECT
public:
    explicit SystemCheckDialog(int screenIndex, QWidget *parent = nullptr);
    ~SystemCheckDialog() override;

signals:
    // resolution is always valid; fps is one of the standard rates (24/30/60)
    void applyRecommended(QSize resolution, int fps);

private slots:
    void runBenchmark();
    void onBenchTick();
    void copyReport();

private:
    void buildReport();
    void finishBenchmark();
    void computeRecommendation();

    static QString cpuName();
    static QString gpuNames();
    static qint64  totalRamBytes();

    int           m_screenIndex = 0;
    QTextBrowser *m_report  = nullptr;
    QPushButton  *m_benchBtn = nullptr;
    QPushButton  *m_applyBtn = nullptr;
    QProgressBar *m_progress = nullptr;
    QLabel       *m_recommend = nullptr;

    // benchmark state
    QScreenCapture       *m_cap  = nullptr;
    QMediaCaptureSession *m_sess = nullptr;
    QVideoSink           *m_sink = nullptr;
    QTimer               *m_benchTimer = nullptr;
    QElapsedTimer         m_clock;
    int                   m_tick = 0;
    int                   m_frames = 0;
    double                m_measuredFps = -1.0;

    QSize m_recRes = QSize(1920, 1080);
    int   m_recFps = 30;
};

#endif // SYSTEM_CHECK_DIALOG_H
