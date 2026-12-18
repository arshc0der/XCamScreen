// ======================= studio_hub.h =======================
// The Studio Hub: animated feature cards + a compact launcher for the main window.
#ifndef STUDIO_HUB_H
#define STUDIO_HUB_H

#include "studio_core.h"

#include <QWidget>

class AnimatedSvgIcon;
class QLabel;

// One card (animated icon, title, tagline). Click opens the module.
class ModuleCard : public QWidget
{
    Q_OBJECT
public:
    explicit ModuleCard(IStudioModule *module, QWidget *parent = nullptr);

signals:
    void activated(IStudioModule *module);

protected:
    void paintEvent(QPaintEvent *) override;
    void enterEvent(QEnterEvent *) override;
    void leaveEvent(QEvent *) override;
    void mouseReleaseEvent(QMouseEvent *e) override;

private:
    IStudioModule   *m_module = nullptr;
    AnimatedSvgIcon *m_icon = nullptr;
    bool m_hover = false;
};

// Full window with all modules.
class StudioHub : public QWidget
{
    Q_OBJECT
public:
    explicit StudioHub(QWidget *parent = nullptr);
    void rebuild();                      // re-reads the module registry + FFmpeg status

private:
    QWidget *m_cards = nullptr;
    QLabel  *m_status = nullptr;
};

// Small clickable cell used by the launcher.
class LauncherCell : public QWidget
{
    Q_OBJECT
public:
    explicit LauncherCell(QWidget *parent = nullptr) : QWidget(parent) {}
signals:
    void clicked();
protected:
    void mouseReleaseEvent(QMouseEvent *e) override;
};

// Compact icon launcher (used in a dock of the main window).
class StudioLauncher : public QWidget
{
    Q_OBJECT
public:
    explicit StudioLauncher(QWidget *parent = nullptr);
    void rebuild();

signals:
    void openHubRequested();

private:
    QWidget *m_grid = nullptr;
};

#endif // STUDIO_HUB_H
