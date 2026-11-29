// SPDX-License-Identifier: GPL-3.0-or-later
// Drives: whole-disk rates and busy percent from /proc/diskstats, and mounted volumes'
// usage from QStorageInfo.
#include "sources.h"

#include <QStorageInfo>
#include <QStringList>

#include <utility>

namespace {

constexpr double SectorBytes = 512.0;
constexpr double MiB = 1024.0 * 1024.0;
constexpr double GiB = 1024.0 * 1024.0 * 1024.0;

// Whole disks only: the virtual block devices (loop, RAM, zram, device-mapper, RAID, optical)
// are left out. Partitions are not under /sys/block at all.
bool isVirtualDisk(const QString &name)
{
    static const char *const prefixes[] = {"loop", "ram", "zram", "dm-", "md", "sr", "zd", "fd", "nbd"};
    for (const char *p : prefixes) {
        if (name.startsWith(QLatin1String(p)))
            return true;
    }
    return false;
}

// The file systems worth showing (an allow-list: tmpfs, overlay, squashfs and the like are not).
bool isRealFileSystem(const QString &type)
{
    static const QStringList types = {
        QStringLiteral("ext2"), QStringLiteral("ext3"), QStringLiteral("ext4"),
        QStringLiteral("btrfs"), QStringLiteral("xfs"), QStringLiteral("f2fs"),
        QStringLiteral("vfat"), QStringLiteral("exfat"), QStringLiteral("ntfs"),
        QStringLiteral("ntfs3"), QStringLiteral("zfs"),
    };
    return types.contains(type);
}

}  // namespace

// ---- Disks ----

void DiskSource::discover(QList<SensorInfo> &out)
{
    m_disks.clear();
    for (const QString &name : m_fs.list(m_fs.sys(QStringLiteral("block")))) {
        if (isVirtualDisk(name))
            continue;
        m_disks.append(name);
        const QString group = QStringLiteral("Drives");
        const QString label = QStringLiteral("Disk %1").arg(name);
        SensorInfo read;
        read.key = QStringLiteral("disk/%1/read_mibps").arg(name);
        read.name = label + QStringLiteral(" read");
        read.group = group;
        read.unit = QStringLiteral("MiB/s");
        out.append(read);
        SensorInfo write = read;
        write.key = QStringLiteral("disk/%1/write_mibps").arg(name);
        write.name = label + QStringLiteral(" write");
        out.append(write);
        SensorInfo busy = read;
        busy.key = QStringLiteral("disk/%1/busy_percent").arg(name);
        busy.name = label + QStringLiteral(" busy");
        busy.unit = QStringLiteral("%");
        out.append(busy);
    }
}

void DiskSource::read(const QSet<QString> &wanted, double nowSec, QHash<QString, Reading> &out)
{
    // Counters, per disk, from /proc/diskstats: sectors read (field 6), sectors written
    // (field 10) and milliseconds doing I/O (field 13), counting from 1 after the name.
    QString text;
    const bool haveStats = m_fs.readProc(QStringLiteral("diskstats"), text) == Sysfs::Status::Ok;
    QHash<QString, Counters> now;
    if (haveStats) {
        for (const QString &line : text.split(QLatin1Char('\n'))) {
            const QStringList f = line.simplified().split(QLatin1Char(' '));
            if (f.size() < 13)
                continue;
            bool ok1 = false, ok2 = false, ok3 = false;
            const double sr = f.at(5).toDouble(&ok1);
            const double sw = f.at(9).toDouble(&ok2);
            const double io = f.at(12).toDouble(&ok3);
            if (ok1 && ok2 && ok3)
                now.insert(f.at(2), Counters{sr, sw, io});
        }
    }

    QSet<QString> disks;
    for (const QString &key : wanted) {
        if (!key.startsWith(QLatin1String("disk/")))
            continue;
        const QStringList parts = key.split(QLatin1Char('/'));
        const QString name = parts.value(1);
        disks.insert(name);
        const QString what = parts.value(2);

        const auto counters = now.constFind(name);
        const auto prev = m_prev.constFind(name);
        const double dt = nowSec - m_lastRead.value(name, -1e9);
        // A rate needs the previous read a little while ago: not after a gap.
        const bool usable = counters != now.constEnd() && prev != m_prev.constEnd() && dt > 0 && dt <= 2.5
                            && counters->sectorsRead >= prev->sectorsRead && counters->sectorsWritten >= prev->sectorsWritten;
        if (!usable) {
            out.insert(key, Reading::fail(ReadStatus::Unavailable));
            continue;
        }
        if (what == QLatin1String("read_mibps"))
            out.insert(key, Reading::num((counters->sectorsRead - prev->sectorsRead) * SectorBytes / MiB / dt));
        else if (what == QLatin1String("write_mibps"))
            out.insert(key, Reading::num((counters->sectorsWritten - prev->sectorsWritten) * SectorBytes / MiB / dt));
        else if (what == QLatin1String("busy_percent"))
            out.insert(key, Reading::num(qMin(100.0, (counters->ioMs - prev->ioMs) / (dt * 1000.0) * 100.0)));
        else
            out.insert(key, Reading::fail(ReadStatus::Unavailable));
    }
    // Store the counters of the disks read this round, for the next one.
    for (const QString &name : std::as_const(disks)) {
        const auto counters = now.constFind(name);
        if (counters != now.constEnd()) {
            m_prev.insert(name, *counters);
            m_lastRead.insert(name, nowSec);
        }
    }
}

// ---- Mounted volumes ----

void StorageSource::discover(QList<SensorInfo> &out)
{
    m_mounts.clear();
    const QList<QStorageInfo> volumes = QStorageInfo::mountedVolumes();
    for (const QStorageInfo &volume : volumes) {
        if (!volume.isValid() || !volume.isReady() || volume.bytesTotal() <= 0)
            continue;
        if (!isRealFileSystem(QString::fromUtf8(volume.fileSystemType())))
            continue;
        const QString path = volume.rootPath();
        QString name = path == QLatin1String("/") ? QStringLiteral("root")
                                                  : QString(path).mid(1).replace(QLatin1Char('/'), QLatin1Char('_'));
        const QString prefix = QStringLiteral("volume/%1").arg(name);
        if (m_mounts.contains(prefix))
            continue;
        m_mounts.insert(prefix, path);

        const QString label = volume.displayName().isEmpty() ? path : volume.displayName();
        SensorInfo used;
        used.key = prefix + QLatin1String("/used_percent");
        used.name = label + QStringLiteral(" used");
        used.group = QStringLiteral("Drives");
        used.unit = QStringLiteral("%");
        out.append(used);
        SensorInfo free = used;
        free.key = prefix + QLatin1String("/free_gib");
        free.name = label + QStringLiteral(" free");
        free.unit = QStringLiteral("GiB");
        out.append(free);
    }
}

void StorageSource::read(const QSet<QString> &wanted, double, QHash<QString, Reading> &out)
{
    for (const QString &key : wanted) {
        if (!key.startsWith(QLatin1String("volume/")))
            continue;
        const int slash = key.lastIndexOf(QLatin1Char('/'));
        const QString prefix = key.left(slash);
        const auto path = m_mounts.constFind(prefix);
        if (path == m_mounts.constEnd()) {
            out.insert(key, Reading::fail(ReadStatus::Unavailable));
            continue;
        }
        QStorageInfo volume(*path);
        volume.refresh();
        if (!volume.isValid() || !volume.isReady() || volume.bytesTotal() <= 0) {
            out.insert(key, Reading::fail(ReadStatus::Unavailable));
            continue;
        }
        const double total = static_cast<double>(volume.bytesTotal());
        const double free = static_cast<double>(volume.bytesAvailable());
        if (key.endsWith(QLatin1String("/used_percent")))
            out.insert(key, Reading::num(100.0 * (total - free) / total));
        else if (key.endsWith(QLatin1String("/free_gib")))
            out.insert(key, Reading::num(free / GiB));
        else
            out.insert(key, Reading::fail(ReadStatus::Unavailable));
    }
}
