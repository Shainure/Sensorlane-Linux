// SPDX-License-Identifier: GPL-3.0-or-later
// The built-in sensor sources. Each reads one kind of kernel file; see the .cpp files.
#pragma once

#include "sensor.h"
#include "sysfs.h"

#include <QHash>
#include <QList>
#include <QStringList>

#include <memory>
#include <vector>

// hwmon chips: temperatures, fans, voltages, currents, power, frequencies, humidity.
// Keys: hwmon/<chip>@<anchor>/<channel>, where anchor is the PCI address of the device
// when it has one (duplicates get a "#n" suffix).
class HwmonSource : public SensorSource
{
public:
    explicit HwmonSource(Sysfs fs) : m_fs(std::move(fs)) {}
    void discover(QList<SensorInfo> &out) override;
    void read(const QSet<QString> &wanted, double nowSec, QHash<QString, Reading> &out) override;

private:
    struct Channel { QString path; double scale; };
    Sysfs m_fs;
    QHash<QString, Channel> m_channels;  // key -> file and scale
};

// Thermal zones (none on some machines, e.g. this one). Keys: thermal/<type>/<n>.
class ThermalSource : public SensorSource
{
public:
    explicit ThermalSource(Sysfs fs) : m_fs(std::move(fs)) {}
    void discover(QList<SensorInfo> &out) override;
    void read(const QSet<QString> &wanted, double nowSec, QHash<QString, Reading> &out) override;

private:
    Sysfs m_fs;
    QHash<QString, QString> m_paths;
};

// CPU load from /proc/stat (busy percent, total and per core) and clocks from cpufreq.
// Keys: cpu/total, cpu/core<N>, cpufreq/core<N>.
class CpuSource : public SensorSource
{
public:
    explicit CpuSource(Sysfs fs) : m_fs(std::move(fs)) {}
    void discover(QList<SensorInfo> &out) override;
    void read(const QSet<QString> &wanted, double nowSec, QHash<QString, Reading> &out) override;

private:
    struct Counters { double busy = 0, total = 0; };
    Sysfs m_fs;
    QHash<QString, Counters> m_prev;      // by cpu name ("cpu", "cpu0", ...)
    QHash<QString, QString> m_freqPaths;  // cpufreq/core<N> key -> scaling_cur_freq file
    double m_lastRead = -1e9;
};

// Memory and swap from /proc/meminfo. Keys: mem/*, swap/*.
class MemorySource : public SensorSource
{
public:
    explicit MemorySource(Sysfs fs) : m_fs(std::move(fs)) {}
    void discover(QList<SensorInfo> &out) override;
    void read(const QSet<QString> &wanted, double nowSec, QHash<QString, Reading> &out) override;

private:
    Sysfs m_fs;
};

// Uptime from /proc/uptime. Keys: uptime/seconds (number), uptime/text (text).
class UptimeSource : public SensorSource
{
public:
    explicit UptimeSource(Sysfs fs) : m_fs(std::move(fs)) {}
    void discover(QList<SensorInfo> &out) override;
    void read(const QSet<QString> &wanted, double nowSec, QHash<QString, Reading> &out) override;

private:
    Sysfs m_fs;
};

// Whole disks: read/write rates and busy percent from /proc/diskstats.
// Keys: disk/<name>/read_mibps, write_mibps, busy_percent.
class DiskSource : public SensorSource
{
public:
    explicit DiskSource(Sysfs fs) : m_fs(std::move(fs)) {}
    void discover(QList<SensorInfo> &out) override;
    void read(const QSet<QString> &wanted, double nowSec, QHash<QString, Reading> &out) override;

private:
    struct Counters { double sectorsRead = 0, sectorsWritten = 0, ioMs = 0; };
    Sysfs m_fs;
    QHash<QString, Counters> m_prev;
    QHash<QString, double> m_lastRead;
    QList<QString> m_disks;
};

// Mounted file systems (usage) through QStorageInfo. Keys: volume/<name>/used_percent,
// volume/<name>/free_gb. Not read from sysfs, so tests of it use the live machine.
class StorageSource : public SensorSource
{
public:
    void discover(QList<SensorInfo> &out) override;
    void read(const QSet<QString> &wanted, double nowSec, QHash<QString, Reading> &out) override;

private:
    QHash<QString, QString> m_mounts;  // key prefix "volume/<name>" -> mount path
};

// Network interfaces (except loopback): up or down, and download/upload rates in KiB/s.
// Keys: net/<iface>/state (text), down_kibps, up_kibps.
class NetworkSource : public SensorSource
{
public:
    explicit NetworkSource(Sysfs fs) : m_fs(std::move(fs)) {}
    void discover(QList<SensorInfo> &out) override;
    void read(const QSet<QString> &wanted, double nowSec, QHash<QString, Reading> &out) override;

private:
    struct Counters { double rx = 0, tx = 0; };
    Sysfs m_fs;
    QHash<QString, Counters> m_prev;
    QHash<QString, double> m_lastRead;
    QStringList m_ifaces;
};

// AMD GPUs from amdgpu's sysfs (usage and VRAM). Temperatures, clocks and power come
// from the hwmon source. Keys: gpu/<pci>/busy_percent, vram_used_gib, vram_total_gib,
// vram_percent.
class AmdGpuSource : public SensorSource
{
public:
    explicit AmdGpuSource(Sysfs fs) : m_fs(std::move(fs)) {}
    void discover(QList<SensorInfo> &out) override;
    void read(const QSet<QString> &wanted, double nowSec, QHash<QString, Reading> &out) override;

private:
    struct Card { QString device; QString pci; };
    Sysfs m_fs;
    QHash<QString, Card> m_cards;  // by pci
};

// The local time as text. Key: clock/time.
class ClockSource : public SensorSource
{
public:
    void discover(QList<SensorInfo> &out) override;
    void read(const QSet<QString> &wanted, double nowSec, QHash<QString, Reading> &out) override;
};

// CPU package power in watts (RAPL). Key: power/cpu_package. Root-only until the install script runs.
class PowerSource : public SensorSource
{
public:
    explicit PowerSource(Sysfs fs) : m_fs(std::move(fs)) {}
    void discover(QList<SensorInfo> &out) override;
    void read(const QSet<QString> &wanted, double nowSec, QHash<QString, Reading> &out) override;

private:
    Sysfs m_fs;
    double m_lastEnergy = 0;
    double m_lastRead = 0;
    bool m_haveLast = false;
};

// NVMe life remaining, from UDisks (no root). Keys: smart/<disk>/life_remaining. Refreshed every 10 minutes.
class SmartSource : public SensorSource
{
public:
    void discover(QList<SensorInfo> &out) override;
    void read(const QSet<QString> &wanted, double nowSec, QHash<QString, Reading> &out) override;

private:
    void refresh();
    QHash<QString, double> m_life;
    bool m_refreshed = false;
    double m_lastRefresh = 0;
};

// The sources a default hub uses, over the given roots. Home Assistant is included; it reads
// nothing until ~/.config/sensorlane/homeassistant.json exists.
std::vector<std::unique_ptr<SensorSource>> defaultSources(const Sysfs &fs);
