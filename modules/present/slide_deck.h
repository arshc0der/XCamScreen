// ======================= slide_deck.h =======================
// A list of slides (image + presenter notes) loaded from images, PDF or PowerPoint.
#ifndef SLIDE_DECK_H
#define SLIDE_DECK_H

#include <QList>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>

struct Slide
{
    QString imagePath;      // PNG / JPG on disk
    QString notes;          // presenter notes (may be empty)
};

class SlideDeck : public QObject
{
    Q_OBJECT
public:
    explicit SlideDeck(QObject *parent = nullptr);
    ~SlideDeck() override;

    const QList<Slide> &slides() const { return m_slides; }
    QString title() const              { return m_title; }
    bool isEmpty() const               { return m_slides.isEmpty(); }

    // Each loader reports through loaded() (PowerPoint export runs in the background).
    void loadImages(const QStringList &files);
    void loadPdf(const QString &file);
    void loadPowerPoint(const QString &file);            // PowerPoint must be installed (COM export)

    static bool pdfSupported();
    static bool powerPointAvailable();

signals:
    void status(const QString &text);
    void loaded(bool ok, const QString &error);

private:
    void finishFromFolder(const QString &folder);
    QString newTempDir();

    QList<Slide> m_slides;
    QString      m_title;
    QString      m_tempDir;
    QProcess    *m_proc = nullptr;
};

#endif // SLIDE_DECK_H
