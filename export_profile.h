// ======================= export_profile.h =======================
// What the recorder writes: container, codecs, quality, audio format.
// All lists are probed from Qt at run time, so only formats this machine
// can really encode are ever offered.
#ifndef EXPORT_PROFILE_H
#define EXPORT_PROFILE_H

#include <QList>
#include <QMediaFormat>
#include <QMediaRecorder>
#include <QString>

struct ExportProfile
{
    // ---- video recording ----
    QMediaFormat::FileFormat     videoContainer  = QMediaFormat::MPEG4;
    QMediaFormat::VideoCodec     videoCodec      = QMediaFormat::VideoCodec::H264;
    QMediaFormat::AudioCodec     videoAudioCodec = QMediaFormat::AudioCodec::AAC;
    QMediaRecorder::EncodingMode encodingMode    = QMediaRecorder::AverageBitRateEncoding;
    QMediaRecorder::Quality      quality         = QMediaRecorder::HighQuality;   // constant-quality mode

    // ---- audio-only recording ----
    QMediaFormat::FileFormat     audioContainer  = QMediaFormat::Mpeg4Audio;
    QMediaFormat::AudioCodec     audioCodec      = QMediaFormat::AudioCodec::AAC;

    // ---- audio parameters (both kinds) ----
    int audioSampleRate = 48000;
    int audioChannels   = 2;
};

namespace ExportProfileUtil {

// Encodable on this machine
QList<QMediaFormat::FileFormat> videoContainers();
QList<QMediaFormat::FileFormat> audioContainers();
QList<QMediaFormat::VideoCodec> videoCodecsFor(QMediaFormat::FileFormat container);
QList<QMediaFormat::AudioCodec> audioCodecsFor(QMediaFormat::FileFormat container,
                                               QMediaFormat::VideoCodec video);

bool videoComboSupported(QMediaFormat::FileFormat c, QMediaFormat::VideoCodec v,
                         QMediaFormat::AudioCodec a);
bool audioComboSupported(QMediaFormat::FileFormat c, QMediaFormat::AudioCodec a);

// Loaded from QSettings and validated against what this machine can encode.
ExportProfile load();
void          save(const ExportProfile &p);

// Display helpers
QString extension(QMediaFormat::FileFormat f);
QString containerText(QMediaFormat::FileFormat f);
QString videoCodecText(QMediaFormat::VideoCodec c);
QString audioCodecText(QMediaFormat::AudioCodec c);
bool    isLossless(QMediaFormat::AudioCodec c);
QString summary(const ExportProfile &p);          // "MP4 · H.264 · AAC"
QString audioSummary(const ExportProfile &p);     // "M4A · AAC"

} // namespace ExportProfileUtil

#endif // EXPORT_PROFILE_H
