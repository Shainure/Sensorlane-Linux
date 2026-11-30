// SPDX-License-Identifier: GPL-3.0-or-later
#include "names.h"

#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QFile>
#include <QHash>
#include <QRegularExpression>
#include <QStringList>

namespace {

QString capitalised(QString s)
{
    if (!s.isEmpty())
        s[0] = s[0].toUpper();
    return s;
}

// The database's name for a vendor or device: the part in brackets when there is one ("[AMD/ATI]", "[Radeon RX 9070]").
QString bracketed(const QString &name)
{
    static const QRegularExpression re(QStringLiteral("\\[([^\\]]+)\\]"));
    const auto m = re.match(name);
    return m.hasMatch() ? m.captured(1) : name;
}

// The short vendor: "AMD" for "Advanced Micro Devices, Inc. [AMD/ATI]", "Intel" for "Intel Corporation".
QString shortVendor(const QString &vendor)
{
    const QString inBrackets = bracketed(vendor);
    const QString first = inBrackets.split(QLatin1Char('/')).first();
    return first.split(QLatin1Char(' ')).first().remove(QLatin1Char(','));
}

}  // namespace

QString pciDeviceName(const QString &address, const QString &pciRoot, const QString &idsFile)
{
    const QString dir = pciRoot + QLatin1Char('/') + address;
    QFile vendorFile(dir + QStringLiteral("/vendor"));
    QFile deviceFile(dir + QStringLiteral("/device"));
    if (!vendorFile.open(QIODevice::ReadOnly) || !deviceFile.open(QIODevice::ReadOnly))
        return {};
    const QString vendorId = QString::fromUtf8(vendorFile.readAll()).trimmed().remove(QStringLiteral("0x"));
    const QString deviceId = QString::fromUtf8(deviceFile.readAll()).trimmed().remove(QStringLiteral("0x"));

    QStringList candidates;
    if (!idsFile.isEmpty())
        candidates << idsFile;
    candidates << QStringLiteral("/usr/share/hwdata/pci.ids") << QStringLiteral("/usr/share/misc/pci.ids");
    for (const QString &path : candidates) {
        QFile ids(path);
        if (!ids.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        // The database lists vendors at the start of a line, and each vendor's devices indented below it.
        QString vendor;
        QString device;
        bool inVendor = false;
        while (!ids.atEnd()) {
            const QString line = QString::fromUtf8(ids.readLine()).remove(QLatin1Char('\n'));
            if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
                continue;
            if (!line.startsWith(QLatin1Char('\t'))) {
                inVendor = line.left(4) == vendorId;
                if (inVendor)
                    vendor = line.mid(6).trimmed();
                continue;
            }
            if (inVendor && line.mid(1, 4) == deviceId) {
                device = line.mid(7).trimmed();
                break;
            }
            if (line.startsWith(QLatin1Char('\t')) && !inVendor)
                continue;
        }
        if (vendor.isEmpty())
            continue;
        const QString deviceShort = device.isEmpty() ? QStringLiteral("device %1").arg(deviceId) : bracketed(device);
        // A device name that already starts with the vendor is not given the vendor twice.
        if (deviceShort.startsWith(shortVendor(vendor), Qt::CaseInsensitive))
            return deviceShort;
        return shortVendor(vendor) + QLatin1Char(' ') + deviceShort;
    }
    return {};
}

QString cpuModelName(const QString &cpuinfoFile)
{
    QFile file(cpuinfoFile);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine());
        if (line.startsWith(QStringLiteral("model name"))) {
            QString name = line.section(QLatin1Char(':'), 1).trimmed();
            name.remove(QStringLiteral("(R)")).remove(QStringLiteral("(TM)"));
            return name.section(QStringLiteral(" @ "), 0, 0).simplified();
        }
    }
    return {};
}

QString boardName(const QString &dmiDir)
{
    QFile vendor(dmiDir + QStringLiteral("/board_vendor"));
    QFile board(dmiDir + QStringLiteral("/board_name"));
    if (!board.open(QIODevice::ReadOnly))
        return {};
    const QString name = QString::fromUtf8(board.readAll()).trimmed();
    QString maker;
    if (vendor.open(QIODevice::ReadOnly))
        maker = QString::fromUtf8(vendor.readAll()).trimmed();
    maker = maker.section(QLatin1Char(' '), 0, 0);
    if (name.startsWith(maker, Qt::CaseInsensitive) || maker.isEmpty())
        return name;
    return maker + QLatin1Char(' ') + name;
}

QString channelName(const QString &kind, const QString &label, const QString &index)
{
    // Labels the drivers give, that are not clear on their own.
    static const QHash<QString, QString> known = {
        {QStringLiteral("sclk"), QStringLiteral("Core clock")},
        {QStringLiteral("mclk"), QStringLiteral("Memory clock")},
        {QStringLiteral("vddgfx"), QStringLiteral("Core voltage")},
        {QStringLiteral("vddnb"), QStringLiteral("SoC voltage")},
        {QStringLiteral("PPT"), QStringLiteral("Package power")},
        {QStringLiteral("edge"), QStringLiteral("Edge temperature")},
        {QStringLiteral("junction"), QStringLiteral("Junction temperature")},
        {QStringLiteral("mem"), QStringLiteral("Memory temperature")},
    };
    if (known.contains(label))
        return known.value(label);

    const QString channel = kind + index;
    const bool generic = label.isEmpty() || label == channel;
    if (kind == QLatin1String("temp"))
        return generic ? QStringLiteral("Temperature %1").arg(index) : capitalised(label) + QStringLiteral(" temperature");
    if (kind == QLatin1String("fan"))
        return generic ? QStringLiteral("Fan %1").arg(index) : capitalised(label);
    if (kind == QLatin1String("in"))
        return generic ? QStringLiteral("Voltage %1").arg(index) : capitalised(label) + QStringLiteral(" voltage");
    if (kind == QLatin1String("curr"))
        return generic ? QStringLiteral("Current %1").arg(index) : capitalised(label) + QStringLiteral(" current");
    if (kind == QLatin1String("power"))
        return generic ? QStringLiteral("Power %1").arg(index) : capitalised(label) + QStringLiteral(" power");
    if (kind == QLatin1String("freq"))
        return generic ? QStringLiteral("Clock %1").arg(index) : capitalised(label) + QStringLiteral(" clock");
    return generic ? channel : capitalised(label);
}

QString chipGroupName(const QString &chip, const QString &pciName, const QString &shortAddress)
{
    // Chips that are one per computer: the CPU and the motherboard.
    if (chip == QLatin1String("k10temp")) {
        const QString cpu = cpuModelName();
        return cpu.isEmpty() ? QStringLiteral("CPU") : QStringLiteral("CPU: ") + cpu;
    }
    if (chip.startsWith(QLatin1String("nct")) || chip == QLatin1String("asus")) {
        const QString board = boardName();
        return board.isEmpty() ? QStringLiteral("Motherboard") : QStringLiteral("Motherboard: ") + board;
    }
    // A device on the PCI bus: its own name, with its address so two of the same kind can be told apart.
    if (!pciName.isEmpty())
        return shortAddress.isEmpty() ? pciName : pciName + QStringLiteral(" (") + shortAddress + QLatin1Char(')');
    // Other chips: a plain name for the kind of chip, with the device's folder name when there can be more than one.
    static const QHash<QString, QString> kinds = {
        {QStringLiteral("drivetemp"), QStringLiteral("Drive")},
        {QStringLiteral("spd5118"), QStringLiteral("Memory module")},
        {QStringLiteral("nvme"), QStringLiteral("NVMe drive")},
    };
    const QString base = kinds.value(chip, chip);
    return shortAddress.isEmpty() ? base : base + QStringLiteral(" (") + shortAddress + QLatin1Char(')');
}

namespace {
QString renamesPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/sensorlane/sensor-names.json");
}
}  // namespace

QHash<QString, QString> sensorRenames()
{
    QHash<QString, QString> out;
    QFile file(renamesPath());
    if (!file.open(QIODevice::ReadOnly))
        return out;
    const QJsonObject o = QJsonDocument::fromJson(file.readAll()).object();
    for (auto it = o.constBegin(); it != o.constEnd(); ++it)
        if (it.value().isString() && !it.value().toString().trimmed().isEmpty())
            out.insert(it.key(), it.value().toString().trimmed());
    return out;
}

bool saveSensorRenames(const QHash<QString, QString> &renames, QString *error)
{
    QJsonObject o;
    for (auto it = renames.constBegin(); it != renames.constEnd(); ++it)
        o.insert(it.key(), it.value());
    QDir().mkpath(QFileInfo(renamesPath()).absolutePath());
    QFile file(renamesPath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = QStringLiteral("cannot write %1").arg(renamesPath());
        return false;
    }
    file.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
    return true;
}
