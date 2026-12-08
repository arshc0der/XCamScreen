#include "camera_mainwindow.h"
#include "theme.h"

#include <QApplication>
#include <QIcon>
#include <QSettings>
#include <QSystemTrayIcon>

int main(int argc, char *argv[])
{
    QCoreApplication::setOrganizationName("XCamScreen");
    QCoreApplication::setApplicationName("XCamScreen");
    QCoreApplication::setApplicationVersion("4.2.0");

    // Hardware (GPU) video encoding preference. It must be set before Qt Multimedia creates
    // its encoder, so changing it in the app restarts the app.
    //
    // NOTE: the value must NOT be empty. On Windows an environment variable set to "" is
    // *deleted*, which silently left GPU encoding switched on (reported on an RTX 5090: broken
    // frames, the toggle "did nothing"). "," means "an empty list of hardware encoders".
    {
        QSettings settings;
        const bool hardware = settings.value("recording/hardware", false).toBool();   // default: software (safe)
        if (!hardware) {
            qputenv("QT_FFMPEG_ENCODING_HW_DEVICE_TYPES", ",");
            qputenv("QT_DISABLE_HW_TEXTURES_CONVERSION", "1");
        }
    }

    QApplication a(argc, argv);
    a.setWindowIcon(QIcon(":/res/logo.png"));

    // Dark (black) / light (white) theme - restores the user's last choice
    ThemeManager::instance().init();

    CameraMainWindow w;
    // "--minimized" (used by Start-with-Windows) keeps the app in the tray
    const bool startHidden = a.arguments().contains("--minimized") && QSystemTrayIcon::isSystemTrayAvailable();
    if (!startHidden)
        w.show();
    return a.exec();
}
