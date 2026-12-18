// ======================= present_module.h =======================
#ifndef PRESENT_MODULE_H
#define PRESENT_MODULE_H

#include "../core/studio_core.h"

class SlideDeck;
class SlideshowWindow;

class PresentModule : public IStudioModule
{
    Q_OBJECT
public:
    QString id() const override      { return "present"; }
    QString title() const override   { return "Presentation Studio"; }
    QString tagline() const override { return "Present PowerPoint, PDF and images - annotate and record everything."; }
    QString section() const override { return "Present"; }
    QColor  accent() const override  { return QColor("#4F8CFF"); }
    QString iconPath() const override { return ":/res/anim/present.svg"; }
    QList<LayerAnim> animation() const override;
    QWidget *createWindow() override;
};

#endif // PRESENT_MODULE_H
