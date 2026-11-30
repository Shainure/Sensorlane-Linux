// SPDX-License-Identifier: GPL-3.0-or-later
// Names people can read, for sensors and the devices they belong to. The keys stay as they are (a key
// never changes, so profiles keep working); these names are what the picker and the sensor list show.
#pragma once

#include <QHash>
#include <QString>

// The device at a PCI address, as the PCI ID database names it: "AMD Radeon RX 9070/9070 XT/9070 GRE".
// Empty when the address, or the database, is not there. `pciRoot` and `idsFile` are for tests.
QString pciDeviceName(const QString &address,
                      const QString &pciRoot = QStringLiteral("/sys/bus/pci/devices"),
                      const QString &idsFile = QString());

// The CPU's model, as /proc/cpuinfo gives it ("AMD Ryzen 9 7950X"), and the motherboard's name.
QString cpuModelName(const QString &cpuinfoFile = QStringLiteral("/proc/cpuinfo"));
QString boardName(const QString &dmiDir = QStringLiteral("/sys/class/dmi/id"));

// The name of one reading: "Junction temperature", "Fan 1", "Core voltage". `kind` is the hwmon kind
// (temp, fan, in, curr, power, freq), `label` the chip's own label (may be empty), `index` the channel number.
QString channelName(const QString &kind, const QString &label, const QString &index);

// The names the user gave sensors, stored in ~/.config/sensorlane/sensor-names.json (key -> name). Names
// belong to this machine, not to a profile: a profile keeps its sensor keys.
QHash<QString, QString> sensorRenames();
bool saveSensorRenames(const QHash<QString, QString> &renames, QString *error = nullptr);

// The group heading for a hwmon chip: the device's name when it has one, else a plain name for the chip.
// `shortAddress` is the device's PCI address without the domain ("03:00.0"), or the device's folder name.
QString chipGroupName(const QString &chip, const QString &pciName, const QString &shortAddress);
