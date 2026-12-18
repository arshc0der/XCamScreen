// ======================= studio_core.cpp =======================
#include "studio_core.h"
#include "../../dshow_camera.h"

#include <QSettings>

StudioHost &StudioHost::instance()
{
    static StudioHost host;
    return host;
}

QString StudioHost::outputDir() const   { return services.outputDir ? services.outputDir() : QString(); }
QString StudioHost::lastRecording() const { return services.lastRecording ? services.lastRecording() : QString(); }
bool    StudioHost::isRecording() const  { return services.isRecording ? services.isRecording() : false; }

void StudioHost::toast(const QString &message, int kind) const
{
    if (services.toast)
        services.toast(message, kind);
}

QString StudioHost::ffmpegPath() const
{
    return DirectShowCamera::findFfmpeg(QSettings().value("dshow/ffmpegPath").toString());
}

QWidget *IStudioModule::window()
{
    if (!m_window)
        m_window = createWindow();
    return m_window;
}

void IStudioModule::open()
{
    QWidget *w = window();
    if (!w)
        return;
    w->show();
    w->raise();
    w->activateWindow();
}

ModuleRegistry &ModuleRegistry::instance()
{
    static ModuleRegistry r;
    return r;
}

void ModuleRegistry::add(IStudioModule *module)
{
    module->setParent(this);
    m_modules.append(module);
    module->start();
    emit moduleAdded(module);
}

IStudioModule *ModuleRegistry::find(const QString &id) const
{
    for (IStudioModule *m : m_modules)
        if (m->id() == id)
            return m;
    return nullptr;
}

void ModuleRegistry::open(const QString &id)
{
    if (IStudioModule *m = find(id))
        m->open();
}
