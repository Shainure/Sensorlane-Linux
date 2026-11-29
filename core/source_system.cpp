// SPDX-License-Identifier: GPL-3.0-or-later
// System sources: thermal zones, CPU load and clocks, memory, uptime.
#include "sources.h"
#include "homeassistant.h"

#include <QFileInfo>
#include <QRegularExpression>
#include <QStringList>

namespace {

// Parses "key: value kB" lines of /proc/meminfo into kB.
QHash<QString, double> parseMeminfo(const QString &text)
{
    QHash<QString, double> values;
    for (const QString &line : text.split(QLatin1Char('\n'))) {
        const int colon = line.indexOf(QLatin1Char(':'));
        if (colon < 0)
            continue;
        const QStringList rest = line.mid(colon + 1).simplified().split(QLatin1Char(' '));
        bool ok = false;
        const double kb = rest.value(0).toDouble(&ok);
        if (ok)
            values.insert(line.left(colon), kb);
    }
    return values;
}

constexpr double KiB = 1024.0;
constexpr double GiB = 1024.0 * 1024.0 * 1024.0;

}  // namespace

// ---- Thermal zones ----

void ThermalSource::discover(QList<SensorInfo> &out)
{
    m_paths.clear();
    const QString base = m_fs.sys(QStringLiteral("class/thermal"));
    static const QRegularExpression zone(QStringLiteral("^thermal_zone([0-9]+)$"));
    for (const QString &entry : m_fs.list(base)) {
        const auto match = zone.match(entry);
        if (!match.hasMatch())
            continue;
        const QString dir = base + QLatin1Char('/') + entry;
        QString type;
        if (m_fs.readFile(dir + QLatin1String("/type"), type) != Sysfs::Status::Ok || type.isEmpty())
            continue;
        if (!QFileInfo::exists(dir + QLatin1String("/temp")))
            continue;
        const QString key = QStringLiteral("thermal/%1/%2").arg(QString(type).replace(QLatin1Char(' '), QLatin1Char('_')),
                                                                 match.captured(1));
        m_paths.insert(key, dir + QLatin1String("/temp"));
        SensorInfo info;
        info.key = key;
        info.name = type;
        info.group = QStringLiteral("Thermal zones");
        info.unit = QStringLiteral("°C");
        out.append(info);
    }
}

void ThermalSource::read(const QSet<QString> &wanted, double, QHash<QString, Reading> &out)
{
    for (const QString &key : wanted) {
        const auto it = m_paths.constFind(key);
        if (it == m_paths.constEnd())
            continue;
        QString text;
        const Sysfs::Status status = m_fs.readFile(*it, text);
        bool ok = false;
        const double milli = text.toDouble(&ok);
        if (status == Sysfs::Status::Ok && ok)
            out.insert(key, Reading::num(milli / 1000.0));
        else
            out.insert(key, Reading::fail(status == Sysfs::Status::Denied ? ReadStatus::Denied
                                         : status == Sysfs::Status::Missing ? ReadStatus::Unavailable
                                         : ReadStatus::Failed));
    }
}

// ---- CPU ----

void CpuSource::discover(QList<SensorInfo> &out)
{
    m_freqPaths.clear();
    const QString stat = m_fs.proc(QStringLiteral("stat"));
    bool anyFreq = false;
    QString text;
    if (m_fs.readFile(stat, text) == Sysfs::Status::Ok) {
        for (const QString &line : text.split(QLatin1Char('\n'))) {
            const QString name = line.section(QLatin1Char(' '), 0, 0);
            if (!name.startsWith(QLatin1String("cpu")))
                continue;
            const bool total = name == QLatin1String("cpu");
            const QString key = total ? QStringLiteral("cpu/total")
                                      : QStringLiteral("cpu/core%1").arg(name.mid(3));
            SensorInfo info;
            info.key = key;
            info.name = total ? QStringLiteral("Total") : QStringLiteral("Core %1").arg(name.mid(3));
            info.group = QStringLiteral("CPU");
            info.unit = QStringLiteral("%");
            out.append(info);

            if (!total) {
                const QString freq = m_fs.sys(QStringLiteral("devices/system/cpu/%1/cpufreq/scaling_cur_freq").arg(name));
                if (QFileInfo::exists(freq)) {
                    const QString freqKey = QStringLiteral("cpufreq/core%1").arg(name.mid(3));
                    m_freqPaths.insert(freqKey, freq);
                    anyFreq = true;
                    SensorInfo f;
                    f.key = freqKey;
                    f.name = QStringLiteral("Core %1 clock").arg(name.mid(3));
                    f.group = QStringLiteral("CPU");
                    f.unit = QStringLiteral("MHz");
                    out.append(f);
                }
            }
        }
    }
    if (anyFreq) {
        SensorInfo avg;
        avg.key = QStringLiteral("cpufreq/avg");
        avg.name = QStringLiteral("Average clock");
        avg.group = QStringLiteral("CPU");
        avg.unit = QStringLiteral("MHz");
        out.append(avg);
    }
}

void CpuSource::read(const QSet<QString> &wanted, double nowSec, QHash<QString, Reading> &out)
{
    bool wantsLoad = false;
    for (const QString &key : wanted) {
        if (key.startsWith(QLatin1String("cpu/")))
            wantsLoad = true;
        if (key.startsWith(QLatin1String("cpufreq/"))) {
            const auto it = m_freqPaths.constFind(key);
            if (it == m_freqPaths.constEnd())
                continue;
            QString text;
            bool ok = false;
            const double khz = m_fs.readFile(*it, text) == Sysfs::Status::Ok ? text.toDouble(&ok) : 0;
            out.insert(key, ok ? Reading::num(khz / 1000.0) : Reading::fail(ReadStatus::Unavailable));
        }
    }
    if (wanted.contains(QLatin1String("cpufreq/avg"))) {
        double sum = 0;
        int n = 0;
        for (auto it = m_freqPaths.constBegin(); it != m_freqPaths.constEnd(); ++it) {
            QString text;
            bool ok = false;
            const double khz = m_fs.readFile(it.value(), text) == Sysfs::Status::Ok ? text.toDouble(&ok) : 0;
            if (ok) {
                sum += khz / 1000.0;
                ++n;
            }
        }
        out.insert(QStringLiteral("cpufreq/avg"), n > 0 ? Reading::num(sum / n) : Reading::fail(ReadStatus::Unavailable));
    }
    if (!wantsLoad)
        return;

    // A load is a difference of two reads: after a gap, the old counters are too old to use.
    const bool gap = nowSec - m_lastRead > 2.5;
    m_lastRead = nowSec;
    if (gap)
        m_prev.clear();

    QString text;
    if (m_fs.readFile(m_fs.proc(QStringLiteral("stat")), text) != Sysfs::Status::Ok) {
        for (const QString &key : wanted)
            if (key.startsWith(QLatin1String("cpu/")))
                out.insert(key, Reading::fail(ReadStatus::Failed));
        return;
    }
    QHash<QString, Counters> current;
    for (const QString &line : text.split(QLatin1Char('\n'))) {
        const QStringList f = line.simplified().split(QLatin1Char(' '));
        if (f.isEmpty() || !f.first().startsWith(QLatin1String("cpu")) || f.size() < 9)
            continue;
        // user nice system idle iowait irq softirq steal: idle and iowait are not busy.
        double v[8];
        bool ok = true;
        for (int i = 0; i < 8; ++i) {
            v[i] = f.at(i + 1).toDouble(&ok);
            if (!ok) break;
        }
        if (!ok)
            continue;
        const double total = v[0] + v[1] + v[2] + v[3] + v[4] + v[5] + v[6] + v[7];
        const double busy = total - v[3] - v[4];
        current.insert(f.first(), Counters{busy, total});
    }

    for (const QString &key : wanted) {
        if (!key.startsWith(QLatin1String("cpu/")))
            continue;
        const QString name = key == QLatin1String("cpu/total") ? QStringLiteral("cpu")
                                                             : QStringLiteral("cpu%1").arg(key.mid(QStringLiteral("cpu/core").size()));
        const auto now = current.constFind(name);
        if (now == current.constEnd()) {
            out.insert(key, Reading::fail(ReadStatus::Unavailable));
            continue;
        }
        const auto prev = m_prev.constFind(name);
        if (prev == m_prev.constEnd()) {
            out.insert(key, Reading::fail(ReadStatus::Unavailable));  // first read: no interval yet
            continue;
        }
        const double dTotal = now->total - prev->total;
        const double dBusy = now->busy - prev->busy;
        if (dTotal <= 0 || dBusy < 0)  // a counter went back: give nothing this round
            out.insert(key, Reading::fail(ReadStatus::Unavailable));
        else
            out.insert(key, Reading::num(100.0 * dBusy / dTotal));
    }
    m_prev = current;
}

// ---- Memory ----

void MemorySource::discover(QList<SensorInfo> &out)
{
    auto add = [&out](const QString &key, const QString &name, const QString &group, const QString &unit) {
        SensorInfo info;
        info.key = key;
        info.name = name;
        info.group = group;
        info.unit = unit;
        out.append(info);
    };
    add(QStringLiteral("mem/total_gib"), QStringLiteral("Total"), QStringLiteral("Memory"), QStringLiteral("GiB"));
    add(QStringLiteral("mem/used_gib"), QStringLiteral("Used"), QStringLiteral("Memory"), QStringLiteral("GiB"));
    add(QStringLiteral("mem/available_gib"), QStringLiteral("Available"), QStringLiteral("Memory"), QStringLiteral("GiB"));
    add(QStringLiteral("mem/used_percent"), QStringLiteral("Load"), QStringLiteral("Memory"), QStringLiteral("%"));
    QString text;
    if (m_fs.readFile(m_fs.proc(QStringLiteral("meminfo")), text) == Sysfs::Status::Ok &&
        parseMeminfo(text).value(QStringLiteral("SwapTotal")) > 0) {
        add(QStringLiteral("swap/used_gib"), QStringLiteral("Used"), QStringLiteral("Swap"), QStringLiteral("GiB"));
        add(QStringLiteral("swap/used_percent"), QStringLiteral("Load"), QStringLiteral("Swap"), QStringLiteral("%"));
    }
}

void MemorySource::read(const QSet<QString> &wanted, double, QHash<QString, Reading> &out)
{
    QString text;
    const Sysfs::Status status = m_fs.readFile(m_fs.proc(QStringLiteral("meminfo")), text);
    const QHash<QString, double> mem = status == Sysfs::Status::Ok ? parseMeminfo(text) : QHash<QString, double>{};
    const double total = mem.value(QStringLiteral("MemTotal")) * KiB;
    const double available = mem.value(QStringLiteral("MemAvailable")) * KiB;
    const double used = total - available;
    const double swapTotal = mem.value(QStringLiteral("SwapTotal")) * KiB;
    const double swapUsed = swapTotal - mem.value(QStringLiteral("SwapFree")) * KiB;

    for (const QString &key : wanted) {
        if (!key.startsWith(QLatin1String("mem/")) && !key.startsWith(QLatin1String("swap/")))
            continue;
        if (total <= 0) {
            out.insert(key, Reading::fail(ReadStatus::Unavailable));
            continue;
        }
        if (key == QLatin1String("mem/total_gib"))           out.insert(key, Reading::num(total / GiB));
        else if (key == QLatin1String("mem/used_gib"))       out.insert(key, Reading::num(used / GiB));
        else if (key == QLatin1String("mem/available_gib"))  out.insert(key, Reading::num(available / GiB));
        else if (key == QLatin1String("mem/used_percent"))   out.insert(key, Reading::num(100.0 * used / total));
        else if (key == QLatin1String("swap/used_gib"))      out.insert(key, Reading::num(swapUsed / GiB));
        else if (key == QLatin1String("swap/used_percent"))  out.insert(key, Reading::num(swapTotal > 0 ? 100.0 * swapUsed / swapTotal : 0.0));
    }
}

// ---- Uptime ----

void UptimeSource::discover(QList<SensorInfo> &out)
{
    SensorInfo seconds;
    seconds.key = QStringLiteral("uptime/seconds");
    seconds.name = QStringLiteral("Uptime");
    seconds.group = QStringLiteral("System");
    seconds.unit = QStringLiteral("s");
    out.append(seconds);

    SensorInfo text = seconds;
    text.key = QStringLiteral("uptime/text");
    text.unit.clear();
    text.isText = true;
    out.append(text);
}

void UptimeSource::read(const QSet<QString> &wanted, double, QHash<QString, Reading> &out)
{
    QString text;
    const bool ok = m_fs.readProc(QStringLiteral("uptime"), text) == Sysfs::Status::Ok;
    bool parsed = false;
    const double seconds = ok ? text.section(QLatin1Char(' '), 0, 0).toDouble(&parsed) : 0;
    for (const QString &key : wanted) {
        if (!key.startsWith(QLatin1String("uptime/")))
            continue;
        if (!parsed) {
            out.insert(key, Reading::fail(ReadStatus::Unavailable));
        } else if (key == QLatin1String("uptime/seconds")) {
            out.insert(key, Reading::num(seconds));
        } else {
            const long total = static_cast<long>(seconds);
            const long days = total / 86400, hours = (total % 86400) / 3600, minutes = (total % 3600) / 60;
            QString label;
            if (days > 0)       label = QStringLiteral("%1d %2h %3m").arg(days).arg(hours).arg(minutes);
            else if (hours > 0) label = QStringLiteral("%1h %2m").arg(hours).arg(minutes);
            else                label = QStringLiteral("%1m").arg(minutes);
            out.insert(key, Reading::str(label));
        }
    }
}

// The sources a default hub uses; see sources.h.
std::vector<std::unique_ptr<SensorSource>> defaultSources(const Sysfs &fs)
{
    std::vector<std::unique_ptr<SensorSource>> list;
    list.push_back(std::make_unique<HwmonSource>(fs));
    list.push_back(std::make_unique<ThermalSource>(fs));
    list.push_back(std::make_unique<CpuSource>(fs));
    list.push_back(std::make_unique<MemorySource>(fs));
    list.push_back(std::make_unique<UptimeSource>(fs));
    list.push_back(std::make_unique<DiskSource>(fs));
    list.push_back(std::make_unique<StorageSource>());
    list.push_back(std::make_unique<NetworkSource>(fs));
    list.push_back(std::make_unique<AmdGpuSource>(fs));
    list.push_back(std::make_unique<HaSource>());
    list.push_back(std::make_unique<ClockSource>());
    list.push_back(std::make_unique<PowerSource>(fs));
    list.push_back(std::make_unique<SmartSource>());
    return list;
}
