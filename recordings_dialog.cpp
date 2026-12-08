// ======================= recordings_dialog.cpp =======================
#include "recordings_dialog.h"
#include "theme.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QTextStream>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QTableWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>

namespace {
QString humanSize(qint64 b)
{
    const double kb = 1024.0, mb = kb * 1024.0, gb = mb * 1024.0;
    if (b >= gb) return QString::number(b / gb, 'f', 2) + " GB";
    if (b >= mb) return QString::number(b / mb, 'f', 1) + " MB";
    if (b >= kb) return QString::number(b / kb, 'f', 0) + " KB";
    return QString::number(b) + " B";
}

QString kindOf(const QString &suffix)
{
    static const QStringList video = { "mp4", "mkv", "mov", "webm", "avi", "wmv" };
    static const QStringList audio = { "m4a", "aac", "wma", "mp3", "flac", "wav", "ogg" };
    const QString s = suffix.toLower();
    if (video.contains(s)) return "Video";
    if (audio.contains(s)) return "Audio";
    return "Image";
}
} // namespace

RecordingsDialog::RecordingsDialog(const QString &folder, QWidget *parent)
    : QDialog(parent), m_folder(folder)
{
    setWindowTitle("Recording Manager");
    setWindowIcon(ThemeManager::icon("folder"));
    resize(780, 480);

    m_table = new QTableWidget(0, 4);
    m_table->setHorizontalHeaderLabels({ "Name", "Type", "Size", "Modified" });
    m_table->verticalHeader()->hide();
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->setColumnWidth(0, 360);
    m_table->setColumnWidth(1, 70);
    m_table->setColumnWidth(2, 90);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int, int){ openSelected(); });

    m_summary = new QLabel;
    m_summary->setStyleSheet("font-weight: 600;");

    auto *openBtn   = new QPushButton(ThemeManager::icon("preview"), "Open");
    auto *revealBtn = new QPushButton(ThemeManager::icon("folder"),  "Show in folder");
    auto *deleteBtn = new QPushButton(ThemeManager::icon("minus"),   "Delete");
    auto *refreshBtn= new QPushButton(ThemeManager::icon("refresh"), "Refresh");
    auto *closeBtn  = new QPushButton("Close");
    connect(openBtn,    &QPushButton::clicked, this, &RecordingsDialog::openSelected);
    connect(revealBtn,  &QPushButton::clicked, this, &RecordingsDialog::revealSelected);
    connect(deleteBtn,  &QPushButton::clicked, this, &RecordingsDialog::deleteSelected);
    connect(refreshBtn, &QPushButton::clicked, this, &RecordingsDialog::refresh);
    connect(closeBtn,   &QPushButton::clicked, this, &QDialog::accept);

    auto *row = new QHBoxLayout;
    row->addWidget(openBtn);
    row->addWidget(revealBtn);
    row->addWidget(deleteBtn);
    row->addStretch(1);
    row->addWidget(refreshBtn);
    row->addWidget(closeBtn);

    auto *root = new QVBoxLayout(this);
    root->addWidget(m_summary);
    root->addWidget(m_table, 1);
    root->addLayout(row);

    refresh();
}

void RecordingsDialog::refresh()
{
    m_table->setRowCount(0);

    const QStringList filters = { "*.mp4", "*.mkv", "*.mov", "*.webm", "*.avi", "*.wmv",
                                  "*.m4a", "*.aac", "*.wma", "*.mp3", "*.flac", "*.wav", "*.ogg",
                                  "*.png", "*.jpg", "*.jpeg" };
    QFileInfoList files;
    QDirIterator it(m_folder, filters, QDir::Files, QDirIterator::Subdirectories);   // includes the per-day folders
    while (it.hasNext()) {
        it.next();
        files.append(it.fileInfo());
    }
    std::sort(files.begin(), files.end(), [](const QFileInfo &a, const QFileInfo &b) {
        return a.lastModified() > b.lastModified();
    });

    qint64 total = 0;
    for (const QFileInfo &fi : files) {
        const int r = m_table->rowCount();
        m_table->insertRow(r);
        auto *name = new QTableWidgetItem(fi.fileName());
        name->setData(Qt::UserRole, fi.absoluteFilePath());
        m_table->setItem(r, 0, name);
        m_table->setItem(r, 1, new QTableWidgetItem(kindOf(fi.suffix())));
        m_table->setItem(r, 2, new QTableWidgetItem(humanSize(fi.size())));
        m_table->setItem(r, 3, new QTableWidgetItem(fi.lastModified().toString("yyyy-MM-dd  HH:mm")));
        total += fi.size();
    }
    m_summary->setText(QString("%1 files  ·  %2  ·  %3")
                           .arg(files.size()).arg(humanSize(total), QDir::toNativeSeparators(m_folder)));
}

QString RecordingsDialog::selectedPath() const
{
    const int r = m_table->currentRow();
    if (r < 0)
        return QString();
    return m_table->item(r, 0)->data(Qt::UserRole).toString();
}

void RecordingsDialog::openSelected()
{
    const QString p = selectedPath();
    if (!p.isEmpty())
        QDesktopServices::openUrl(QUrl::fromLocalFile(p));
}

void RecordingsDialog::revealSelected()
{
    const QString p = selectedPath();
    if (p.isEmpty())
        return;
#ifdef Q_OS_WIN
    QProcess::startDetached("explorer.exe", { "/select,", QDir::toNativeSeparators(p) });
#else
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(p).absolutePath()));
#endif
}

void RecordingsDialog::deleteSelected()
{
    const QString p = selectedPath();
    if (p.isEmpty())
        return;
    const auto answer = QMessageBox::question(this, "Delete file",
        QString("Move \"%1\" to the recycle bin?").arg(QFileInfo(p).fileName()));
    if (answer != QMessageBox::Yes)
        return;
    if (!QFile::moveToTrash(p))
        QFile::remove(p);
    refresh();
}
