// SMART life of the NVMe drives, read through UDisks (the system's disk service), which gives the
// health log to a normal user: no root, no helper. Keys: smart/<disk>/life_remaining (%), the drive's
// "percent_used" subtracted from 100. Read every 10 minutes: the counter moves over days.
#include "sources.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QVariantMap>

namespace {
const QString Udisks = QStringLiteral("org.freedesktop.UDisks2");
const QString BlockPath = QStringLiteral("/org/freedesktop/UDisks2/block_devices/");
const QString Controller = QStringLiteral("org.freedesktop.UDisks2.NVMe.Controller");

// The NVMe disks of this machine, by block name (nvme1n1): the health log of each, from UDisks.
QHash<QString, double> readLife(const QStringList &blocks)
{
    QHash<QString, double> life;
    QDBusConnection bus = QDBusConnection::systemBus();
    for (const QString &block : blocks) {
        QDBusInterface blockIface(Udisks, BlockPath + block, QStringLiteral("org.freedesktop.UDisks2.Block"), bus);
        const QDBusObjectPath drive = blockIface.property("Drive").value<QDBusObjectPath>();
        if (drive.path().isEmpty())
            continue;
        QDBusInterface ctrl(Udisks, drive.path(), Controller, bus);
        if (!ctrl.isValid())
            continue;  // not an NVMe drive
        QDBusReply<QVariantMap> reply = ctrl.call(QStringLiteral("SmartGetAttributes"), QVariantMap());
        if (!reply.isValid())
            continue;
        const QVariant used = reply.value().value(QStringLiteral("percent_used"));
        if (used.isValid())
            life.insert(block, qBound(0.0, 100.0 - used.toDouble(), 100.0));
    }
    return life;
}
}  // namespace

void SmartSource::refresh()
{
    static const QStringList candidates = {QStringLiteral("nvme0n1"), QStringLiteral("nvme1n1"), QStringLiteral("nvme2n1")};
    m_life = readLife(candidates);
    m_refreshed = true;
}

void SmartSource::discover(QList<SensorInfo> &out)
{
    if (!m_refreshed)
        refresh();
    for (auto it = m_life.constBegin(); it != m_life.constEnd(); ++it) {
        SensorInfo info;
        info.key = QStringLiteral("smart/%1/life_remaining").arg(it.key());
        info.name = QStringLiteral("%1 life remaining").arg(it.key());
        info.group = QStringLiteral("Drives");
        info.unit = QStringLiteral("%");
        out.append(info);
    }
}

void SmartSource::read(const QSet<QString> &wanted, double nowSec, QHash<QString, Reading> &out)
{
    if (!m_refreshed || nowSec - m_lastRefresh >= 600) {
        refresh();
        m_lastRefresh = nowSec;
    }
    for (const QString &key : wanted) {
        if (!key.startsWith(QLatin1String("smart/")))
            continue;
        const QString disk = key.split(QLatin1Char('/')).value(1);
        const auto it = m_life.constFind(disk);
        out.insert(key, it == m_life.constEnd() ? Reading::fail(ReadStatus::Unavailable) : Reading::num(it.value()));
    }
}
