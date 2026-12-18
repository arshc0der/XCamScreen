// ======================= studio_hub.cpp =======================
#include "studio_hub.h"
#include "animated_svg_icon.h"
#include "third_party.h"

#include <QDesktopServices>
#include <QDir>
#include <QUrl>

#include <QGridLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

// ===============================================================
// Card
// ===============================================================
ModuleCard::ModuleCard(IStudioModule *module, QWidget *parent)
    : QWidget(parent), m_module(module)
{
    setCursor(Qt::PointingHandCursor);
    setMinimumSize(250, 150);
    setAttribute(Qt::WA_Hover, true);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(6);

    auto *top = new QHBoxLayout;
    m_icon = new AnimatedSvgIcon;
    m_icon->setFixedSize(68, 68);
    m_icon->setIcon(module->iconPath(), module->animation());
    m_icon->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    top->addWidget(m_icon);

    auto *badge = new QLabel(module->section().toUpper());
    badge->setStyleSheet(QString("color: %1; font-weight: 700; font-size: 8pt; letter-spacing: 2px;").arg(module->accent().name()));
    top->addStretch(1);
    top->addWidget(badge, 0, Qt::AlignTop);
    root->addLayout(top);

    auto *title = new QLabel(module->title());
    title->setStyleSheet("color: #F2F5FA; font-size: 13pt; font-weight: 700;");
    root->addWidget(title);

    auto *tag = new QLabel(module->tagline());
    tag->setWordWrap(true);
    tag->setStyleSheet("color: #9AA7BD;");
    root->addWidget(tag);
    root->addStretch(1);

    for (QLabel *l : { badge, title, tag })
        l->setAttribute(Qt::WA_TransparentForMouseEvents, true);
}

void ModuleCard::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);

    QLinearGradient g(r.topLeft(), r.bottomRight());
    g.setColorAt(0.0, m_hover ? QColor("#222B42") : QColor("#1A2030"));
    g.setColorAt(1.0, QColor("#11151F"));
    p.setBrush(g);
    p.setPen(QPen(m_hover ? m_module->accent() : QColor("#2A3350"), m_hover ? 2.0 : 1.0));
    p.drawRoundedRect(r, 16, 16);

    // accent glow in the corner
    QColor glow = m_module->accent();
    glow.setAlpha(m_hover ? 70 : 34);
    QRadialGradient rg(r.topLeft() + QPointF(50, 50), 110);
    rg.setColorAt(0.0, glow);
    rg.setColorAt(1.0, Qt::transparent);
    p.setPen(Qt::NoPen);
    p.setBrush(rg);
    p.drawRoundedRect(r, 16, 16);
}

void ModuleCard::enterEvent(QEnterEvent *)
{
    m_hover = true;
    m_icon->setSpeed(2.0);
    update();
}

void ModuleCard::leaveEvent(QEvent *)
{
    m_hover = false;
    m_icon->setSpeed(1.0);
    update();
}

void ModuleCard::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && rect().contains(e->position().toPoint()))
        emit activated(m_module);
}

// ===============================================================
// Hub
// ===============================================================
StudioHub::StudioHub(QWidget *parent)
    : QWidget(parent, Qt::Window)
{
    setWindowTitle("XCamScreen Studio");
    resize(940, 720);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // ---- header ----
    auto *header = new QWidget;
    header->setObjectName("moduleHeader");
    auto *hl = new QHBoxLayout(header);
    hl->setContentsMargins(24, 18, 24, 18);
    hl->setSpacing(16);
    auto *logo = new AnimatedSvgIcon;
    logo->setFixedSize(64, 64);
    logo->setTile(QColor("#151A24"));
    logo->setIcon(":/res/anim/studio.svg", {
        { "l0", LayerAnim::Type::Pulse, 0.06, 0, 2200, 0.00, 19, 19 },
        { "l1", LayerAnim::Type::Pulse, 0.06, 0, 2200, 0.25, 45, 19 },
        { "l2", LayerAnim::Type::Pulse, 0.06, 0, 2200, 0.75, 19, 45 },
        { "l3", LayerAnim::Type::Pulse, 0.06, 0, 2200, 0.50, 45, 45 },
    });
    hl->addWidget(logo);
    auto *tl = new QVBoxLayout;
    auto *title = new QLabel("XCamScreen Studio");
    title->setStyleSheet("font-size: 21pt; font-weight: 800;");
    auto *sub = new QLabel("Present, annotate, animate, zoom, polish, transcribe, document and edit - all in one place.");
    sub->setStyleSheet("color: gray;");
    tl->addWidget(title);
    tl->addWidget(sub);
    hl->addLayout(tl, 1);
    root->addWidget(header);

    // ---- cards ----
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    m_cards = new QWidget;
    scroll->setWidget(m_cards);
    root->addWidget(scroll, 1);

    // ---- footer: tools check ----
    auto *footer = new QWidget;
    auto *fl = new QVBoxLayout(footer);
    fl->setContentsMargins(24, 6, 24, 12);
    fl->setSpacing(6);
    m_status = new QLabel;
    m_status->setWordWrap(true);
    m_status->setTextFormat(Qt::RichText);
    fl->addWidget(m_status);
    auto *btns = new QHBoxLayout;
    auto *openDir = new QPushButton("Open thirdparty folder");
    openDir->setToolTip("Drop ffmpeg.exe (and the optional tools) here - they are detected automatically");
    auto *recheck = new QPushButton("Check again");
    connect(openDir, &QPushButton::clicked, this, []{ QDesktopServices::openUrl(QUrl::fromLocalFile(ThirdParty::thirdPartyDirOrCreate())); });
    connect(recheck, &QPushButton::clicked, this, [this]{ rebuild(); });
    btns->addWidget(openDir);
    btns->addWidget(recheck);
    btns->addStretch(1);
    fl->addLayout(btns);
    root->addWidget(footer);

    rebuild();
}

void StudioHub::rebuild()
{
    delete m_cards->layout();
    qDeleteAll(m_cards->findChildren<ModuleCard *>(QString(), Qt::FindDirectChildrenOnly));

    auto *grid = new QGridLayout(m_cards);
    grid->setContentsMargins(24, 20, 24, 20);
    grid->setSpacing(18);

    int i = 0;
    for (IStudioModule *m : ModuleRegistry::instance().modules()) {
        auto *card = new ModuleCard(m);
        connect(card, &ModuleCard::activated, this, [](IStudioModule *mod){ mod->open(); });
        grid->addWidget(card, i / 3, i % 3);
        ++i;
    }
    grid->setRowStretch(i / 3 + 1, 1);

    // ---- tools / dependencies ----
    QString html = "<b>Tools</b><br>";
    for (const ThirdParty::Item &it : ThirdParty::report()) {
        const char *color = it.found ? "#34C759" : (it.optional ? "#FF9F0A" : "#FF453A");
        html += QString("<span style='color:%1'>&#9679;</span> <b>%2</b>  ").arg(QString::fromLatin1(color), it.name.toHtmlEscaped());
        if (it.found)
            html += QString("<span style='color:gray'>%1</span><br>").arg(QDir::toNativeSeparators(it.path).toHtmlEscaped());
        else
            html += QString("<span style='color:gray'>%1</span><br>").arg(it.hint.toHtmlEscaped());
    }
    m_status->setText(html);
}

// ===============================================================
// Compact launcher
// ===============================================================
void LauncherCell::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && rect().contains(e->position().toPoint()))
        emit clicked();
}

StudioLauncher::StudioLauncher(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    m_grid = new QWidget;
    root->addWidget(m_grid);

    auto *hubBtn = new QPushButton("Open Studio Hub");
    connect(hubBtn, &QPushButton::clicked, this, &StudioLauncher::openHubRequested);
    root->addWidget(hubBtn);
    root->addStretch(1);
    rebuild();
}

void StudioLauncher::rebuild()
{
    delete m_grid->layout();
    qDeleteAll(m_grid->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly));

    auto *grid = new QGridLayout(m_grid);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(8);

    int i = 0;
    for (IStudioModule *m : ModuleRegistry::instance().modules()) {
        auto *cell = new LauncherCell;
        cell->setCursor(Qt::PointingHandCursor);
        auto *cl = new QVBoxLayout(cell);
        cl->setContentsMargins(4, 6, 4, 6);
        cl->setSpacing(2);
        auto *icon = new AnimatedSvgIcon;
        icon->setFixedSize(44, 44);
        icon->setTile(QColor("#151A24"));
        icon->setIcon(m->iconPath(), m->animation());
        icon->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        auto *label = new QLabel(m->title());
        label->setAlignment(Qt::AlignCenter);
        label->setWordWrap(true);
        label->setStyleSheet("font-size: 8pt;");
        label->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        cl->addWidget(icon, 0, Qt::AlignHCenter);
        cl->addWidget(label);
        connect(cell, &LauncherCell::clicked, this, [m]{ m->open(); });
        cell->setToolTip(m->tagline());
        grid->addWidget(cell, i / 2, i % 2);
        ++i;
    }
}
