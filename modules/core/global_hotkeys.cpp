// ======================= global_hotkeys.cpp =======================
#include "global_hotkeys.h"

#include <QCoreApplication>

#ifdef Q_OS_WIN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#endif

GlobalHotkeys &GlobalHotkeys::instance()
{
    static GlobalHotkeys g;
    return g;
}

GlobalHotkeys::GlobalHotkeys() = default;

GlobalHotkeys::~GlobalHotkeys()
{
    const QList<int> ids = m_callbacks.keys();
    for (int id : ids)
        unregisterHotkey(id);
}

#ifdef Q_OS_WIN
namespace {
// Qt key -> Windows virtual-key code (0 = unsupported)
UINT virtualKey(int qtKey)
{
    if (qtKey >= Qt::Key_A && qtKey <= Qt::Key_Z)   return UINT('A' + (qtKey - Qt::Key_A));
    if (qtKey >= Qt::Key_0 && qtKey <= Qt::Key_9)   return UINT('0' + (qtKey - Qt::Key_0));
    if (qtKey >= Qt::Key_F1 && qtKey <= Qt::Key_F24) return UINT(VK_F1 + (qtKey - Qt::Key_F1));
    switch (qtKey) {
    case Qt::Key_Space:     return VK_SPACE;
    case Qt::Key_Return:
    case Qt::Key_Enter:     return VK_RETURN;
    case Qt::Key_Escape:    return VK_ESCAPE;
    case Qt::Key_Tab:       return VK_TAB;
    case Qt::Key_Backspace: return VK_BACK;
    case Qt::Key_Left:      return VK_LEFT;
    case Qt::Key_Right:     return VK_RIGHT;
    case Qt::Key_Up:        return VK_UP;
    case Qt::Key_Down:      return VK_DOWN;
    case Qt::Key_Home:      return VK_HOME;
    case Qt::Key_End:       return VK_END;
    case Qt::Key_PageUp:    return VK_PRIOR;
    case Qt::Key_PageDown:  return VK_NEXT;
    case Qt::Key_Insert:    return VK_INSERT;
    case Qt::Key_Delete:    return VK_DELETE;
    default:                return 0;
    }
}
} // namespace
#endif

int GlobalHotkeys::registerHotkey(const QKeySequence &sequence, std::function<void()> callback)
{
#ifdef Q_OS_WIN
    if (sequence.isEmpty())
        return -1;
    const QKeyCombination kc = sequence[0];
    const UINT vk = virtualKey(int(kc.key()));
    if (!vk)
        return -1;

    UINT mods = MOD_NOREPEAT;
    const Qt::KeyboardModifiers m = kc.keyboardModifiers();
    if (m & Qt::ControlModifier) mods |= MOD_CONTROL;
    if (m & Qt::AltModifier)     mods |= MOD_ALT;
    if (m & Qt::ShiftModifier)   mods |= MOD_SHIFT;
    if (m & Qt::MetaModifier)    mods |= MOD_WIN;

    const int id = m_nextId++;
    if (!RegisterHotKey(nullptr, id, mods, vk))
        return -1;

    if (!m_installed) {
        QCoreApplication::instance()->installNativeEventFilter(this);
        m_installed = true;
    }
    m_callbacks.insert(id, std::move(callback));
    return id;
#else
    Q_UNUSED(sequence); Q_UNUSED(callback);
    return -1;
#endif
}

void GlobalHotkeys::unregisterHotkey(int id)
{
#ifdef Q_OS_WIN
    if (id > 0 && m_callbacks.contains(id)) {
        UnregisterHotKey(nullptr, id);
        m_callbacks.remove(id);
    }
#else
    Q_UNUSED(id);
#endif
}

bool GlobalHotkeys::nativeEventFilter(const QByteArray &eventType, void *message, qintptr *)
{
#ifdef Q_OS_WIN
    if (eventType == "windows_generic_MSG" || eventType == "windows_dispatcher_MSG") {
        const MSG *msg = static_cast<const MSG *>(message);
        if (msg->message == WM_HOTKEY) {
            const auto it = m_callbacks.constFind(int(msg->wParam));
            if (it != m_callbacks.constEnd()) {
                const std::function<void()> cb = it.value();
                if (cb) cb();
                return true;
            }
        }
    }
#else
    Q_UNUSED(eventType); Q_UNUSED(message);
#endif
    return false;
}
