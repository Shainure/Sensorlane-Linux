// SPDX-License-Identifier: GPL-3.0-or-later
// Network interfaces from /sys/class/net: state, and download and upload rates in KiB/s.
#include "sources.h"

#include <QFileInfo>
#include <QStringList>

#include <utility>

namespace {
constexpr double KiBps = 1024.0;
}

void NetworkSource::discover(QList<SensorInfo> &out)
{
    m_ifaces.clear();
    const QString base = m_fs.sys(QStringLiteral("class/net"));
    for (const QString &iface : m_fs.list(base)) {
        if (iface == QLatin1String("lo"))
            continue;
        if (!QFileInfo::exists(base + QLatin1Char('/') + iface + QLatin1String("/statistics/rx_bytes")))
            continue;
        m_ifaces.append(iface);
        const QString prefix = QStringLiteral("net/%1/").arg(iface);
        SensorInfo state;
        state.key = prefix + QLatin1String("state");
        state.name = iface;
        state.group = QStringLiteral("Network");
        state.isText = true;
        out.append(state);
        SensorInfo down;
        down.key = prefix + QLatin1String("down_kibps");
        down.name = iface + QStringLiteral(" download");
        down.group = QStringLiteral("Network");
        down.unit = QStringLiteral("KiB/s");
        out.append(down);
        SensorInfo up = down;
        up.key = prefix + QLatin1String("up_kibps");
        up.name = iface + QStringLiteral(" upload");
        out.append(up);
    }
}

void NetworkSource::read(const QSet<QString> &wanted, double nowSec, QHash<QString, Reading> &out)
{
    // Work per interface: both rates come from the same two reads, then its counters are stored.
    QSet<QString> ifaces;
    for (const QString &key : wanted) {
        if (!key.startsWith(QLatin1String("net/")))
            continue;
        const QStringList parts = key.split(QLatin1Char('/'));
        const QString iface = parts.value(1);
        const QString what = parts.value(2);
        const QString base = QStringLiteral("class/net/%1").arg(iface);

        if (what == QLatin1String("state")) {
            QString state;
            if (m_fs.readSys(base + QLatin1String("/operstate"), state) == Sysfs::Status::Ok)
                out.insert(key, Reading::str(state));
            else
                out.insert(key, Reading::fail(ReadStatus::Unavailable));
        } else {
            ifaces.insert(iface);
        }
    }

    for (const QString &iface : std::as_const(ifaces)) {
        const QString base = QStringLiteral("class/net/%1/statistics").arg(iface);
        QString text;
        const bool rxOk = m_fs.readSys(base + QLatin1String("/rx_bytes"), text) == Sysfs::Status::Ok;
        const double rx = text.toDouble();
        const bool txOk = rxOk && m_fs.readSys(base + QLatin1String("/tx_bytes"), text) == Sysfs::Status::Ok;
        const double tx = text.toDouble();

        const QString downKey = QStringLiteral("net/%1/down_kibps").arg(iface);
        const QString upKey = QStringLiteral("net/%1/up_kibps").arg(iface);
        if (!rxOk || !txOk) {
            if (wanted.contains(downKey)) out.insert(downKey, Reading::fail(ReadStatus::Unavailable));
            if (wanted.contains(upKey))   out.insert(upKey, Reading::fail(ReadStatus::Unavailable));
            continue;
        }

        // A rate needs the previous counters a little while ago (not after a gap).
        const Counters now{rx, tx};
        const double dt = nowSec - m_lastRead.value(iface, -1e9);
        const auto prev = m_prev.constFind(iface);
        const bool usable = prev != m_prev.constEnd() && dt > 0 && dt <= 2.5 && now.rx >= prev->rx && now.tx >= prev->tx;
        if (wanted.contains(downKey))
            out.insert(downKey, usable ? Reading::num((now.rx - prev->rx) / KiBps / dt) : Reading::fail(ReadStatus::Unavailable));
        if (wanted.contains(upKey))
            out.insert(upKey, usable ? Reading::num((now.tx - prev->tx) / KiBps / dt) : Reading::fail(ReadStatus::Unavailable));

        m_prev.insert(iface, now);
        m_lastRead.insert(iface, nowSec);
    }
}
