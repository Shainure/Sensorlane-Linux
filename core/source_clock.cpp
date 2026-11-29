// SPDX-License-Identifier: GPL-3.0-or-later
// The local time, as text: clock/time ("3:38:33 AM"). Read from the system clock on each poll.
#include "sources.h"

#include <QDateTime>

void ClockSource::discover(QList<SensorInfo> &out)
{
    SensorInfo info;
    info.key = QStringLiteral("clock/time");
    info.name = QStringLiteral("Time");
    info.group = QStringLiteral("Clock");
    info.isText = true;
    out.append(info);
}

void ClockSource::read(const QSet<QString> &wanted, double, QHash<QString, Reading> &out)
{
    if (!wanted.contains(QLatin1String("clock/time")))
        return;
    out.insert(QStringLiteral("clock/time"), Reading::str(QDateTime::currentDateTime().toString(QStringLiteral("h:mm:ss AP"))));
}
