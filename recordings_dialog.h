// ======================= recordings_dialog.h =======================
// "Recording Manager": every recording / photo / screenshot in the output
// folder, with open / show-in-folder / delete.
#ifndef RECORDINGS_DIALOG_H
#define RECORDINGS_DIALOG_H

#include <QDialog>

class QTableWidget;
class QLabel;

class RecordingsDialog : public QDialog
{
    Q_OBJECT
public:
    explicit RecordingsDialog(const QString &folder, QWidget *parent = nullptr);

private slots:
    void refresh();
    void openSelected();
    void revealSelected();
    void deleteSelected();

private:
    QString selectedPath() const;

    QString       m_folder;
    QTableWidget *m_table   = nullptr;
    QLabel       *m_summary = nullptr;
};

#endif // RECORDINGS_DIALOG_H
