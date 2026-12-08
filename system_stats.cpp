// ======================= system_stats.cpp =======================
#include "system_stats.h"

#include <QFile>
#include <QList>
#include <QByteArray>

#ifdef Q_OS_WIN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#endif

double SystemStats::cpuPercent()
{
    quint64 idle = 0, total = 0;

#ifdef Q_OS_WIN
    FILETIME fIdle, fKernel, fUser;
    if (!GetSystemTimes(&fIdle, &fKernel, &fUser))
        return -1.0;
    auto toU64 = [](const FILETIME &f) {
        return (quint64(f.dwHighDateTime) << 32) | quint64(f.dwLowDateTime);
    };
    idle  = toU64(fIdle);
    total = toU64(fKernel) + toU64(fUser);          // kernel time already includes idle time
#elif defined(Q_OS_LINUX)
    QFile f("/proc/stat");
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return -1.0;
    const QList<QByteArray> p = f.readLine().simplified().split(' ');   // "cpu user nice system idle iowait irq softirq steal"
    if (p.size() < 6)
        return -1.0;
    for (int i = 1; i < p.size() && i <= 8; ++i)
        total += p.at(i).toULongLong();
    idle = p.at(4).toULongLong() + p.at(5).toULongLong();
#else
    return -1.0;
#endif

    double result = -1.0;
    if (m_primed && total > m_lastTotal) {
        const double dTotal = double(total - m_lastTotal);
        const double dIdle  = double(idle  - m_lastIdle);
        result = qBound(0.0, 100.0 * (1.0 - dIdle / dTotal), 100.0);
    }
    m_lastIdle  = idle;
    m_lastTotal = total;
    m_primed    = true;
    return result;
}

qint64 SystemStats::ramTotalBytes()
{
#ifdef Q_OS_WIN
    MEMORYSTATUSEX ms;
    ms.dwLength = sizeof(ms);
    if (GlobalMemoryStatusEx(&ms))
        return qint64(ms.ullTotalPhys);
#elif defined(Q_OS_LINUX)
    QFile f("/proc/meminfo");
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        while (!f.atEnd()) {
            const QByteArray line = f.readLine();
            if (line.startsWith("MemTotal:")) {
                const QList<QByteArray> p = line.simplified().split(' ');
                if (p.size() >= 2)
                    return p.at(1).toLongLong() * 1024;
            }
        }
    }
#endif
    return 0;
}

qint64 SystemStats::ramUsedBytes()
{
#ifdef Q_OS_WIN
    MEMORYSTATUSEX ms;
    ms.dwLength = sizeof(ms);
    if (GlobalMemoryStatusEx(&ms))
        return qint64(ms.ullTotalPhys - ms.ullAvailPhys);
#elif defined(Q_OS_LINUX)
    QFile f("/proc/meminfo");
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qint64 total = 0, avail = 0;
        while (!f.atEnd()) {
            const QByteArray line = f.readLine();
            const QList<QByteArray> p = line.simplified().split(' ');
            if (p.size() < 2) continue;
            if (line.startsWith("MemTotal:"))          total = p.at(1).toLongLong() * 1024;
            else if (line.startsWith("MemAvailable:")) avail = p.at(1).toLongLong() * 1024;
        }
        if (total > 0)
            return total - avail;
    }
#endif
    return 0;
}
