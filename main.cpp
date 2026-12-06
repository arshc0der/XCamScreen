#include "camera_mainwindow.h"
#include "theme.h"

#include <QApplication>
#include <QIcon>
#include <QSettings>

int main(int argc, char *argv[])
{
    QCoreApplication::setOrganizationName("XCamScreen");
    QCoreApplication::setApplicationName("XCamScreen");
    QCoreApplication::setApplicationVersion("3.0.0");

    // Hardware encoding preference (saved by the main window). Must be set
    // before Qt Multimedia creates its encoder. If a GPU encoder ever fails,
    // the app switches this off automatically for the next launch.
    {
        QSettings settings;
        const bool hardware = settings.value("recording/hardware", true).toBool();
        if (!hardware)
            qputenv("QT_FFMPEG_ENCODING_HW_DEVICE_TYPES", "");
    }

    QApplication a(argc, argv);
    a.setWindowIcon(QIcon(":/res/logo.png"));

    // Dark (black) / light (white) theme - restores the user's last choice
    ThemeManager::instance().init();

    CameraMainWindow w;
    w.show();
    return a.exec();
}
