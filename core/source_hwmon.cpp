// SPDX-License-Identifier: GPL-3.0-or-later
// hwmon chips: the kernel's hwmonN folders, one sensor per {kind}{N}_input file.
// Values are scaled to °C, RPM, V, A, W, MHz and %. Written from the sysfs layout (see
// docs/findings.md section 1); not a copy of InfoPanel's code.
#include "sources.h"
#include "names.h"

#include <QFileInfo>
#include <QRegularExpression>

namespace {

const QRegularExpression pciPattern(QStringLiteral("^[0-9a-f]{4}:[0-9a-f]{2}:[0-9a-f]{2}\\.[0-7]$"));
const QRegularExpression channelPattern(
    QStringLiteral("^(temp|fan|in|curr|power|freq|humidity)([0-9]+)_(input|average)$"));

struct Unit { const char *unit; double scale; };

Unit unitOf(const QString &kind)
{
    if (kind == QLatin1String("temp"))     return {"°C", 1000};
    if (kind == QLatin1String("fan"))      return {"RPM", 1};
    if (kind == QLatin1String("in"))       return {"V", 1000};
    if (kind == QLatin1String("curr"))     return {"A", 1000};
    if (kind == QLatin1String("power"))    return {"W", 1000000};
    if (kind == QLatin1String("freq"))     return {"MHz", 1000000};
    /* humidity */                         return {"%", 1000};
}

// The last PCI address in a device's real path: the device's own function, or its owner
// (an NVMe controller sits under a PCI function). Empty when there is none.
QString pciAddressOf(const QString &realDevice)
{
    const QStringList parts = realDevice.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (auto it = parts.crbegin(); it != parts.crend(); ++it) {
        if (pciPattern.match(*it).hasMatch())
            return *it;
    }
    return {};
}

}  // namespace

void HwmonSource::discover(QList<SensorInfo> &out)
{
    m_channels.clear();
    const QString base = m_fs.sys(QStringLiteral("class/hwmon"));
    QSet<QString> usedKeys;

    // Devices behind one PCI address (two SATA drives' temperatures) are told apart by their own bus name
    // (ata1, ata2, 1-0051), which does not change between boots. Found first, so every such device gets one.
    QHash<QString, int> devicesPerAnchor;
    for (const QString &entry : m_fs.list(base)) {
        if (entry.startsWith(QLatin1String("hwmon")))
            devicesPerAnchor[pciAddressOf(Sysfs::realPath(base + QLatin1Char('/') + entry + QLatin1String("/device")))]++;
    }

    for (const QString &entry : m_fs.list(base)) {
        if (!entry.startsWith(QLatin1String("hwmon")))
            continue;
        const QString dir = base + QLatin1Char('/') + entry;
        QString chipName;
        if (m_fs.readFile(dir + QLatin1String("/name"), chipName) != Sysfs::Status::Ok || chipName.isEmpty())
            continue;
        const QString chip = QString(chipName).replace(QLatin1Char(' '), QLatin1Char('_'))
                                              .replace(QLatin1Char('/'), QLatin1Char('_'));

        // The anchor: the PCI address of the device, else the hwmon number (unstable across boots).
        const QString device = Sysfs::realPath(dir + QLatin1String("/device"));
        QString anchor = pciAddressOf(device);
        if (anchor.isEmpty()) {
            // No PCI address (a board chip on the ISA or platform bus): the device's own folder name is
            // stable across boots (e.g. nct6775.2592); the hwmon number is not.
            anchor = device.isEmpty() ? entry : QFileInfo(device).fileName();
        }

        if (!pciAddressOf(device).isEmpty() && devicesPerAnchor.value(anchor) > 1) {
            const QString own = QFileInfo(device).fileName();
            // The port name (ataN) when the path has one, else the device's own folder name.
            static const QRegularExpression port(QStringLiteral("^ata[0-9]+$"));
            QString tail = own;
            for (const QString &part : device.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
                if (port.match(part).hasMatch())
                    tail = part;
            }
            anchor += QLatin1Char('~') + tail;
        }

        // The group: the device's name, with its address. A drive temperature is grouped by its port (ataN).
        const QString shortAddress = anchor.contains(QLatin1Char('~'))
                                         ? anchor.section(QLatin1Char('~'), 1)
                                         : (pciAddressOf(device).isEmpty() ? anchor : pciAddressOf(device).mid(5));
        const bool namedByDevice = chip != QLatin1String("drivetemp") && chip != QLatin1String("spd5118");
        const QString pciName = namedByDevice && !pciAddressOf(device).isEmpty() ? pciDeviceName(pciAddressOf(device), m_fs.sys(QStringLiteral("bus/pci/devices"))) : QString();
        const QString group = chipGroupName(chip, pciName, shortAddress);

        const QStringList files = m_fs.list(dir);
        for (const QString &file : files) {
            const auto match = channelPattern.match(file);
            if (!match.hasMatch())
                continue;
            const QString kind = match.captured(1);
            const QString index = match.captured(2);
            const QString suffix = match.captured(3);
            if (suffix == QLatin1String("average") &&
                (kind != QLatin1String("power") || files.contains(QStringLiteral("power%1_input").arg(index))))
                continue;  // the average is only for devices with no instant power reading

            const QString channel = kind + index;
            QString label;
            if (m_fs.readFile(dir + QLatin1Char('/') + channel + QLatin1String("_label"), label) != Sysfs::Status::Ok)
                label.clear();

            QString key = QStringLiteral("hwmon/%1@%2/%3").arg(chip, anchor, channel);
            for (int n = 2; usedKeys.contains(key); ++n)
                key = QStringLiteral("hwmon/%1@%2#%3/%4").arg(chip, anchor).arg(n).arg(channel);
            usedKeys.insert(key);

            const Unit unit = unitOf(kind);
            SensorInfo info;
            info.key = key;
            info.name = channelName(kind, label, index);
            info.group = group;
            // A drive's or an NVMe's temperature changes slowly, and reading it is slow: once in 30 seconds.
            if (chip == QLatin1String("drivetemp") || chip == QLatin1String("nvme"))
                info.minInterval = 30;
            info.unit = QString::fromUtf8(unit.unit);
            out.append(info);
            m_channels.insert(key, Channel{dir + QLatin1Char('/') + file, unit.scale});
        }
    }
}

void HwmonSource::read(const QSet<QString> &wanted, double /*nowSec*/, QHash<QString, Reading> &out)
{
    for (const QString &key : wanted) {
        const auto it = m_channels.constFind(key);
        if (it == m_channels.constEnd())
            continue;
        QString text;
        switch (m_fs.readFile(it->path, text)) {
        case Sysfs::Status::Ok: {
            bool ok = false;
            const double raw = text.toDouble(&ok);
            out.insert(key, ok ? Reading::num(raw / it->scale) : Reading::fail(ReadStatus::Failed));
            break;
        }
        case Sysfs::Status::Missing:
            out.insert(key, Reading::fail(ReadStatus::Unavailable));
            break;
        case Sysfs::Status::Denied:
            out.insert(key, Reading::fail(ReadStatus::Denied));
            break;
        case Sysfs::Status::Failed:
            out.insert(key, Reading::fail(ReadStatus::Failed));
            break;
        }
    }
}
