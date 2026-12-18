// ======================= global_hotkeys.h =======================
// System-wide hotkeys (work while another application has focus). Windows only;
// on other systems registerHotkey() returns -1.
#ifndef GLOBAL_HOTKEYS_H
#define GLOBAL_HOTKEYS_H

#include <QAbstractNativeEventFilter>
#include <QKeySequence>
#include <QMap>
#include <QObject>
#include <functional>

class GlobalHotkeys : public QObject, public QAbstractNativeEventFilter
{
    Q_OBJECT
public:
    static GlobalHotkeys &instance();

    // Registers `sequence` (e.g. "Ctrl+Alt+W"). Returns an id, or -1 if the key is taken / unsupported.
    int  registerHotkey(const QKeySequence &sequence, std::function<void()> callback);
    void unregisterHotkey(int id);

    bool nativeEventFilter(const QByteArray &eventType, void *message, qintptr *result) override;

private:
    GlobalHotkeys();
    ~GlobalHotkeys() override;

    QMap<int, std::function<void()>> m_callbacks;
    int  m_nextId = 1;
    bool m_installed = false;
};

#endif // GLOBAL_HOTKEYS_H
