// ======================= system_check_dialog.cpp =======================
#include "system_check_dialog.h"
#include "export_profile.h"
#include "theme.h"

#include <QApplication>
#include <QAudioDevice>
#include <QCameraDevice>
#include <QCameraFormat>
#include <QClipboard>
#include <QFile>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMap>
#include <QPair>
#include <QMediaCaptureSession>
#include <QMediaDevices>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
#include <QScreenCapture>
#include <QSettings>
#include <QSysInfo>
#include <QTextBrowser>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>
#include <QVideoSink>
#include <algorithm>

#ifdef Q_OS_WIN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#endif

namespace {
QString sizeStr(qint64 bytes)
{
    return QString::number(double(bytes) / (1024.0 * 1024.0 * 1024.0), 'f', 1) + " GB";
}
QString esc(const QString &s) { return s.toHtmlEscaped(); }
} // namespace

// ---------------------------------------------------------------
// Hardware probes (best effort - every probe may come back empty)
// ---------------------------------------------------------------
QString SystemCheckDialog::cpuName()
{
#ifdef Q_OS_WIN
    QSettings reg("HKEY_LOCAL_MACHINE\\HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                  QSettings::NativeFormat);
    const QString n = reg.value("ProcessorNameString").toString().trimmed();
    if (!n.isEmpty())
        return n;
#elif defined(Q_OS_LINUX)
    QFile f("/proc/cpuinfo");
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        while (!f.atEnd()) {
            const QByteArray line = f.readLine();
            if (line.startsWith("model name")) {
                const int c = line.indexOf(':');
                if (c > 0)
                    return QString::fromUtf8(line.mid(c + 1)).trimmed();
            }
        }
    }
#endif
    return QSysInfo::currentCpuArchitecture();
}

QString SystemCheckDialog::gpuNames()
{
#ifdef Q_OS_WIN
    QStringList names;
    for (int i = 0; i < 10; ++i) {
        const QString key = QString("HKEY_LOCAL_MACHINE\\SYSTEM\\CurrentControlSet\\Control\\Class\\"
                                    "{4d36e968-e325-11cd-be10-08002be10318}\\%1")
                                .arg(i, 4, 10, QChar('0'));
        QSettings reg(key, QSettings::NativeFormat);
        const QString d = reg.value("DriverDesc").toString().trimmed();
        if (!d.isEmpty() && !names.contains(d))
            names << d;
    }
    if (!names.isEmpty())
        return names.join(", ");
#endif
    return QString();
}

qint64 SystemCheckDialog::totalRamBytes()
{
#ifdef Q_OS_WIN
    MEMORYSTATUSEX ms;
    ms.dwLength = sizeof(ms);
    if (GlobalMemoryStatusEx(&ms))
        return qint64(ms.ullTotalPhys);
#elif defined(Q_OS_LINUX)
    QFile f("/proc/meminfo");
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        while (!f.atEnd()) {
            const QByteArray line = f.readLine();
            if (line.startsWith("MemTotal:")) {
                const QList<QByteArray> parts = line.simplified().split(' ');
                if (parts.size() >= 2)
                    return parts.at(1).toLongLong() * 1024;
            }
        }
    }
#endif
    return 0;
}

// ---------------------------------------------------------------
// Dialog
// ---------------------------------------------------------------
SystemCheckDialog::SystemCheckDialog(int screenIndex, QWidget *parent)
    : QDialog(parent), m_screenIndex(screenIndex)
{
    setWindowTitle("System Check");
    setWindowIcon(ThemeManager::icon("system"));
    resize(760, 640);

    m_report = new QTextBrowser;
    m_report->setOpenLinks(false);

    m_progress = new QProgressBar;
    m_progress->setRange(0, 100);
    m_progress->setValue(0);
    m_progress->setTextVisible(false);
    m_progress->setFixedHeight(8);
    m_progress->hide();

    m_recommend = new QLabel;
    m_recommend->setWordWrap(true);
    m_recommend->setStyleSheet("font-weight: 600;");

    m_benchBtn = new QPushButton(ThemeManager::icon("fps"), "Run capture benchmark (3 s)");
    m_applyBtn = new QPushButton(ThemeManager::icon("check") , "Apply recommended settings");
    auto *copyBtn  = new QPushButton(ThemeManager::icon("export"), "Copy report");
    auto *closeBtn = new QPushButton("Close");
    connect(m_benchBtn, &QPushButton::clicked, this, &SystemCheckDialog::runBenchmark);
    connect(copyBtn,    &QPushButton::clicked, this, &SystemCheckDialog::copyReport);
    connect(closeBtn,   &QPushButton::clicked, this, &QDialog::accept);
    connect(m_applyBtn, &QPushButton::clicked, this, [this]{
        emit applyRecommended(m_recRes, m_recFps);
        accept();
    });

    auto *row = new QHBoxLayout;
    row->addWidget(m_benchBtn);
    row->addWidget(m_applyBtn);
    row->addStretch(1);
    row->addWidget(copyBtn);
    row->addWidget(closeBtn);

    auto *root = new QVBoxLayout(this);
    root->addWidget(m_report, 1);
    root->addWidget(m_progress);
    root->addWidget(m_recommend);
    root->addLayout(row);

    m_benchTimer = new QTimer(this);
    m_benchTimer->setInterval(100);
    connect(m_benchTimer, &QTimer::timeout, this, &SystemCheckDialog::onBenchTick);

    buildReport();
}

SystemCheckDialog::~SystemCheckDialog()
{
    if (m_benchTimer) m_benchTimer->stop();
    if (m_cap) m_cap->stop();
}

// ---------------------------------------------------------------
// Recommendation (heuristic - clearly an estimate)
// ---------------------------------------------------------------
void SystemCheckDialog::computeRecommendation()
{
    const int cores = QThread::idealThreadCount();
    const QList<QScreen *> screens = QGuiApplication::screens();
    QScreen *scr = (m_screenIndex >= 0 && m_screenIndex < screens.size())
                       ? screens.at(m_screenIndex) : QGuiApplication::primaryScreen();

    QSize native(1920, 1080);
    double refresh = 60.0;
    if (scr) {
        native = QSize(qRound(scr->size().width()  * scr->devicePixelRatio()),
                       qRound(scr->size().height() * scr->devicePixelRatio()));
        refresh = scr->refreshRate();
    }

    // CPU tier -> resolution
    QSize res;
    if      (cores >= 12) res = QSize(3840, 2160);
    else if (cores >= 8)  res = QSize(2560, 1440);
    else if (cores >= 4)  res = QSize(1920, 1080);
    else                  res = QSize(1280, 720);

    // Never record above the display's own resolution
    if (res.width() > native.width() || res.height() > native.height())
        res = native;

    // Only offer 60 fps when the display can show it and the machine is not weak
    int fps = (refresh >= 59.0 && cores >= 4) ? 60 : 30;
    if (res.width() >= 3840 && cores < 16)
        fps = 30;                                         // 4K60 is heavy

    // A real measurement beats a guess
    if (m_measuredFps > 0.0) {
        if (m_measuredFps < 25.0)       { fps = 24; res = QSize(1280, 720); }
        else if (m_measuredFps < 50.0)  { fps = 30; }
    }

    m_recRes = QSize(res.width() & ~1, res.height() & ~1);
    m_recFps = fps;
}

// ---------------------------------------------------------------
// Report
// ---------------------------------------------------------------
void SystemCheckDialog::buildReport()
{
    computeRecommendation();
    const auto &c = ThemeManager::instance().colors();

    auto section = [&](const QString &title) {
        return QString("<h3 style='color:%1; margin:14px 0 4px 0;'>%2</h3>").arg(c.accent.name(), title);
    };
    auto kv = [&](const QString &k, const QString &v) {
        return QString("<tr><td style='color:%1; padding-right:14px;'>%2</td><td>%3</td></tr>")
            .arg(c.textDim.name(), k, v);
    };

    QString h = QString("<body style='color:%1; background:%2;'>").arg(c.text.name(), c.panel.name());

    // ---- System ----
    h += section("System");
    h += "<table>";
    h += kv("Operating system", esc(QSysInfo::prettyProductName()));
    h += kv("CPU", esc(cpuName()));
    h += kv("Logical cores", QString::number(QThread::idealThreadCount()));
    const qint64 ram = totalRamBytes();
    h += kv("Memory", ram > 0 ? sizeStr(ram) : QString("unknown"));
    const QString gpu = gpuNames();
    h += kv("Graphics", gpu.isEmpty() ? QString("unknown") : esc(gpu));
    const bool hw = QSettings().value("recording/hardware", true).toBool();
    h += kv("Hardware encoding", hw ? "enabled in XCamScreen" : "disabled in XCamScreen");
    h += "</table>";

    // ---- Displays ----
    h += section("Displays");
    h += "<table>";
    const QList<QScreen *> screens = QGuiApplication::screens();
    for (int i = 0; i < screens.size(); ++i) {
        QScreen *s = screens.at(i);
        const QString px = QString("%1×%2").arg(qRound(s->size().width() * s->devicePixelRatio()))
                                           .arg(qRound(s->size().height() * s->devicePixelRatio()));
        const QString primaryTag = (s == QGuiApplication::primaryScreen()) ? QString(" (primary)") : QString();
        h += kv(QString("Display %1%2").arg(i + 1).arg(primaryTag),
                QString("%1 &nbsp;·&nbsp; %2 Hz &nbsp;·&nbsp; scale %3%")
                    .arg(px)
                    .arg(QString::number(s->refreshRate(), 'f', 0))
                    .arg(qRound(s->devicePixelRatio() * 100)));
    }
    h += "</table>";
    h += QString("<p style='color:%1'>Max recording frame rate for a display = its refresh rate.</p>").arg(c.textDim.name());

    // ---- Cameras ----
    h += section("Cameras");
    const auto cams = QMediaDevices::videoInputs();
    if (cams.isEmpty()) {
        h += "<p>No camera detected.</p>";
    } else {
        for (const QCameraDevice &cam : cams) {
            QMap<qint64, QPair<QSize, float>> best;          // keyed by pixel count
            for (const QCameraFormat &f : cam.videoFormats()) {
                const qint64 key = qint64(f.resolution().width()) * f.resolution().height();
                auto it = best.find(key);
                if (it == best.end())
                    best.insert(key, qMakePair(f.resolution(), f.maxFrameRate()));
                else if (f.maxFrameRate() > it.value().second)
                    it.value().second = f.maxFrameRate();
            }
            QStringList rows;
            const auto keys = best.keys();
            for (int k = keys.size() - 1; k >= 0 && rows.size() < 6; --k) {
                const auto &v = best[keys.at(k)];
                rows << QString("%1×%2 up to <b>%3 fps</b>").arg(v.first.width()).arg(v.first.height())
                                                           .arg(qRound(v.second));
            }
            const QString defTag  = cam.isDefault() ? QString(" (default)") : QString();
            const QString rowText = rows.isEmpty() ? QString("no format information") : rows.join("<br>");
            h += QString("<p><b>%1</b>%2<br>%3</p>").arg(esc(cam.description()), defTag, rowText);
        }
    }

    // ---- Microphones ----
    h += section("Microphones");
    const auto mics = QMediaDevices::audioInputs();
    if (mics.isEmpty()) {
        h += "<p>No microphone detected.</p>";
    } else {
        for (const QAudioDevice &m : mics)
        {
            const QString defTag = m.isDefault() ? QString(" (default)") : QString();
            h += QString("<div>%1%2</div>").arg(esc(m.description()), defTag);
        }
    }

    // ---- Encoders ----
    h += section("Export formats this system can encode");
    h += "<table>";
    for (auto fmt : ExportProfileUtil::videoContainers()) {
        QStringList codecs;
        for (auto v : ExportProfileUtil::videoCodecsFor(fmt))
            codecs << ExportProfileUtil::videoCodecText(v);
        h += kv(ExportProfileUtil::containerText(fmt), codecs.join(", "));
    }
    h += "</table><p style='margin-top:8px'><b>Audio-only:</b> ";
    QStringList audio;
    for (auto fmt : ExportProfileUtil::audioContainers())
        audio << ExportProfileUtil::containerText(fmt);
    h += audio.isEmpty() ? QString("none found") : audio.join(", ");
    h += "</p>";

    // ---- Benchmark ----
    h += section("Capture benchmark");
    if (m_measuredFps > 0.0)
        h += QString("<p>Display %1 delivered <b>%2 fps</b> to the recorder pipeline. "
                     "<span style='color:%3'>(An idle desktop can read lower than the real limit.)</span></p>")
                 .arg(m_screenIndex + 1).arg(QString::number(m_measuredFps, 'f', 0)).arg(c.textDim.name());
    else
        h += QString("<p style='color:%1'>Not run yet. Press <b>Run capture benchmark</b> below.</p>").arg(c.textDim.name());

    h += "</body>";
    m_report->setHtml(h);

    m_recommend->setText(QString("Recommended: %1×%2 @ %3 fps  (estimate from your CPU, display%4)")
                             .arg(m_recRes.width()).arg(m_recRes.height()).arg(m_recFps)
                             .arg(m_measuredFps > 0.0 ? " and benchmark" : ""));
}

// ---------------------------------------------------------------
// Benchmark
// ---------------------------------------------------------------
void SystemCheckDialog::runBenchmark()
{
    if (m_cap)
        return;

    const QList<QScreen *> screens = QGuiApplication::screens();
    if (m_screenIndex < 0 || m_screenIndex >= screens.size())
        return;

    m_cap  = new QScreenCapture(this);
    m_sess = new QMediaCaptureSession(this);
    m_sink = new QVideoSink(this);

    m_cap->setScreen(screens.at(m_screenIndex));
    m_sess->setScreenCapture(m_cap);
    m_sess->setVideoSink(m_sink);
    connect(m_sink, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame &){ ++m_frames; });

    m_frames = 0;
    m_tick = 0;
    m_benchBtn->setEnabled(false);
    m_benchBtn->setText("Measuring…");
    m_progress->setValue(0);
    m_progress->show();

    m_cap->start();
    m_clock.start();
    m_benchTimer->start();
}

void SystemCheckDialog::onBenchTick()
{
    ++m_tick;

    // First 0.5 s = warm-up, then measure for 2.5 s
    if (m_tick == 5) {
        m_frames = 0;
        m_clock.restart();
    }
    m_progress->setValue(qMin(100, m_tick * 100 / 30));

    if (m_tick >= 30)
        finishBenchmark();
}

void SystemCheckDialog::finishBenchmark()
{
    m_benchTimer->stop();
    const qint64 ms = qMax<qint64>(1, m_clock.elapsed());
    m_measuredFps = m_frames * 1000.0 / double(ms);

    if (m_cap) m_cap->stop();
    if (m_sess) m_sess->setScreenCapture(nullptr);
    delete m_cap;  m_cap = nullptr;
    delete m_sink; m_sink = nullptr;
    delete m_sess; m_sess = nullptr;

    m_progress->hide();
    m_benchBtn->setEnabled(true);
    m_benchBtn->setText("Run capture benchmark (3 s)");
    buildReport();
}

void SystemCheckDialog::copyReport()
{
    QApplication::clipboard()->setText(m_report->toPlainText() + "\n" + m_recommend->text());
}
