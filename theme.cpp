// ======================= theme.cpp =======================
#include "theme.h"

#include <QApplication>
#include <QPalette>
#include <QSettings>
#include <QStyleFactory>
#include <QWidget>
#include <QEvent>

#ifdef Q_OS_WIN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <dwmapi.h>
#endif

namespace {
// blend colour a towards b by t (0..1)
QColor mix(const QColor &a, const QColor &b, qreal t)
{
    return QColor::fromRgbF(a.redF()   + (b.redF()   - a.redF())   * t,
                            a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF()  + (b.blueF()  - a.blueF())  * t);
}
} // namespace

ThemeManager &ThemeManager::instance()
{
    static ThemeManager tm;
    return tm;
}

void ThemeManager::init()
{
    const QString saved = QSettings().value("ui/theme", "dark").toString();
    m_mode = (saved == "light") ? Mode::Light : Mode::Dark;
    m_defaultFont = qApp->font();
    qApp->installEventFilter(this);          // black title bar for every top-level window
    apply();
}

void ThemeManager::reload()
{
    apply();
    emit themeChanged();
}

bool ThemeManager::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::Show && watched->isWidgetType()) {
        auto *w = static_cast<QWidget *>(watched);
        const Qt::WindowType type = w->windowType();
        if (w->isWindow() && (type == Qt::Window || type == Qt::Dialog)
            && !w->windowFlags().testFlag(Qt::FramelessWindowHint))
            applyTitleBar(w);
    }
    return QObject::eventFilter(watched, event);
}

void ThemeManager::applyTitleBar(QWidget *window)
{
#ifdef Q_OS_WIN
    if (!window || !window->isWindow())
        return;
    const HWND hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd)
        return;

    // Windows 10 (1809+) / 11: dark caption + buttons
    const BOOL dark = isDark() ? TRUE : FALSE;
    DwmSetWindowAttribute(hwnd, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &dark, sizeof(dark));

    // Windows 11: exact colours (black frame in dark mode)
    const QColor bar    = isDark() ? QColor("#000000") : QColor("#FFFFFF");
    const QColor border = isDark() ? QColor("#000000") : QColor("#C9CED4");
    auto ref = [](const QColor &c) -> COLORREF { return RGB(c.red(), c.green(), c.blue()); };
    COLORREF caption = ref(bar), text = ref(m_colors.text), edge = ref(border);
    DwmSetWindowAttribute(hwnd, 35 /*DWMWA_CAPTION_COLOR*/, &caption, sizeof(caption));
    DwmSetWindowAttribute(hwnd, 36 /*DWMWA_TEXT_COLOR*/,    &text,    sizeof(text));
    DwmSetWindowAttribute(hwnd, 34 /*DWMWA_BORDER_COLOR*/,  &edge,    sizeof(edge));
#else
    Q_UNUSED(window);
#endif
}

void ThemeManager::setMode(Mode mode)
{
    if (mode == m_mode)
        return;
    m_mode = mode;
    QSettings().setValue("ui/theme", modeName());
    apply();
    emit themeChanged();
}

QString ThemeManager::iconPath(const QString &name)
{
    return QString(":/res/icons/%1/%2.svg").arg(instance().modeName(), name);
}

QIcon ThemeManager::icon(const QString &name)
{
    return QIcon(iconPath(name));
}

void ThemeManager::apply()
{
    if (m_mode == Mode::Dark) {
        // Pure black, OBS-style
        m_colors = { QColor("#0B0B0B"), QColor("#121212"), QColor("#1C1C1C"), QColor("#262626"),
                     QColor("#2E2E2E"), QColor("#E8E8E8"), QColor("#8F949A"),
                     QColor("#4A90E2"), QColor("#FF3B30"), QColor("#34C759"), QColor("#FF9F0A"),
                     QColor("#000000") };
    } else {
        m_colors = { QColor("#F2F3F5"), QColor("#FFFFFF"), QColor("#FFFFFF"), QColor("#EAEDF1"),
                     QColor("#C9CED4"), QColor("#1F2328"), QColor("#6A7078"),
                     QColor("#0B6BDB"), QColor("#D92D20"), QColor("#1E9E45"), QColor("#C77700"),
                     QColor("#E4E6EA") };
    }

    // ---- user customisation (Settings -> Appearance) ----
    {
        QSettings s;
        const QColor bg      = QColor(s.value("ui/customBg").toString());
        const QColor accent  = QColor(s.value("ui/accent").toString());
        const QColor prevBg  = QColor(s.value("ui/previewBg").toString());

        if (bg.isValid()) {
            const bool bgDark = bg.lightness() < 128;
            const QColor white(Qt::white), black(Qt::black);
            m_colors.window = bg;
            if (bgDark) {
                m_colors.panel        = mix(bg, white, 0.05);
                m_colors.control      = mix(bg, white, 0.10);
                m_colors.controlHover = mix(bg, white, 0.17);
                m_colors.border       = mix(bg, white, 0.22);
                m_colors.text         = QColor("#E8E8E8");
                m_colors.textDim      = QColor("#8F949A");
            } else {
                m_colors.panel        = mix(bg, white, 0.55);
                m_colors.control      = white;
                m_colors.controlHover = mix(bg, black, 0.07);
                m_colors.border       = mix(bg, black, 0.22);
                m_colors.text         = QColor("#1F2328");
                m_colors.textDim      = QColor("#5F656C");
            }
        }
        if (accent.isValid())
            m_colors.accent = accent;
        if (prevBg.isValid())
            m_colors.previewBg = prevBg;
    }

    // UI font size (Settings -> Appearance); 0 = system default
    {
        const int fs = QSettings().value("ui/fontSize", 0).toInt();
        QFont f = m_defaultFont;
        if (fs >= 8 && fs <= 20)
            f.setPointSize(fs);
        qApp->setFont(f);
    }

    qApp->setStyle(QStyleFactory::create("Fusion"));

    QPalette p;
    p.setColor(QPalette::Window,          m_colors.window);
    p.setColor(QPalette::WindowText,      m_colors.text);
    p.setColor(QPalette::Base,            m_colors.control);
    p.setColor(QPalette::AlternateBase,   m_colors.panel);
    p.setColor(QPalette::Text,            m_colors.text);
    p.setColor(QPalette::PlaceholderText, m_colors.textDim);
    p.setColor(QPalette::Button,          m_colors.control);
    p.setColor(QPalette::ButtonText,      m_colors.text);
    p.setColor(QPalette::ToolTipBase,     m_colors.panel);
    p.setColor(QPalette::ToolTipText,     m_colors.text);
    p.setColor(QPalette::Highlight,       m_colors.accent);
    p.setColor(QPalette::HighlightedText, QColor("#FFFFFF"));
    p.setColor(QPalette::Disabled, QPalette::Text,       m_colors.textDim);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, m_colors.textDim);
    p.setColor(QPalette::Disabled, QPalette::WindowText, m_colors.textDim);
    qApp->setPalette(p);

    qApp->setStyleSheet(buildStyleSheet());

    // already-open windows (title bar follows the theme too)
    const auto windows = QApplication::topLevelWidgets();
    for (QWidget *w : windows) {
        if (w->isVisible() && !w->windowFlags().testFlag(Qt::FramelessWindowHint))
            applyTitleBar(w);
    }
}

QString ThemeManager::buildStyleSheet() const
{
    const Colors &c = m_colors;
    const QString t = modeName();

    QString css = QStringLiteral(R"(
QMainWindow, QDialog { background-color: %WINDOW%; color: %TEXT%; }
QWidget { color: %TEXT%; }
QLabel { background: transparent; }
QToolTip { background-color: %PANEL%; color: %TEXT%; border: 1px solid %ACCENT%; padding: 5px 8px; }

/* ---- Menus ---- */
QMenuBar { background-color: %PANEL%; color: %TEXT%; border-bottom: 1px solid %BORDER%; }
QMenuBar::item { padding: 5px 10px; background: transparent; }
QMenuBar::item:selected { background-color: %HOVER%; }
QMenu { background-color: %PANEL%; color: %TEXT%; border: 1px solid %BORDER%; padding: 4px; }
QMenu::item { padding: 6px 28px 6px 26px; }
QMenu::item:selected { background-color: %ACCENT%; color: #FFFFFF; }
QMenu::item:disabled { color: %DIM%; }
QMenu::separator { height: 1px; background: %BORDER%; margin: 5px 8px; }
QMenu::icon { padding-left: 6px; }

/* ---- Status bar ---- */
QStatusBar { background-color: %PANEL%; color: %DIM%; border-top: 1px solid %BORDER%; }
QStatusBar::item { border: none; }

/* ---- Docks (OBS style) ---- */
QMainWindow::separator { background: %BORDER%; width: 2px; height: 2px; }
QMainWindow::separator:hover { background: %ACCENT%; }
QDockWidget { color: %TEXT%; font-weight: 600; titlebar-close-icon: none; titlebar-normal-icon: none; }
QDockWidget::title { background: %PANEL%; border: 1px solid %BORDER%; padding: 5px 8px; text-align: left; }
QDockWidget > QWidget { background: %PANEL%; border: 1px solid %BORDER%; border-top: none; }

/* ---- Buttons ---- */
QPushButton, QToolButton {
    background-color: %CONTROL%; border: 1px solid %BORDER%; border-radius: 4px;
    color: %TEXT%; padding: 6px 12px;
}
QToolButton { padding: 4px 6px; }
QPushButton:hover, QToolButton:hover { background-color: %HOVER%; border-color: %ACCENT%; }
QPushButton:pressed, QToolButton:pressed { background-color: %WINDOW%; }
QPushButton:disabled, QToolButton:disabled { color: %DIM%; border-color: %BORDER%; background-color: %PANEL%; }
QPushButton:default { border-color: %ACCENT%; }
QPushButton#start_record_pushButton { background-color: %RECORD%; border-color: %RECORD%; color: #FFFFFF; font-weight: 700; }
QPushButton#start_record_pushButton:hover { background-color: %RECORD%; border-color: %TEXT%; }
QPushButton#start_record_pushButton:disabled { background-color: %CONTROL%; border-color: %BORDER%; color: %DIM%; }

/* ---- Inputs ---- */
QComboBox, QLineEdit, QSpinBox, QDoubleSpinBox {
    background-color: %CONTROL%; border: 1px solid %BORDER%; border-radius: 4px;
    padding: 4px 8px; color: %TEXT%; min-height: 20px;
    selection-background-color: %ACCENT%; selection-color: #FFFFFF;
}
QComboBox:hover, QLineEdit:hover, QSpinBox:hover { border-color: %ACCENT%; }
QComboBox:focus, QLineEdit:focus, QSpinBox:focus { border-color: %ACCENT%; }
QComboBox:disabled, QLineEdit:disabled, QSpinBox:disabled { color: %DIM%; background-color: %PANEL%; }
QComboBox { padding-right: 26px; }
QComboBox::drop-down { width: 24px; border: none; }
QComboBox::down-arrow { image: url(:/res/icons/%THEME%/down_arrow.svg); width: 16px; height: 16px; }
QComboBox QAbstractItemView {
    background-color: %PANEL%; border: 1px solid %BORDER%; color: %TEXT%;
    selection-background-color: %ACCENT%; selection-color: #FFFFFF; outline: none;
}
QComboBox QAbstractItemView::item:disabled { color: %DIM%; }

QCheckBox, QRadioButton { color: %TEXT%; spacing: 7px; background: transparent; }
QCheckBox:disabled, QRadioButton:disabled { color: %DIM%; }
QCheckBox::indicator { width: 18px; height: 18px; image: url(:/res/icons/%THEME%/checkbox_unchecked.svg); }
QCheckBox::indicator:checked { image: url(:/res/icons/%THEME%/checkbox_checked.svg); }
QCheckBox::indicator:disabled { opacity: 0.4; }

QSlider::groove:horizontal { height: 4px; background: %BORDER%; border-radius: 2px; }
QSlider::sub-page:horizontal { background: %ACCENT%; border-radius: 2px; }
QSlider::handle:horizontal { background: %TEXT%; width: 12px; margin: -5px 0; border-radius: 6px; }
QSlider::handle:horizontal:disabled { background: %DIM%; }

/* ---- Lists / tables / tabs ---- */
QListWidget, QTreeWidget, QTableWidget, QTextEdit, QPlainTextEdit {
    background-color: %CONTROL%; border: 1px solid %BORDER%; border-radius: 3px;
    alternate-background-color: %PANEL%; outline: none;
}
QListWidget::item { padding: 5px 6px; }
QListWidget::item:selected, QTreeWidget::item:selected, QTableWidget::item:selected {
    background-color: %ACCENT%; color: #FFFFFF;
}
QListWidget::item:hover:!selected { background-color: %HOVER%; }
QHeaderView::section { background-color: %PANEL%; color: %DIM%; border: none; border-bottom: 1px solid %BORDER%; padding: 5px 8px; }
QTableWidget { gridline-color: %BORDER%; }

QTabWidget::pane { border: 1px solid %BORDER%; background: %PANEL%; top: -1px; }
QTabBar::tab { background: %WINDOW%; color: %DIM%; padding: 7px 16px; border: 1px solid %BORDER%; border-bottom: none; margin-right: 2px; }
QTabBar::tab:selected { background: %PANEL%; color: %TEXT%; border-top: 2px solid %ACCENT%; }
QTabBar::tab:hover:!selected { color: %TEXT%; }

QGroupBox { border: 1px solid %BORDER%; border-radius: 4px; margin-top: 12px; padding-top: 8px; font-weight: 600; }
QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; color: %TEXT%; }

QProgressBar { background: %CONTROL%; border: 1px solid %BORDER%; border-radius: 3px; text-align: center; color: %TEXT%; }
QProgressBar::chunk { background: %ACCENT%; border-radius: 2px; }

QScrollBar:vertical { background: %PANEL%; width: 12px; margin: 0; }
QScrollBar::handle:vertical { background: %BORDER%; min-height: 24px; border-radius: 5px; margin: 2px; }
QScrollBar::handle:vertical:hover { background: %DIM%; }
QScrollBar:horizontal { background: %PANEL%; height: 12px; margin: 0; }
QScrollBar::handle:horizontal { background: %BORDER%; min-width: 24px; border-radius: 5px; margin: 2px; }
QScrollBar::handle:horizontal:hover { background: %DIM%; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }

QMessageBox, QInputDialog { background-color: %WINDOW%; }
QVideoWidget { background-color: %PREVIEWBG%; }
QFrame#previewFrame { background-color: %PREVIEWBG%; border: 1px solid %BORDER%; }
)");

    css.replace("%WINDOW%",    c.window.name());
    css.replace("%PANEL%",     c.panel.name());
    css.replace("%CONTROL%",   c.control.name());
    css.replace("%HOVER%",     c.controlHover.name());
    css.replace("%BORDER%",    c.border.name());
    css.replace("%TEXT%",      c.text.name());
    css.replace("%DIM%",       c.textDim.name());
    css.replace("%ACCENT%",    c.accent.name());
    css.replace("%RECORD%",    c.record.name());
    css.replace("%PREVIEWBG%", c.previewBg.name());
    css.replace("%THEME%",     t);
    return css;
}
