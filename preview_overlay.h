// ======================= preview_overlay.h =======================
// Click-through, transparent window laid over the live preview. Draws
//   * face-tracking boxes
//   * composition guides (rule of thirds, centre cross, safe areas)
// It is preview-only: nothing here is burned into the recorded file.
#ifndef PREVIEW_OVERLAY_H
#define PREVIEW_OVERLAY_H

#include <QWidget>
#include <QColor>
#include <QList>
#include <QPointer>
#include <QRectF>
#include <QSize>

class PreviewOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit PreviewOverlay(QWidget *anchor);

    void setVideoSize(const QSize &size);
    void setFaces(const QList<QRectF> &normalizedFaces);
    void setAccent(const QColor &color);

    void setShowFaces(bool on);
    void setShowThirds(bool on);
    void setShowCenter(bool on);
    void setShowSafeArea(bool on);

protected:
    void paintEvent(QPaintEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void sync();                       // follow the anchor + show / hide as needed
    QRect videoRect() const;           // where the picture really is (letter-boxed)

    QPointer<QWidget> m_anchor;
    QSize         m_videoSize;
    QList<QRectF> m_faces;
    QColor        m_accent = QColor("#4A90E2");
    bool m_showFaces = false, m_thirds = false, m_center = false, m_safe = false;
};

#endif // PREVIEW_OVERLAY_H
