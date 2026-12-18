// ======================= teleprompter_module.h =======================
// Built-in teleprompter: floating transparent script window with auto/manual scrolling,
// font / colour / opacity controls, mirror mode, global hotkeys, and (by default) hidden
// from screen recordings.
#ifndef TELEPROMPTER_MODULE_H
#define TELEPROMPTER_MODULE_H

#include "../core/studio_core.h"

#include <QColor>
#include <QElapsedTimer>
#include <QTextDocument>
#include <QTimer>
#include <QWidget>

class PrompterWindow : public QWidget
{
    Q_OBJECT
public:
    explicit PrompterWindow(QWidget *parent = nullptr);

    void setScript(const QString &text);
    void setFontSize(int px);
    void setTextColor(const QColor &c);
    void setBackground(const QColor &c, int opacityPercent);
    void setMirror(bool on);
    void setSpeed(double pixelsPerSecond);
    void setAlwaysOnTop(bool on);
    void setIncludeInRecording(bool on);

    bool isScrolling() const { return m_scrolling; }
    void setScrolling(bool on);
    void resetScroll();

protected:
    void paintEvent(QPaintEvent *) override;
    void wheelEvent(QWheelEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void showEvent(QShowEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;

private:
    void relayout();
    void tick();
    double maxOffset() const;

    QTextDocument m_doc;
    QTimer        m_timer;
    QElapsedTimer m_clock;
    double  m_offset = 0.0;
    double  m_speed = 60.0;
    int     m_fontPx = 44;
    QColor  m_text = QColor("#FFFFFF");
    QColor  m_bg   = QColor("#000000");
    int     m_opacity = 70;
    bool    m_mirror = false;
    bool    m_scrolling = false;
    bool    m_include = false;
    QPoint  m_dragStart;
    QPoint  m_winStart;
};

class TeleprompterModule : public IStudioModule
{
    Q_OBJECT
public:
    QString id() const override      { return "teleprompter"; }
    QString title() const override   { return "Teleprompter"; }
    QString tagline() const override { return "Read your script while looking at the camera. Hidden from recordings."; }
    QString section() const override { return "Record"; }
    QColor  accent() const override  { return QColor("#FFC93C"); }
    QString iconPath() const override { return ":/res/anim/teleprompter.svg"; }
    QList<LayerAnim> animation() const override;
    QWidget *createWindow() override;
    void start() override;

private:
    void apply();
    void registerHotkeys();

    PrompterWindow *m_prompter = nullptr;
    int m_hotkeyToggle = -1, m_hotkeyScroll = -1;
};

#endif // TELEPROMPTER_MODULE_H
