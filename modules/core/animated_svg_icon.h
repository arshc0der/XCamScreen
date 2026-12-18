// ======================= animated_svg_icon.h =======================
// An SVG icon whose layers (<g id="l0">, <g id="l1">, ...) are animated by code.
// This does not depend on SMIL support, so it behaves the same on every Qt version.
#ifndef ANIMATED_SVG_ICON_H
#define ANIMATED_SVG_ICON_H

#include "studio_core.h"

#include <QElapsedTimer>
#include <QSvgRenderer>
#include <QTimer>
#include <QWidget>

// One shared 30 fps clock for all icons (only visible icons repaint).
class AnimationClock : public QObject
{
    Q_OBJECT
public:
    static AnimationClock &instance();
    qint64 ms() const { return m_clock.elapsed(); }
signals:
    void tick();
private:
    AnimationClock();
    QElapsedTimer m_clock;
    QTimer m_timer;
};

class AnimatedSvgIcon : public QWidget
{
    Q_OBJECT
public:
    explicit AnimatedSvgIcon(QWidget *parent = nullptr);

    void setIcon(const QString &svgPath, const QList<LayerAnim> &animation);
    void setSpeed(double speed) { m_speed = speed; }        // 1.0 = normal, hover uses 1.8
    void setAnimated(bool on)   { m_animated = on; update(); }
    void setTile(const QColor &c) { m_tile = c; update(); }   // rounded dark tile behind the icon
    QSize sizeHint() const override { return QSize(64, 64); }

    // Static snapshot (used for menus, window icons ...). `time` picks the animation moment.
    static QPixmap snapshot(const QString &svgPath, const QList<LayerAnim> &animation,
                            const QSize &size, qint64 time = 600);

    // Paints the icon into `target`. Shared by the widget and snapshot().
    static void paintIcon(QPainter &p, QSvgRenderer &renderer, const QList<LayerAnim> &animation,
                          const QRectF &target, qint64 time);

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QSvgRenderer     m_renderer;
    QList<LayerAnim> m_anim;
    double m_speed = 1.0;
    bool   m_animated = true;
    QColor m_tile;
};

#endif // ANIMATED_SVG_ICON_H
