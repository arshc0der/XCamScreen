QT       += core gui multimedia multimediawidgets svg

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++17

VERSION = 3.0.0
QMAKE_TARGET_PRODUCT     = XCamScreen
QMAKE_TARGET_DESCRIPTION = Camera and Screen Recorder

# You can make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

SOURCES += \
    main.cpp \
    camera_mainwindow.cpp \
    pip_float_window.cpp \
    overlay_window.cpp \
    theme.cpp \
    export_profile.cpp \
    audio_meter.cpp \
    settings_dialog.cpp \
    system_check_dialog.cpp

HEADERS += \
    camera_mainwindow.h \
    pip_float_window.h \
    overlay_window.h \
    theme.h \
    export_profile.h \
    audio_meter.h \
    settings_dialog.h \
    system_check_dialog.h

FORMS += \
    camera_mainwindow.ui \
    pip_float_window.ui

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target

RESOURCES += \
    res.qrc
    RC_ICONS = logo.ico
