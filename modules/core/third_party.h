// ======================= third_party.h =======================
// Finds the optional external tools that Studio modules use. Drop the files into the
// `thirdparty/` folder of the project (or next to the .exe) - no settings needed:
//
//   thirdparty/ffmpeg/    ffmpeg.exe                       (any sub-folder layout is fine, e.g. bin/)
//   thirdparty/whisper/   whisper-cli.exe + ggml-base.bin  (offline transcription)
//   thirdparty/rnnoise/   *.rnnn                           (better microphone noise reduction)
//   thirdparty/opencv/    haarcascade_frontalface_default.xml  (only if built with OpenCV)
//
// The `thirdparty` folder is searched next to the program and in the parent folders, so it
// also works straight from Qt Creator's build folder.
#ifndef THIRD_PARTY_H
#define THIRD_PARTY_H

#include <QList>
#include <QString>
#include <QStringList>

namespace ThirdParty {

struct Item
{
    QString name;
    bool    found = false;
    bool    optional = false;
    QString path;          // where it was found (empty if not)
    QString hint;          // where to put / get it
};

QString thirdPartyDir();                    // first existing `thirdparty` folder ("" if none)
QString thirdPartyDirOrCreate();            // creates <exe folder>/thirdparty when missing

QString ffmpeg();
QString whisperExe();
QString whisperModel();
QString rnnoiseModel();
QString haarCascade();

QList<Item> report();                       // everything above + PowerPoint / Qt PDF / system audio

} // namespace ThirdParty

#endif // THIRD_PARTY_H
