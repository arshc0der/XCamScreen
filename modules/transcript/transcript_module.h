// ======================= transcript_module.h =======================
// Transcript & Subtitle Studio. Everything runs on your PC (privacy first, AI is optional):
//   * Transcribe with whisper.cpp (whisper-cli.exe + a ggml model that YOU download) - or import any .srt
//   * Edit the text and timing, mark spoken sections for deletion
//   * Export SRT / VTT / TXT, chapters (pause based), burn subtitles into the video (themes + position)
//   * Render a cut video without the deleted sections (FFmpeg)
#ifndef TRANSCRIPT_MODULE_H
#define TRANSCRIPT_MODULE_H

#include "../core/studio_core.h"

struct TranscriptSegment
{
    double start = 0, end = 0;
    QString text;
    bool deleted = false;
};

QList<TranscriptSegment> parseSrt(const QString &srt);
QString toSrt(const QList<TranscriptSegment> &s);
QString toVtt(const QList<TranscriptSegment> &s);
QString toTxt(const QList<TranscriptSegment> &s);
QString chaptersFrom(const QList<TranscriptSegment> &s, double minGapSeconds);
QString buildCutFilter(const QList<TranscriptSegment> &segments, double totalSeconds, bool hasAudio, int *keptCount = nullptr);
QString escapeFilterPath(const QString &path);

class TranscriptModule : public IStudioModule
{
    Q_OBJECT
public:
    QString id() const override      { return "transcript"; }
    QString title() const override   { return "AI Transcript and Subtitles"; }
    QString tagline() const override { return "Offline transcripts, editable subtitles, chapters and transcript-based cutting."; }
    QString section() const override { return "AI Studio"; }
    QColor  accent() const override  { return QColor("#19B6F2"); }
    QString iconPath() const override { return ":/res/anim/transcript.svg"; }
    QList<LayerAnim> animation() const override;
    QWidget *createWindow() override;
};

#endif // TRANSCRIPT_MODULE_H
