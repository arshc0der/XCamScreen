// ======================= theme.h =======================
// Central dark / light theme manager. Applies the palette + one global
// stylesheet and hands out theme-coloured SVG icons.
#ifndef THEME_H
#define THEME_H

#include <QObject>
#include <QColor>
#include <QIcon>
#include <QString>

class ThemeManager : public QObject
{
    Q_OBJECT
public:
    enum class Mode { Dark, Light };

    struct Colors {
        QColor window, panel, control, controlHover, border, text, textDim,
               accent, record, success, warning, previewBg;
    };

    static ThemeManager &instance();

    Mode          mode() const            { return m_mode; }
    bool          isDark() const          { return m_mode == Mode::Dark; }
    const Colors &colors() const          { return m_colors; }
    QString       modeName() const        { return isDark() ? "dark" : "light"; }

    // Loads the saved choice (default: dark) and applies it to the QApplication.
    void init();
    void setMode(Mode mode);               // applies, saves and emits themeChanged()

    // ":/res/icons/<dark|light>/<name>.svg"
    static QString iconPath(const QString &name);
    static QIcon   icon(const QString &name);

signals:
    void themeChanged();

private:
    ThemeManager() = default;
    void apply();
    QString buildStyleSheet() const;

    Mode   m_mode = Mode::Dark;
    Colors m_colors;
};

#endif // THEME_H
