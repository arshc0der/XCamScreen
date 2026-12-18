// ======================= editor_module.h =======================
// Video Editor Studio (non-destructive: the project only REFERENCES your files).
//   timeline  : clips in order, trim in/out, split, reorder, remove, crop
//   extras    : titles / captions, .srt subtitles, background music with volume, crossfade transitions
//   export    : MP4 / MKV / WebM, resolution, frame rate, bitrate  (FFmpeg)
//   safety    : autosave + recovery, project files, screenshot extraction
#ifndef EDITOR_MODULE_H
#define EDITOR_MODULE_H

#include "../core/studio_core.h"

#include <QColor>
#include <QList>
#include <QSize>
#include <QString>
#include <QWidget>

struct EditClip
{
    QString path;
    double  duration = 0;          // of the source file
    double  in = 0, out = 0;       // trim (seconds in the source)
    bool    hasAudio = true;
    QSize   size;                  // source size
    bool    crop = false;
    int     cropX = 0, cropY = 0, cropW = 0, cropH = 0;
    double  length() const { return qMax(0.0, out - in); }
};

struct EditTitle
{
    QString text = "Title";
    double  start = 0.0, duration = 3.0;
    int     position = 0;          // 0 bottom, 1 middle, 2 top
    int     size = 48;
    QColor  color = QColor("#FFFFFF");
};

struct EditProject
{
    QList<EditClip>  clips;
    QList<EditTitle> titles;
    QString music;
    int     musicVolume = 30;      // percent
    QString srt;
    double  fade = 0.0;            // crossfade seconds (0 = hard cut)

    double totalSeconds() const;
};

struct ExportOptions
{
    QString container = "mp4";     // mp4 / mkv / webm
    QSize   size;                  // invalid = same as the first clip
    int     fps = 30;
    int     bitrateKbps = 0;       // 0 = automatic quality
};

// Builds the complete FFmpeg command (inputs + filter script). Returns false and sets `error` on problems.
bool buildEditExport(const EditProject &p, const ExportOptions &o, const QString &ffmpeg, const QString &outFile,
                     QStringList *args, QString *error);

class EditorModule : public IStudioModule
{
    Q_OBJECT
public:
    QString id() const override      { return "editor"; }
    QString title() const override   { return "Video Editor Studio"; }
    QString tagline() const override { return "Trim, split, join, add titles and music, then export - non-destructively."; }
    QString section() const override { return "Editor"; }
    QColor  accent() const override  { return QColor("#6C7BFF"); }
    QString iconPath() const override { return ":/res/anim/editor.svg"; }
    QList<LayerAnim> animation() const override;
    QWidget *createWindow() override;
};

#endif // EDITOR_MODULE_H
