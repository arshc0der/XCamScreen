// ======================= capture_exclusion.h =======================
// Hide a window from screen capture (it stays visible on the monitor).
// Used for the teleprompter and the whiteboard toolbar so they are NOT in recordings.
// Windows 10 2004+ (WDA_EXCLUDEFROMCAPTURE); silently does nothing elsewhere.
#ifndef CAPTURE_EXCLUSION_H
#define CAPTURE_EXCLUSION_H

#include <QWidget>

#ifdef Q_OS_WIN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#endif

inline bool excludeFromCapture(QWidget *window, bool exclude)
{
#ifdef Q_OS_WIN
    if (!window)
        return false;
    typedef BOOL (WINAPI *SetAffinityFn)(HWND, DWORD);
    static SetAffinityFn fn = reinterpret_cast<SetAffinityFn>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetWindowDisplayAffinity"));
    if (!fn)
        return false;
    const HWND hwnd = reinterpret_cast<HWND>(window->winId());
    return fn(hwnd, exclude ? 0x00000011 /*WDA_EXCLUDEFROMCAPTURE*/ : 0x00000000 /*WDA_NONE*/) != 0;
#else
    Q_UNUSED(window); Q_UNUSED(exclude);
    return false;
#endif
}

#endif // CAPTURE_EXCLUSION_H
