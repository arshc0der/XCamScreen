// ======================= module_window.h =======================
// Common window chrome for every Studio module: animated icon, title, tagline and an
// accent line, so all modules look and feel the same.
#ifndef MODULE_WINDOW_H
#define MODULE_WINDOW_H

#include "studio_core.h"

#include <QWidget>

class QVBoxLayout;

class ModuleWindow : public QWidget
{
    Q_OBJECT
public:
    explicit ModuleWindow(IStudioModule *module, const QSize &size = QSize(980, 680));
    QVBoxLayout *body() const { return m_body; }       // add the module's controls here

private:
    QVBoxLayout *m_body = nullptr;
};

#endif // MODULE_WINDOW_H
