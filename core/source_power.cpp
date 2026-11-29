// SPDX-License-Identifier: GPL-3.0-or-later
// CPU package power in watts, from RAPL's energy counter (powercap). The counter is root-only by
// default: scripts/root/install-root-sensors.sh makes it readable. Key: power/cpu_package.
#include "sources.h"

#include <QFileInfo>

namespace {
const QString Path = QStringLiteral("/class/powercap/intel-rapl:0/energy_uj");
const QString MaxPath = QStringLiteral("/class/powercap/intel-rapl:0/max_energy_range_uj");
}

void PowerSource::discover(QList<SensorInfo> &out)
{
    if (!QFileInfo::exists(m_fs.sys(Path)))
        return;
    SensorInfo info;
    info.key = QStringLiteral("power/cpu_package");
    info.name = QStringLiteral("CPU package");
    info.group = QStringLiteral("CPU");
    info.unit = QStringLiteral("W");
    out.append(info);
}

void PowerSource::read(const QSet<QString> &wanted, double nowSec, QHash<QString, Reading> &out)
{
    if (!wanted.contains(QLatin1String("power/cpu_package")))
        return;
    QString text;
    const Sysfs::Status status = m_fs.readSys(Path, text);
    if (status != Sysfs::Status::Ok) {
        out.insert(QStringLiteral("power/cpu_package"),
                   Reading::fail(status == Sysfs::Status::Denied ? ReadStatus::Denied : ReadStatus::Unavailable));
        return;
    }
    bool ok = false;
    const double energy = text.toDouble(&ok);
    // Power is the energy used since the last read, over the time between the reads. A read after a
    // gap, or a counter that wrapped, gives nothing that round.
    const double dt = nowSec - m_lastRead;
    if (ok && m_haveLast && dt > 0 && dt <= 2.5) {
        double delta = energy - m_lastEnergy;
        if (delta < 0) {
            QString maxText;
            if (m_fs.readSys(MaxPath, maxText) == Sysfs::Status::Ok)
                delta += maxText.toDouble();  // the counter wrapped once
        }
        if (delta >= 0)
            out.insert(QStringLiteral("power/cpu_package"), Reading::num(delta / dt / 1e6));
        else
            out.insert(QStringLiteral("power/cpu_package"), Reading::fail(ReadStatus::Unavailable));
    } else {
        out.insert(QStringLiteral("power/cpu_package"), Reading::fail(ReadStatus::Unavailable));
    }
    if (ok) {
        m_lastEnergy = energy;
        m_lastRead = nowSec;
        m_haveLast = true;
    }
}
