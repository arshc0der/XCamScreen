# Advanced Audio Studio - separate mic + system tracks, meters, noise gate, silence detection, muxing
HEADERS += $$PWD/audio_module.h
SOURCES += $$PWD/audio_module.cpp
DEFINES += XCAM_MODULE_AUDIO
win32: LIBS += -lole32 -loleaut32 -luuid
