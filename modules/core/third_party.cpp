// ======================= third_party.cpp =======================
#include "third_party.h"
#include "studio_core.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QStandardPaths>

namespace ThirdParty {

namespace {

// the program folder and its parents (Qt Creator builds in <project>/build/<kit>/debug)
QStringList roots()
{
    QStringList r;
    QDir d(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 9; ++i) {
        r << d.absolutePath();
        if (!d.cdUp())
            break;
    }
    return r;
}

// first file matching one of the name filters inside thirdparty/<sub> (up to 3 folder levels deep)
QStringList findAll(const QString &sub, const QStringList &filters)
{
    QStringList found;
    for (const QString &root : roots()) {
        const QString base = root + "/thirdparty/" + sub;
        if (!QFileInfo(base).isDir())
            continue;
        QDirIterator it(base, filters, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString f = it.next();
            if (f.mid(base.size()).count('/') <= 4)
                found << QDir::cleanPath(f);
        }
        if (!found.isEmpty())
            return found;
    }
    return found;
}

QString findFirst(const QString &sub, const QStringList &filters)
{
    const QStringList all = findAll(sub, filters);
    return all.isEmpty() ? QString() : all.first();
}

} // namespace

QString thirdPartyDir()
{
    for (const QString &root : roots()) {
        const QString p = root + "/thirdparty";
        if (QFileInfo(p).isDir())
            return p;
    }
    return QString();
}

QString thirdPartyDirOrCreate()
{
    QString d = thirdPartyDir();
    if (d.isEmpty()) {
        d = QCoreApplication::applicationDirPath() + "/thirdparty";
        QDir().mkpath(d + "/ffmpeg");
        QDir().mkpath(d + "/whisper");
        QDir().mkpath(d + "/rnnoise");
    }
    return d;
}

QString ffmpeg()       { return findFirst("ffmpeg", { "ffmpeg.exe", "ffmpeg" }); }
QString whisperExe()   { return findFirst("whisper", { "whisper-cli.exe", "whisper-cli", "whisper.exe", "main.exe" }); }
QString rnnoiseModel() { return findFirst("rnnoise", { "*.rnnn" }); }
QString haarCascade()  { return findFirst("opencv", { "haarcascade_frontalface_default.xml" }); }

QString whisperModel()
{
    const QStringList all = findAll("whisper", { "ggml-*.bin" });
    if (all.isEmpty())
        return QString();
    // prefer a balanced model when several are present
    for (const char *pref : { "ggml-small", "ggml-base", "ggml-medium", "ggml-tiny", "ggml-large" })
        for (const QString &f : all)
            if (QFileInfo(f).fileName().startsWith(pref))
                return f;
    return all.first();
}

QList<Item> report()
{
    QList<Item> out;
    auto add = [&](const QString &name, const QString &path, bool optional, const QString &hint) {
        Item i; i.name = name; i.path = path; i.found = !path.isEmpty(); i.optional = optional; i.hint = hint;
        out.append(i);
    };

    add("FFmpeg", StudioHost::instance().ffmpegPath(), false,
        "Put ffmpeg.exe in thirdparty/ffmpeg/  (gyan.dev/ffmpeg/builds - 'release essentials')");
    add("Whisper program", whisperExe(), true,
        "Optional - offline transcripts. Put whisper-cli.exe in thirdparty/whisper/  (github.com/ggml-org/whisper.cpp releases)");
    add("Whisper model", whisperModel(), true,
        "Optional - put ggml-base.bin in thirdparty/whisper/  (huggingface.co/ggerganov/whisper.cpp)");
    add("RNNoise model", rnnoiseModel(), true,
        "Optional - AI noise reduction. Put a .rnnn file in thirdparty/rnnoise/  (github.com/GregorR/rnnoise-models)");

#ifdef Q_OS_WIN
    const bool ppt = QFileInfo::exists("C:/Program Files/Microsoft Office") || QFileInfo::exists("C:/Program Files (x86)/Microsoft Office")
                     || !QStandardPaths::findExecutable("POWERPNT.EXE").isEmpty();
    add("Microsoft PowerPoint", ppt ? QString("installed") : QString(), true,
        "Optional - needed to open .pptx files and to export documentation as PowerPoint");
    add("System audio capture (WASAPI)", QString("built in"), false, QString());
#else
    add("Microsoft PowerPoint", QString(), true, "Windows only");
#endif

#ifdef XCAM_HAVE_PDF
    add("PDF support (Qt PDF)", QString("built in"), true, QString());
#else
    add("PDF support (Qt PDF)", QString(), true, "Optional - install the 'Qt PDF' module with the Qt Maintenance Tool and rebuild");
#endif
    return out;
}

} // namespace ThirdParty
