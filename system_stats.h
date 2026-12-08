// ======================= system_stats.h =======================
// Live CPU / memory numbers for the Stats panel (Windows + Linux).
#ifndef SYSTEM_STATS_H
#define SYSTEM_STATS_H

#include <QtGlobal>

class SystemStats
{
public:
    // CPU load in percent since the previous call; -1 on the first call / if unavailable.
    double cpuPercent();

    static qint64 ramTotalBytes();   // 0 if unknown
    static qint64 ramUsedBytes();    // 0 if unknown

private:
    quint64 m_lastIdle  = 0;
    quint64 m_lastTotal = 0;
    bool    m_primed    = false;
};

#endif // SYSTEM_STATS_H
