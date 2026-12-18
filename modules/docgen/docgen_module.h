// ======================= docgen_module.h =======================
// Turns a recording into step-by-step documentation.
// Steps come from the REAL click events saved by Cursor Studio (<video>.cursor.json) and
// screenshots are cut from the video at those moments. Descriptions are factual
// (what was clicked, where, when) - nothing is invented; you can edit every text.
// Export: Markdown, HTML, PDF, PowerPoint (needs Microsoft PowerPoint).
#ifndef DOCGEN_MODULE_H
#define DOCGEN_MODULE_H

#include "../core/studio_core.h"

class DocgenModule : public IStudioModule
{
    Q_OBJECT
public:
    QString id() const override      { return "docgen"; }
    QString title() const override   { return "Video to Documentation"; }
    QString tagline() const override { return "Create tutorials, PDFs and slide decks from a recording."; }
    QString section() const override { return "AI Studio"; }
    QColor  accent() const override  { return QColor("#FF6B4A"); }
    QString iconPath() const override { return ":/res/anim/docgen.svg"; }
    QList<LayerAnim> animation() const override;
    QWidget *createWindow() override;
};

#endif // DOCGEN_MODULE_H
