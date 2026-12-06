// ======================= export_profile.cpp =======================
#include "export_profile.h"

#include <QSettings>

namespace ExportProfileUtil {

using FF = QMediaFormat::FileFormat;
using VC = QMediaFormat::VideoCodec;
using AC = QMediaFormat::AudioCodec;

static bool isAudioOnlyContainer(FF f)
{
    switch (f) {
    case QMediaFormat::Mpeg4Audio:
    case QMediaFormat::AAC:
    case QMediaFormat::WMA:
    case QMediaFormat::MP3:
    case QMediaFormat::FLAC:
    case QMediaFormat::Wave:
        return true;
    default:
        return false;
    }
}

bool videoComboSupported(FF c, VC v, AC a)
{
    QMediaFormat f;
    f.setFileFormat(c);
    f.setVideoCodec(v);
    f.setAudioCodec(a);
    return f.isSupported(QMediaFormat::Encode);
}

bool audioComboSupported(FF c, AC a)
{
    QMediaFormat f;
    f.setFileFormat(c);
    f.setAudioCodec(a);
    return f.isSupported(QMediaFormat::Encode);
}

QList<FF> videoContainers()
{
    QList<FF> out;
    const auto all = QMediaFormat().supportedFileFormats(QMediaFormat::Encode);
    for (FF f : all) {
        if (f == QMediaFormat::UnspecifiedFormat || isAudioOnlyContainer(f) || f == QMediaFormat::Ogg)
            continue;
        if (!videoCodecsFor(f).isEmpty())
            out.append(f);
    }
    return out;
}

QList<FF> audioContainers()
{
    QList<FF> out;
    const auto all = QMediaFormat().supportedFileFormats(QMediaFormat::Encode);
    for (FF f : all) {
        if (f == QMediaFormat::UnspecifiedFormat)
            continue;
        if (!(isAudioOnlyContainer(f) || f == QMediaFormat::Ogg))
            continue;
        if (!audioCodecsFor(f, VC::Unspecified).isEmpty())
            out.append(f);
    }
    return out;
}

QList<VC> videoCodecsFor(FF container)
{
    QList<VC> out;
    const auto all = QMediaFormat().supportedVideoCodecs(QMediaFormat::Encode);
    for (VC v : all) {
        if (v == VC::Unspecified)
            continue;
        if (videoComboSupported(container, v, AC::Unspecified))
            out.append(v);
    }
    return out;
}

QList<AC> audioCodecsFor(FF container, VC video)
{
    QList<AC> out;
    const auto all = QMediaFormat().supportedAudioCodecs(QMediaFormat::Encode);
    for (AC a : all) {
        if (a == AC::Unspecified)
            continue;
        QMediaFormat f;
        f.setFileFormat(container);
        f.setVideoCodec(video);
        f.setAudioCodec(a);
        if (f.isSupported(QMediaFormat::Encode))
            out.append(a);
    }
    return out;
}

// ---------------------------------------------------------------
// Persistence
// ---------------------------------------------------------------
ExportProfile load()
{
    QSettings s;
    ExportProfile p;

    auto fileFmt = [&](const char *key, FF def) {
        return static_cast<FF>(s.value(key, int(def)).toInt());
    };

    p.videoContainer  = fileFmt("export/videoContainer", p.videoContainer);
    p.videoCodec      = static_cast<VC>(s.value("export/videoCodec", int(p.videoCodec)).toInt());
    p.videoAudioCodec = static_cast<AC>(s.value("export/videoAudioCodec", int(p.videoAudioCodec)).toInt());
    p.encodingMode    = static_cast<QMediaRecorder::EncodingMode>(
                            s.value("export/encodingMode", int(p.encodingMode)).toInt());
    p.quality         = static_cast<QMediaRecorder::Quality>(
                            s.value("export/quality", int(p.quality)).toInt());
    p.audioContainer  = fileFmt("export/audioContainer", p.audioContainer);
    p.audioCodec      = static_cast<AC>(s.value("export/audioCodec", int(p.audioCodec)).toInt());
    p.audioSampleRate = s.value("export/sampleRate", 48000).toInt();
    p.audioChannels   = qBound(1, s.value("export/channels", 2).toInt(), 2);

    // ---- validate against what this machine can encode ----
    if (!videoComboSupported(p.videoContainer, p.videoCodec, p.videoAudioCodec)) {
        // prefer the classic MP4 / H.264 / AAC
        if (videoComboSupported(QMediaFormat::MPEG4, VC::H264, AC::AAC)) {
            p.videoContainer = QMediaFormat::MPEG4;
            p.videoCodec = VC::H264;
            p.videoAudioCodec = AC::AAC;
        } else {
            const auto containers = videoContainers();
            if (!containers.isEmpty()) {
                p.videoContainer = containers.first();
                const auto vcs = videoCodecsFor(p.videoContainer);
                p.videoCodec = vcs.isEmpty() ? VC::Unspecified : vcs.first();
                const auto acs = audioCodecsFor(p.videoContainer, p.videoCodec);
                p.videoAudioCodec = acs.isEmpty() ? AC::Unspecified : acs.first();
            }
        }
    }

    if (!audioComboSupported(p.audioContainer, p.audioCodec)) {
        if (audioComboSupported(QMediaFormat::Mpeg4Audio, AC::AAC)) {
            p.audioContainer = QMediaFormat::Mpeg4Audio;
            p.audioCodec = AC::AAC;
        } else {
            const auto containers = audioContainers();
            if (!containers.isEmpty()) {
                p.audioContainer = containers.first();
                const auto acs = audioCodecsFor(p.audioContainer, VC::Unspecified);
                p.audioCodec = acs.isEmpty() ? AC::Unspecified : acs.first();
            }
        }
    }

    if (p.audioSampleRate != 44100 && p.audioSampleRate != 48000)
        p.audioSampleRate = 48000;
    return p;
}

void save(const ExportProfile &p)
{
    QSettings s;
    s.setValue("export/videoContainer",  int(p.videoContainer));
    s.setValue("export/videoCodec",      int(p.videoCodec));
    s.setValue("export/videoAudioCodec", int(p.videoAudioCodec));
    s.setValue("export/encodingMode",    int(p.encodingMode));
    s.setValue("export/quality",         int(p.quality));
    s.setValue("export/audioContainer",  int(p.audioContainer));
    s.setValue("export/audioCodec",      int(p.audioCodec));
    s.setValue("export/sampleRate",      p.audioSampleRate);
    s.setValue("export/channels",        p.audioChannels);
}

// ---------------------------------------------------------------
// Display helpers
// ---------------------------------------------------------------
QString extension(FF f)
{
    switch (f) {
    case QMediaFormat::MPEG4:      return "mp4";
    case QMediaFormat::Matroska:   return "mkv";
    case QMediaFormat::QuickTime:  return "mov";
    case QMediaFormat::WebM:       return "webm";
    case QMediaFormat::AVI:        return "avi";
    case QMediaFormat::WMV:        return "wmv";
    case QMediaFormat::Ogg:        return "ogg";
    case QMediaFormat::Mpeg4Audio: return "m4a";
    case QMediaFormat::AAC:        return "aac";
    case QMediaFormat::WMA:        return "wma";
    case QMediaFormat::MP3:        return "mp3";
    case QMediaFormat::FLAC:       return "flac";
    case QMediaFormat::Wave:       return "wav";
    default:                       return "mp4";
    }
}

QString containerText(FF f)
{
    switch (f) {
    case QMediaFormat::MPEG4:      return "MP4";
    case QMediaFormat::Matroska:   return "MKV (Matroska)";
    case QMediaFormat::QuickTime:  return "MOV (QuickTime)";
    case QMediaFormat::WebM:       return "WebM";
    case QMediaFormat::AVI:        return "AVI";
    case QMediaFormat::WMV:        return "WMV";
    case QMediaFormat::Ogg:        return "OGG";
    case QMediaFormat::Mpeg4Audio: return "M4A (AAC audio)";
    case QMediaFormat::AAC:        return "AAC (raw)";
    case QMediaFormat::WMA:        return "WMA";
    case QMediaFormat::MP3:        return "MP3";
    case QMediaFormat::FLAC:       return "FLAC (lossless)";
    case QMediaFormat::Wave:       return "WAV (uncompressed)";
    default:                       return "Unknown";
    }
}

QString videoCodecText(VC c)
{
    switch (c) {
    case VC::H264:        return "H.264 (AVC)";
    case VC::H265:        return "H.265 (HEVC)";
    case VC::VP8:         return "VP8";
    case VC::VP9:         return "VP9";
    case VC::AV1:         return "AV1";
    case VC::MPEG4:       return "MPEG-4";
    case VC::MPEG2:       return "MPEG-2";
    case VC::MPEG1:       return "MPEG-1";
    case VC::Theora:      return "Theora";
    case VC::WMV:         return "WMV";
    case VC::MotionJPEG:  return "Motion JPEG";
    default:              return "Automatic";
    }
}

QString audioCodecText(AC c)
{
    switch (c) {
    case AC::AAC:         return "AAC";
    case AC::MP3:         return "MP3";
    case AC::Opus:        return "Opus";
    case AC::Vorbis:      return "Vorbis";
    case AC::FLAC:        return "FLAC (lossless)";
    case AC::Wave:        return "PCM (WAV)";
    case AC::ALAC:        return "ALAC (lossless)";
    case AC::AC3:         return "AC-3";
    case AC::EAC3:        return "E-AC-3";
    case AC::DolbyTrueHD: return "Dolby TrueHD";
    case AC::WMA:         return "WMA";
    default:              return "Automatic";
    }
}

bool isLossless(AC c)
{
    return c == AC::FLAC || c == AC::Wave || c == AC::ALAC || c == AC::DolbyTrueHD;
}

QString summary(const ExportProfile &p)
{
    QString s = QString("%1 · %2").arg(extension(p.videoContainer).toUpper(),
                                       videoCodecText(p.videoCodec));
    if (p.videoAudioCodec != AC::Unspecified)
        s += " · " + audioCodecText(p.videoAudioCodec);
    return s;
}

QString audioSummary(const ExportProfile &p)
{
    return QString("%1 · %2").arg(extension(p.audioContainer).toUpper(),
                                  audioCodecText(p.audioCodec));
}

} // namespace ExportProfileUtil
