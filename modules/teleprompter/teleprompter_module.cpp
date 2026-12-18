// ======================= teleprompter_module.cpp =======================
#include "teleprompter_module.h"
#include "../core/capture_exclusion.h"
#include "../core/global_hotkeys.h"
#include "../core/module_window.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QTextStream>
#include <QWheelEvent>
#include <QAbstractTextDocumentLayout>

// ===============================================================
// Prompter window
// ===============================================================
PrompterWindow::PrompterWindow(QWidget *parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint)
{
    setAttribute(Qt::WA_TranslucentBackground, true);
    setMinimumSize(320, 180);
    resize(760, 300);
    setFocusPolicy(Qt::StrongFocus);

    m_timer.setInterval(16);
    connect(&m_timer, &QTimer::timeout, this, [this]{ tick(); });
    m_clock.start();
    setScript("Paste or type your script in the Teleprompter window, then press Space here to start scrolling.");
}

void PrompterWindow::setScript(const QString &text)
{
    m_doc.setPlainText(text);
    m_offset = 0;
    relayout();
    update();
}

void PrompterWindow::setFontSize(int px)        { m_fontPx = px; relayout(); update(); }
void PrompterWindow::setTextColor(const QColor &c) { m_text = c; relayout(); update(); }
void PrompterWindow::setBackground(const QColor &c, int op) { m_bg = c; m_opacity = op; update(); }
void PrompterWindow::setMirror(bool on)         { m_mirror = on; update(); }
void PrompterWindow::setSpeed(double pps)       { m_speed = pps; }

void PrompterWindow::setAlwaysOnTop(bool on)
{
    const bool visible = isVisible();
    setWindowFlag(Qt::WindowStaysOnTopHint, on);
    if (visible)
        show();
}

void PrompterWindow::setIncludeInRecording(bool on)
{
    m_include = on;
    if (isVisible())
        excludeFromCapture(this, !m_include);
}

void PrompterWindow::setScrolling(bool on)
{
    m_scrolling = on;
    if (on) {
        m_clock.restart();
        m_timer.start();
    } else {
        m_timer.stop();
    }
    update();
}

void PrompterWindow::resetScroll()
{
    m_offset = 0;
    update();
}

void PrompterWindow::relayout()
{
    QFont f = font();
    f.setPixelSize(m_fontPx);
    f.setBold(true);
    m_doc.setDefaultFont(f);
    m_doc.setDefaultStyleSheet(QString("body { color: %1; }").arg(m_text.name()));
    QTextOption opt;
    opt.setAlignment(Qt::AlignHCenter);
    opt.setWrapMode(QTextOption::WordWrap);
    m_doc.setDefaultTextOption(opt);
    m_doc.setTextWidth(qMax(100, width() - 80));
    update();
}

double PrompterWindow::maxOffset() const
{
    return qMax(0.0, m_doc.size().height() - height() * 0.35);
}

void PrompterWindow::tick()
{
    const double dt = m_clock.restart() / 1000.0;
    if (!m_scrolling)
        return;
    m_offset += m_speed * dt;
    if (m_offset >= maxOffset()) {
        m_offset = maxOffset();
        setScrolling(false);
    }
    update();
}

void PrompterWindow::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    excludeFromCapture(this, !m_include);          // NOT in recordings unless requested
}

void PrompterWindow::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    relayout();
}

void PrompterWindow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    QColor bg = m_bg;
    bg.setAlphaF(m_opacity / 100.0);
    p.setPen(Qt::NoPen);
    p.setBrush(bg);
    p.drawRoundedRect(rect(), 14, 14);

    p.save();
    p.setClipRect(rect().adjusted(8, 8, -8, -8));
    if (m_mirror) {
        p.translate(width(), 0);
        p.scale(-1, 1);
    }

    // text, starting a third of the way down so the reading position is comfortable
    const double startY = height() * 0.35;
    p.translate(40, startY - m_offset);
    QAbstractTextDocumentLayout::PaintContext ctx;
    ctx.palette.setColor(QPalette::Text, m_text);
    ctx.clip = QRectF(0, m_offset - startY, width(), height() + 40);
    m_doc.documentLayout()->draw(&p, ctx);
    p.restore();

    // reading guide
    p.setPen(QPen(QColor(255, 201, 60, 150), 2));
    const int gy = int(height() * 0.35);
    p.drawLine(10, gy, 26, gy);
    p.drawLine(width() - 26, gy, width() - 10, gy);

    // status
    p.setPen(QColor(255, 255, 255, 130));
    QFont sf = font(); sf.setPixelSize(12); p.setFont(sf);
    p.drawText(rect().adjusted(14, 0, -14, -8), Qt::AlignBottom | Qt::AlignLeft,
               m_scrolling ? QString("Scrolling  %1 px/s   (Space = pause, wheel = scroll, Esc = hide)").arg(int(m_speed))
                           : QString("Paused   (Space = start, wheel = scroll, Esc = hide)"));
}

void PrompterWindow::wheelEvent(QWheelEvent *e)
{
    m_offset = qBound(0.0, m_offset - e->angleDelta().y() * 0.6, maxOffset());
    update();
}

void PrompterWindow::keyPressEvent(QKeyEvent *e)
{
    switch (e->key()) {
    case Qt::Key_Space:    setScrolling(!m_scrolling); break;
    case Qt::Key_Up:       m_speed = qMin(600.0, m_speed + 10); update(); break;
    case Qt::Key_Down:     m_speed = qMax(5.0, m_speed - 10);  update(); break;
    case Qt::Key_PageDown: m_offset = qMin(maxOffset(), m_offset + height() * 0.7); update(); break;
    case Qt::Key_PageUp:   m_offset = qMax(0.0, m_offset - height() * 0.7); update(); break;
    case Qt::Key_Home:     resetScroll(); break;
    case Qt::Key_Escape:   hide(); break;
    default: QWidget::keyPressEvent(e);
    }
}

void PrompterWindow::mousePressEvent(QMouseEvent *e)
{
    m_dragStart = e->globalPosition().toPoint();
    m_winStart = pos();
}

void PrompterWindow::mouseMoveEvent(QMouseEvent *e)
{
    if (e->buttons() & Qt::LeftButton) {
        if (e->position().x() > width() - 24 && e->position().y() > height() - 24)
            resize(qMax(320, int(e->position().x()) + 4), qMax(180, int(e->position().y()) + 4));   // resize corner
        else
            move(m_winStart + e->globalPosition().toPoint() - m_dragStart);
    }
}

void PrompterWindow::mouseDoubleClickEvent(QMouseEvent *)
{
    setScrolling(!m_scrolling);
}

// ===============================================================
// Module
// ===============================================================
QList<LayerAnim> TeleprompterModule::animation() const
{
    LayerAnim scroll{ "l1", LayerAnim::Type::Scroll, 8.0, 0, 1700, 0, 32, 28 };
    scroll.clip = QRectF(11, 10, 42, 33);
    return { scroll,
             { "l2", LayerAnim::Type::Blink, 1, 0, 2400, 0, 6, 30 } };
}

void TeleprompterModule::start()
{
    registerHotkeys();
}

void TeleprompterModule::registerHotkeys()
{
    GlobalHotkeys &g = GlobalHotkeys::instance();
    QSettings s;
    g.unregisterHotkey(m_hotkeyToggle);
    g.unregisterHotkey(m_hotkeyScroll);
    m_hotkeyToggle = g.registerHotkey(QKeySequence(s.value("teleprompter/keyToggle", "Ctrl+Alt+T").toString()), [this]{
        if (!m_prompter) window();                       // creates both windows
        if (m_prompter->isVisible()) m_prompter->hide(); else m_prompter->show();
    });
    m_hotkeyScroll = g.registerHotkey(QKeySequence(s.value("teleprompter/keyScroll", "Ctrl+Alt+Space").toString()), [this]{
        if (m_prompter && m_prompter->isVisible())
            m_prompter->setScrolling(!m_prompter->isScrolling());
    });
}

QWidget *TeleprompterModule::createWindow()
{
    m_prompter = new PrompterWindow;

    auto *w = new ModuleWindow(this, QSize(860, 640));
    QSettings s;

    auto *script = new QPlainTextEdit;
    script->setPlaceholderText("Paste or write your script here...");
    script->setPlainText(s.value("teleprompter/script").toString());
    w->body()->addWidget(script, 1);

    // ---- buttons ----
    auto *row = new QHBoxLayout;
    auto *importBtn = new QPushButton("Import text file...");
    auto *showBtn   = new QPushButton("Show prompter");
    auto *playBtn   = new QPushButton("Start / pause scrolling");
    auto *resetBtn  = new QPushButton("Back to top");
    row->addWidget(importBtn); row->addStretch(1);
    row->addWidget(showBtn); row->addWidget(playBtn); row->addWidget(resetBtn);
    w->body()->addLayout(row);

    // ---- settings ----
    auto *box = new QGroupBox("Appearance and behaviour");
    auto *form = new QFormLayout(box);

    auto slider = [&](int lo, int hi, int val){ auto *sl = new QSlider(Qt::Horizontal); sl->setRange(lo, hi); sl->setValue(val); return sl; };
    auto *speed = slider(10, 400, s.value("teleprompter/speed", 60).toInt());
    auto *font  = slider(18, 110, s.value("teleprompter/font", 44).toInt());
    auto *opac  = slider(0, 100, s.value("teleprompter/opacity", 70).toInt());
    form->addRow("Scroll speed (px/s)", speed);
    form->addRow("Font size", font);
    form->addRow("Background opacity", opac);

    auto *textBtn = new QPushButton("Text color");
    auto *bgBtn   = new QPushButton("Background color");
    auto *colorRow = new QHBoxLayout;
    colorRow->addWidget(textBtn); colorRow->addWidget(bgBtn); colorRow->addStretch(1);
    form->addRow("Colors", colorRow);

    auto *mirror = new QCheckBox("Mirror text (for teleprompter glass)");
    mirror->setChecked(s.value("teleprompter/mirror", false).toBool());
    auto *top = new QCheckBox("Keep above other applications");
    top->setChecked(s.value("teleprompter/top", true).toBool());
    auto *include = new QCheckBox("Include the prompter in recordings (off = hidden from recordings)");
    include->setChecked(s.value("teleprompter/include", false).toBool());
    form->addRow("", mirror);
    form->addRow("", top);
    form->addRow("", include);

    auto *k1 = new QKeySequenceEdit(QKeySequence(s.value("teleprompter/keyToggle", "Ctrl+Alt+T").toString()));
    auto *k2 = new QKeySequenceEdit(QKeySequence(s.value("teleprompter/keyScroll", "Ctrl+Alt+Space").toString()));
    form->addRow("Global hotkey: show / hide", k1);
    form->addRow("Global hotkey: pause / resume", k2);
    w->body()->addWidget(box);

    auto *hint = new QLabel("Tip: drag the prompter to move it, drag its bottom-right corner to resize, double-click to start / pause. "
                            "Windows 10 (2004) or newer is needed for the 'hidden from recordings' feature.");
    hint->setWordWrap(true);
    hint->setStyleSheet("color: gray;");
    w->body()->addWidget(hint);

    // ---- wiring ----
    auto colorOf = [](const char *key, const char *def){ return QColor(QSettings().value(key, def).toString()); };
    auto applyAll = [=]{
        m_prompter->setScript(script->toPlainText());
        m_prompter->setSpeed(speed->value());
        m_prompter->setFontSize(font->value());
        m_prompter->setTextColor(colorOf("teleprompter/textColor", "#FFFFFF"));
        m_prompter->setBackground(colorOf("teleprompter/bgColor", "#000000"), opac->value());
        m_prompter->setMirror(mirror->isChecked());
        m_prompter->setAlwaysOnTop(top->isChecked());
        m_prompter->setIncludeInRecording(include->isChecked());
    };
    applyAll();

    connect(script, &QPlainTextEdit::textChanged, w, [=]{
        QSettings().setValue("teleprompter/script", script->toPlainText());
        m_prompter->setScript(script->toPlainText());
    });
    connect(speed, &QSlider::valueChanged, w, [=](int v){ QSettings().setValue("teleprompter/speed", v); m_prompter->setSpeed(v); });
    connect(font,  &QSlider::valueChanged, w, [=](int v){ QSettings().setValue("teleprompter/font", v);  m_prompter->setFontSize(v); });
    connect(opac,  &QSlider::valueChanged, w, [=](int v){
        QSettings().setValue("teleprompter/opacity", v);
        m_prompter->setBackground(colorOf("teleprompter/bgColor", "#000000"), v);
    });
    connect(textBtn, &QPushButton::clicked, w, [=]{
        const QColor c = QColorDialog::getColor(colorOf("teleprompter/textColor", "#FFFFFF"), w, "Text color");
        if (c.isValid()) { QSettings().setValue("teleprompter/textColor", c.name()); m_prompter->setTextColor(c); }
    });
    connect(bgBtn, &QPushButton::clicked, w, [=]{
        const QColor c = QColorDialog::getColor(colorOf("teleprompter/bgColor", "#000000"), w, "Background color");
        if (c.isValid()) { QSettings().setValue("teleprompter/bgColor", c.name()); m_prompter->setBackground(c, opac->value()); }
    });
    connect(mirror,  &QCheckBox::toggled, w, [=](bool on){ QSettings().setValue("teleprompter/mirror", on);  m_prompter->setMirror(on); });
    connect(top,     &QCheckBox::toggled, w, [=](bool on){ QSettings().setValue("teleprompter/top", on);     m_prompter->setAlwaysOnTop(on); });
    connect(include, &QCheckBox::toggled, w, [=](bool on){ QSettings().setValue("teleprompter/include", on); m_prompter->setIncludeInRecording(on); });
    connect(k1, &QKeySequenceEdit::editingFinished, w, [=]{
        QSettings().setValue("teleprompter/keyToggle", k1->keySequence().toString(QKeySequence::PortableText));
        registerHotkeys();
    });
    connect(k2, &QKeySequenceEdit::editingFinished, w, [=]{
        QSettings().setValue("teleprompter/keyScroll", k2->keySequence().toString(QKeySequence::PortableText));
        registerHotkeys();
    });

    connect(importBtn, &QPushButton::clicked, w, [=]{
        const QString f = QFileDialog::getOpenFileName(w, "Import script", QString(), "Text files (*.txt *.md);;All files (*)");
        if (f.isEmpty()) return;
        QFile file(f);
        if (file.open(QIODevice::ReadOnly | QIODevice::Text))
            script->setPlainText(QString::fromUtf8(file.readAll()));
    });
    connect(showBtn, &QPushButton::clicked, w, [=]{
        if (m_prompter->isVisible()) { m_prompter->hide(); showBtn->setText("Show prompter"); }
        else { m_prompter->show(); m_prompter->raise(); showBtn->setText("Hide prompter"); }
    });
    connect(playBtn,  &QPushButton::clicked, w, [=]{ m_prompter->setScrolling(!m_prompter->isScrolling()); });
    connect(resetBtn, &QPushButton::clicked, w, [=]{ m_prompter->resetScroll(); });

    return w;
}
