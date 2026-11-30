// SPDX-License-Identifier: GPL-3.0-or-later
// AMD GPUs from amdgpu's sysfs: busy percent and VRAM. (Temperatures, clocks and power are
// read by the hwmon source from the same card.)
#include "names.h"
#include "sources.h"

#include <QRegularExpression>
#include <QStringList>

namespace {

const QRegularExpression cardPattern(QStringLiteral("^card[0-9]+$"));
const QRegularExpression pciPattern(QStringLiteral("^[0-9a-f]{4}:[0-9a-f]{2}:[0-9a-f]{2}\\.[0-7]$"));
constexpr double GiB = 1024.0 * 1024.0 * 1024.0;

QString pciOf(const QString &realDevice)
{
    const QStringList parts = realDevice.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (auto it = parts.crbegin(); it != parts.crend(); ++it) {
        if (pciPattern.match(*it).hasMatch())
            return *it;
    }
    return {};
}

}  // namespace

void AmdGpuSource::discover(QList<SensorInfo> &out)
{
    m_cards.clear();
    const QString base = m_fs.sys(QStringLiteral("class/drm"));
    for (const QString &entry : m_fs.list(base)) {
        if (!cardPattern.match(entry).hasMatch())
            continue;
        const QString device = base + QLatin1Char('/') + entry + QLatin1String("/device");
        QString vendor;
        if (m_fs.readFile(device + QLatin1String("/vendor"), vendor) != Sysfs::Status::Ok || vendor != QLatin1String("0x1002"))
            continue;
        const QString pci = pciOf(Sysfs::realPath(device));
        if (pci.isEmpty() || m_cards.contains(pci))
            continue;
        m_cards.insert(pci, Card{device, pci});

        const QString prefix = QStringLiteral("gpu/%1/").arg(pci);
        // Grouped by the card (its name and PCI address), so two cards are told apart.
        const QString group = chipGroupName(QStringLiteral("amdgpu"),
                                            pciDeviceName(pci, m_fs.sys(QStringLiteral("bus/pci/devices"))),
                                            pci.mid(5));
        SensorInfo busy;
        busy.key = prefix + QLatin1String("busy_percent");
        busy.name = QStringLiteral("Usage");
        busy.group = group;
        busy.unit = QStringLiteral("%");
        out.append(busy);
        SensorInfo used = busy;
        used.key = prefix + QLatin1String("vram_used_gib");
        used.name = QStringLiteral("VRAM used");
        used.unit = QStringLiteral("GiB");
        out.append(used);
        SensorInfo total = used;
        total.key = prefix + QLatin1String("vram_total_gib");
        total.name = QStringLiteral("VRAM total");
        out.append(total);
        SensorInfo percent = busy;
        percent.key = prefix + QLatin1String("vram_percent");
        percent.name = QStringLiteral("VRAM used %");
        out.append(percent);
    }
}

void AmdGpuSource::read(const QSet<QString> &wanted, double, QHash<QString, Reading> &out)
{
    for (const QString &key : wanted) {
        if (!key.startsWith(QLatin1String("gpu/")))
            continue;
        const QStringList parts = key.split(QLatin1Char('/'));
        const auto card = m_cards.constFind(parts.value(1));
        if (card == m_cards.constEnd()) {
            out.insert(key, Reading::fail(ReadStatus::Unavailable));
            continue;
        }
        const QString what = parts.value(2);
        QString text;
        bool ok = false;
        double value = 0;
        if (what == QLatin1String("busy_percent")) {
            ok = m_fs.readFile(card->device + QLatin1String("/gpu_busy_percent"), text) == Sysfs::Status::Ok;
            value = text.toDouble(&ok);
        } else {
            const bool used = what.startsWith(QLatin1String("vram_used"));
            const bool totalWanted = what.startsWith(QLatin1String("vram_total"));
            const bool percentWanted = what == QLatin1String("vram_percent");
            double usedBytes = 0, totalBytes = 0;
            bool okUsed = m_fs.readFile(card->device + QLatin1String("/mem_info_vram_used"), text) == Sysfs::Status::Ok;
            usedBytes = text.toDouble(&okUsed);
            bool okTotal = m_fs.readFile(card->device + QLatin1String("/mem_info_vram_total"), text) == Sysfs::Status::Ok;
            totalBytes = text.toDouble(&okTotal);
            ok = okUsed && okTotal && totalBytes > 0;
            if (used)               value = usedBytes / GiB;
            else if (totalWanted)   value = totalBytes / GiB;
            else if (percentWanted) value = 100.0 * usedBytes / totalBytes;
            else                    ok = false;
        }
        out.insert(key, ok ? Reading::num(value) : Reading::fail(ReadStatus::Unavailable));
    }
}
