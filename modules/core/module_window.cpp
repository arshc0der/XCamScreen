// ======================= module_window.cpp =======================
#include "module_window.h"
#include "animated_svg_icon.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>

ModuleWindow::ModuleWindow(IStudioModule *module, const QSize &size)
    : QWidget(nullptr, Qt::Window)
{
    setWindowTitle(module->title() + "  -  XCamScreen Studio");
    resize(size);
    setWindowIcon(QIcon(AnimatedSvgIcon::snapshot(module->iconPath(), module->animation(), QSize(64, 64))));

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // ---- header ----
    auto *header = new QWidget;
    header->setObjectName("moduleHeader");
    auto *hl = new QHBoxLayout(header);
    hl->setContentsMargins(20, 14, 20, 14);
    hl->setSpacing(14);

    auto *icon = new AnimatedSvgIcon;
    icon->setFixedSize(56, 56);
    icon->setTile(QColor("#151A24"));
    icon->setIcon(module->iconPath(), module->animation());
    hl->addWidget(icon);

    auto *texts = new QVBoxLayout;
    texts->setSpacing(2);
    auto *title = new QLabel(module->title());
    title->setStyleSheet("font-size: 17pt; font-weight: 700;");
    auto *tag = new QLabel(module->tagline());
    tag->setStyleSheet("color: gray;");
    texts->addWidget(title);
    texts->addWidget(tag);
    hl->addLayout(texts, 1);

    auto *section = new QLabel(module->section().toUpper());
    section->setStyleSheet(QString("color: %1; font-weight: 700; letter-spacing: 2px;").arg(module->accent().name()));
    hl->addWidget(section, 0, Qt::AlignTop);
    root->addWidget(header);

    auto *line = new QFrame;
    line->setFixedHeight(3);
    line->setStyleSheet(QString("background-color: %1;").arg(module->accent().name()));
    root->addWidget(line);

    // ---- body ----
    auto *bodyHost = new QWidget;
    m_body = new QVBoxLayout(bodyHost);
    m_body->setContentsMargins(18, 16, 18, 16);
    m_body->setSpacing(12);
    root->addWidget(bodyHost, 1);
}
