# Presentation Studio - PowerPoint / PDF / image slideshows with presenter tools
HEADERS += $$PWD/present_module.h $$PWD/slide_deck.h $$PWD/slideshow_window.h
SOURCES += $$PWD/present_module.cpp $$PWD/slide_deck.cpp $$PWD/slideshow_window.cpp
# PDF import needs the optional Qt PDF module (installed with Qt from the online installer)
qtHaveModule(pdf) {
    QT += pdf
    DEFINES += XCAM_HAVE_PDF
}
DEFINES += XCAM_MODULE_PRESENT
