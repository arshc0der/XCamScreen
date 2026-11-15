#include "camera_mainwindow.h"

#include <QApplication>
#include <QIcon>
#include <QPalette>
#include <QSettings>

// Dark palette + a small global stylesheet for menus / tooltips / status bar.
// (Buttons, combo boxes and check boxes are styled inside the .ui file.)
static void applyTheme()
{
    qApp->setStyle("Fusion");

    QPalette palette;
    palette.setColor(QPalette::Window,          QColor("#121C26"));
    palette.setColor(QPalette::WindowText,      QColor("#E6E6E6"));
    palette.setColor(QPalette::Base,            QColor("#1E1E1E"));
    palette.setColor(QPalette::AlternateBase,   QColor("#121212"));
    palette.setColor(QPalette::Text,            QColor("#E6E6E6"));
    palette.setColor(QPalette::PlaceholderText, QColor("#888888"));
    palette.setColor(QPalette::Button,          QColor("#2A2D33"));
    palette.setColor(QPalette::ButtonText,      QColor("#E6E6E6"));
    palette.setColor(QPalette::ToolTipBase,     QColor("#232529"));
    palette.setColor(QPalette::ToolTipText,     QColor("#E6E6E6"));
    palette.setColor(QPalette::Highlight,       QColor("#4A90E2"));
    palette.setColor(QPalette::HighlightedText, QColor("#FFFFFF"));
    qApp->setPalette(palette);

    qApp->setStyleSheet(R"(
        QToolTip {
            background-color: #232529; color: #E6E6E6;
            border: 1px solid #4A90E2; border-radius: 6px; padding: 6px 8px;
        }
        QMenuBar { background-color: #121C26; color: #E6E6E6; }
        QMenuBar::item { padding: 5px 10px; background: transparent; border-radius: 4px; }
        QMenuBar::item:selected { background-color: #2A2D33; }
        QMenu {
            background-color: #232529; color: #E6E6E6;
            border: 1px solid #3A3F45; border-radius: 8px; padding: 6px;
        }
        QMenu::item { padding: 6px 30px 6px 24px; border-radius: 4px; }
        QMenu::item:selected { background-color: #4A90E2; color: #FFFFFF; }
        QMenu::item:disabled { color: #6F7074; }
        QMenu::separator { height: 1px; background: #3A3F45; margin: 6px 8px; }
        QStatusBar { background-color: #0E151C; color: #9AA4AE; }
        QStatusBar::item { border: none; }
        QSlider#micVolumeSlider::groove:horizontal {
            height: 4px; background: #3A3F45; border-radius: 2px;
        }
        QSlider#micVolumeSlider::sub-page:horizontal {
            background: #4A90E2; border-radius: 2px;
        }
        QSlider#micVolumeSlider::handle:horizontal {
            background: #FFFFFF; width: 12px; margin: -5px 0; border-radius: 6px;
        }
        QMessageBox, QInputDialog { background-color: #1E2228; }
    )");
}

int main(int argc, char *argv[])
{
    QCoreApplication::setOrganizationName("XCamScreen");
    QCoreApplication::setApplicationName("XCamScreen");
    QCoreApplication::setApplicationVersion("2.0.0");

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
    applyTheme();

    CameraMainWindow w;
    w.show();
    return a.exec();
}
