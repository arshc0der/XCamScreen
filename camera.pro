QT       += core gui multimedia multimediawidgets svg

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++17

win32: LIBS += -ldwmapi

# ---------------------------------------------------------------
# OPTIONAL: real face detection with OpenCV (Haar cascade).
# Without this the built-in colour tracker is used. To enable, pass e.g.
#   qmake OPENCV_DIR=C:/opencv/build OPENCV_LIBS="-lopencv_world4100"
# and copy haarcascade_frontalface_default.xml (from OpenCV's data/haarcascades)
# next to the .exe.
# ---------------------------------------------------------------
!isEmpty(OPENCV_DIR) {
    DEFINES += XCAM_HAVE_OPENCV
    INCLUDEPATH += $$OPENCV_DIR/include
    LIBS += -L$$OPENCV_DIR/lib $$OPENCV_LIBS
}

VERSION = 4.2.0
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
    system_check_dialog.cpp \
    system_stats.cpp \
    face_tracker.cpp \
    preview_overlay.cpp \
    recordings_dialog.cpp \
    video_fx.cpp \
    screen_grab.cpp \
    dshow_camera.cpp

HEADERS += \
    camera_mainwindow.h \
    pip_float_window.h \
    overlay_window.h \
    theme.h \
    export_profile.h \
    audio_meter.h \
    settings_dialog.h \
    system_check_dialog.h \
    system_stats.h \
    face_tracker.h \
    preview_overlay.h \
    recordings_dialog.h \
    video_fx.h \
    screen_grab.h \
    dshow_camera.h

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
