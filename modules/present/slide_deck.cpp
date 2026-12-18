// ======================= slide_deck.cpp =======================
#include "slide_deck.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QStandardPaths>
#include <QTextStream>
#include <QUuid>
#include <algorithm>

#ifdef XCAM_HAVE_PDF
#  include <QPdfDocument>
#endif

SlideDeck::SlideDeck(QObject *parent)
    : QObject(parent)
{
}

SlideDeck::~SlideDeck()
{
    if (m_proc) {
        m_proc->kill();
        m_proc->waitForFinished(1000);
    }
    if (!m_tempDir.isEmpty())
        QDir(m_tempDir).removeRecursively();
}

bool SlideDeck::pdfSupported()
{
#ifdef XCAM_HAVE_PDF
    return true;
#else
    return false;
#endif
}

bool SlideDeck::powerPointAvailable()
{
#ifdef Q_OS_WIN
    // PowerPoint registers this COM class when it is installed
    return QFileInfo::exists("C:/Program Files/Microsoft Office")
        || QFileInfo::exists("C:/Program Files (x86)/Microsoft Office")
        || !QStandardPaths::findExecutable("POWERPNT.EXE").isEmpty();
#else
    return false;
#endif
}

QString SlideDeck::newTempDir()
{
    if (!m_tempDir.isEmpty())
        QDir(m_tempDir).removeRecursively();
    m_tempDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation)
                + "/XCamScreen_slides_" + QUuid::createUuid().toString(QUuid::Id128).left(8);
    QDir().mkpath(m_tempDir);
    return m_tempDir;
}

void SlideDeck::loadImages(const QStringList &files)
{
    m_slides.clear();
    QStringList sorted = files;
    std::sort(sorted.begin(), sorted.end(), [](const QString &a, const QString &b) {
        return QString::compare(a, b, Qt::CaseInsensitive) < 0;
    });
    for (const QString &f : sorted) {
        if (!QImage(f).isNull())
            m_slides.append({ f, QString() });
    }
    m_title = files.isEmpty() ? QString() : QFileInfo(files.first()).dir().dirName();
    emit loaded(!m_slides.isEmpty(), m_slides.isEmpty() ? "No readable images were selected." : QString());
}

void SlideDeck::loadPdf(const QString &file)
{
#ifdef XCAM_HAVE_PDF
    m_slides.clear();
    m_title = QFileInfo(file).completeBaseName();
    QPdfDocument doc;
    if (doc.load(file) != QPdfDocument::Error::None) {
        emit loaded(false, "The PDF could not be opened.");
        return;
    }
    const QString dir = newTempDir();
    for (int i = 0; i < doc.pageCount(); ++i) {
        emit status(QString("Rendering page %1 of %2...").arg(i + 1).arg(doc.pageCount()));
        const QSizeF pt = doc.pagePointSize(i);
        if (pt.isEmpty()) continue;
        const QSize px(1920, qMax(1, int(1920.0 * pt.height() / pt.width())));
        const QImage img = doc.render(i, px);
        const QString out = QString("%1/slide_%2.png").arg(dir).arg(i + 1, 3, 10, QChar('0'));
        if (!img.isNull() && img.save(out, "PNG"))
            m_slides.append({ out, QString() });
    }
    emit loaded(!m_slides.isEmpty(), m_slides.isEmpty() ? "No pages could be rendered." : QString());
#else
    Q_UNUSED(file);
    emit loaded(false, "PDF support needs the Qt PDF module. Install 'Qt PDF' with the Qt Maintenance Tool and rebuild, "
                       "or export the PDF to images first.");
#endif
}

void SlideDeck::finishFromFolder(const QString &folder)
{
    m_slides.clear();
    const QStringList pngs = QDir(folder).entryList({ "slide_*.png" }, QDir::Files, QDir::Name);
    for (const QString &png : pngs) {
        Slide s;
        s.imagePath = folder + "/" + png;
        QFile notes(folder + "/" + QFileInfo(png).completeBaseName() + ".txt");
        if (notes.open(QIODevice::ReadOnly | QIODevice::Text))
            s.notes = QString::fromUtf8(notes.readAll()).trimmed();
        m_slides.append(s);
    }
    emit loaded(!m_slides.isEmpty(), m_slides.isEmpty() ? "PowerPoint did not export any slides." : QString());
}

void SlideDeck::loadPowerPoint(const QString &file)
{
#ifdef Q_OS_WIN
    m_slides.clear();
    m_title = QFileInfo(file).completeBaseName();
    const QString dir = newTempDir();

    // PowerShell script: open the file read-only, export every slide as PNG + its notes as text.
    const QString script = dir + "/export.ps1";
    QFile f(script);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        emit loaded(false, "Could not create a temporary script.");
        return;
    }
    QTextStream ts(&f);
    ts << "param([string]$In, [string]$Out)\n"
          "$ErrorActionPreference = 'Stop'\n"
          "$ppt = New-Object -ComObject PowerPoint.Application\n"
          "try {\n"
          "  $pres = $ppt.Presentations.Open($In, $true, $false, $false)\n"
          "  $w = $pres.PageSetup.SlideWidth; $h = $pres.PageSetup.SlideHeight\n"
          "  $pw = 1920; $ph = [int](1920 * $h / $w)\n"
          "  $i = 1\n"
          "  foreach ($s in $pres.Slides) {\n"
          "    $name = 'slide_{0:D3}' -f $i\n"
          "    $s.Export((Join-Path $Out ($name + '.png')), 'PNG', $pw, $ph)\n"
          "    $notes = ''\n"
          "    try { foreach ($sh in $s.NotesPage.Shapes) { if ($sh.Type -eq 14 -and $sh.PlaceholderFormat.Type -eq 2) { $notes = $sh.TextFrame.TextRange.Text } } } catch {}\n"
          "    Set-Content -Path (Join-Path $Out ($name + '.txt')) -Value $notes -Encoding UTF8\n"
          "    $i++\n"
          "  }\n"
          "  $pres.Close()\n"
          "} finally { $ppt.Quit() }\n";
    f.close();

    emit status("PowerPoint is exporting your slides (this can take a little while)...");
    m_proc = new QProcess(this);
    m_proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, dir](int code, QProcess::ExitStatus) {
        const QString output = QString::fromUtf8(m_proc->readAll()).trimmed();
        m_proc->deleteLater();
        m_proc = nullptr;
        if (code != 0) {
            emit loaded(false, "PowerPoint export failed. Is Microsoft PowerPoint installed?\n" + output.left(300));
            return;
        }
        finishFromFolder(dir);
    });
    m_proc->start("powershell.exe", { "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", script,
                                       "-In", QDir::toNativeSeparators(file), "-Out", QDir::toNativeSeparators(dir) });
#else
    Q_UNUSED(file);
    emit loaded(false, "PowerPoint import is available on Windows with Microsoft PowerPoint installed. Export to PDF or images instead.");
#endif
}
