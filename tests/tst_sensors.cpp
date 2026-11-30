// SPDX-License-Identifier: GPL-3.0-or-later
// Sensor sources, against fixture trees built in a temporary folder, plus one live check of
// this machine (skipped when the machine has no such sensor).
#include "names.h"
#include "sensorhub.h"
#include "sources.h"
#include "sysfs.h"

#include <QFile>
#include <QDir>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

#include <cmath>

namespace {

// Writes files and folders under a root. Paths are relative to the root.
class Tree
{
public:
    Tree() : m_dir(QDir::tempPath() + QStringLiteral("/sensorlane-test-XXXXXX")) { m_dir.setAutoRemove(true); }

    QString root() const { return m_dir.path(); }

    void file(const QString &rel, const QString &text)
    {
        const QString path = root() + QLatin1Char('/') + rel;
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(text.toUtf8());
    }

    void dir(const QString &rel) { QDir().mkpath(root() + QLatin1Char('/') + rel); }

    void link(const QString &target, const QString &rel)
    {
        QFile::link(root() + QLatin1Char('/') + target, root() + QLatin1Char('/') + rel);
    }

private:
    QTemporaryDir m_dir;
};

// A sysfs and procfs pair over one tree: <root>/sys and <root>/proc.
Sysfs rootsOf(const Tree &tree)
{
    return Sysfs(tree.root() + QStringLiteral("/sys"), tree.root() + QStringLiteral("/proc"));
}

QSet<QString> setOf(std::initializer_list<const char *> keys)
{
    QSet<QString> set;
    for (const char *k : keys)
        set.insert(QString::fromUtf8(k));
    return set;
}

}  // namespace

class SensorTests : public QObject
{
    Q_OBJECT

private slots:
    void hwmonNamesAndScalesChannels();
    void readableChannelNames();
    void pciNameFromIdsDatabase();
    void hwmonUsesAverageOnlyWithoutInstantPower();
    void hwmonGivesDeniedForUnreadableFile();
    void cpuLoadNeedsTwoReads();
    void cpuLoadIsBusyShareOfTheInterval();
    void memoryFromMeminfo();
    void uptimeText();
    void diskRateNeedsTwoReads();
    void networkRateAndState();
    void hubReadsOnlyWantedKeys();
    void hubStatisticsAndHistory();
    void liveThisMachineHasCpuAndMemory();
};

void SensorTests::hwmonNamesAndScalesChannels()
{
    Tree t;
    // An amdgpu-like device under a PCI function, with a labelled temperature.
    t.dir("sys/devices/pci0000:00/0000:03:00.0");
    t.file("sys/devices/pci0000:00/0000:03:00.0/vendor", "0x1002\n");
    t.dir("sys/class/hwmon/hwmon11");
    t.file("sys/class/hwmon/hwmon11/name", "amdgpu\n");
    t.link("sys/devices/pci0000:00/0000:03:00.0", "sys/class/hwmon/hwmon11/device");
    t.file("sys/class/hwmon/hwmon11/temp1_input", "34000\n");
    t.file("sys/class/hwmon/hwmon11/temp1_label", "edge\n");
    t.file("sys/class/hwmon/hwmon11/in0_input", "620\n");

    SensorHub hub(rootsOf(t));
    hub.discover();
    QVERIFY(hub.contains(QStringLiteral("hwmon/amdgpu@0000:03:00.0/temp1")));
    const SensorInfo temp = hub.info(QStringLiteral("hwmon/amdgpu@0000:03:00.0/temp1"));
    QCOMPARE(temp.name, QStringLiteral("Edge temperature"));
    QCOMPARE(temp.unit, QStringLiteral("°C"));
    // No PCI ID database in the fixture: the group is the chip with its address, not a device name.
    QCOMPARE(temp.group, QStringLiteral("amdgpu (03:00.0)"));

    hub.setWanted(setOf({"hwmon/amdgpu@0000:03:00.0/temp1", "hwmon/amdgpu@0000:03:00.0/in0"}));
    hub.poll(0);
    QCOMPARE(hub.value(QStringLiteral("hwmon/amdgpu@0000:03:00.0/temp1"), Stat::Now), 34.0);
    QCOMPARE(hub.value(QStringLiteral("hwmon/amdgpu@0000:03:00.0/in0"), Stat::Now), 0.62);
}

void SensorTests::hwmonUsesAverageOnlyWithoutInstantPower()
{
    Tree t;
    t.dir("sys/class/hwmon/hwmon3");
    t.file("sys/class/hwmon/hwmon3/name", "gpu\n");
    t.file("sys/class/hwmon/hwmon3/power1_average", "38000000\n");

    SensorHub hub(rootsOf(t));
    hub.discover();
    QVERIFY(hub.contains(QStringLiteral("hwmon/gpu@hwmon3/power1")));
    hub.setWanted(setOf({"hwmon/gpu@hwmon3/power1"}));
    hub.poll(0);
    QCOMPARE(hub.value(QStringLiteral("hwmon/gpu@hwmon3/power1"), Stat::Now), 38.0);

    // With an instant reading too, the average is not listed.
    t.file("sys/class/hwmon/hwmon3/power1_input", "40000000\n");
    hub.discover();
    QVERIFY(hub.contains(QStringLiteral("hwmon/gpu@hwmon3/power1")));
    hub.setWanted(setOf({"hwmon/gpu@hwmon3/power1"}));
    hub.poll(1);
    QCOMPARE(hub.value(QStringLiteral("hwmon/gpu@hwmon3/power1"), Stat::Now), 40.0);
}

void SensorTests::hwmonGivesDeniedForUnreadableFile()
{
    Tree t;
    t.dir("sys/class/hwmon/hwmon0");
    t.file("sys/class/hwmon/hwmon0/name", "chip\n");
    t.file("sys/class/hwmon/hwmon0/temp1_input", "41000\n");
    QFile::setPermissions(t.root() + QStringLiteral("/sys/class/hwmon/hwmon0/temp1_input"), QFileDevice::Permissions());

    SensorHub hub(rootsOf(t));
    hub.discover();
    hub.setWanted(setOf({"hwmon/chip@hwmon0/temp1"}));
    hub.poll(0);
    // Running as a normal user, a file with no permissions is refused: the status says so.
    if (QFileInfo(t.root() + QStringLiteral("/sys/class/hwmon/hwmon0/temp1_input")).isReadable())
        QSKIP("the test runs as root: the file is readable whatever its mode");
    QCOMPARE(hub.reading(QStringLiteral("hwmon/chip@hwmon0/temp1")).status, ReadStatus::Denied);
    QVERIFY(std::isnan(hub.value(QStringLiteral("hwmon/chip@hwmon0/temp1"), Stat::Now)));
}

void SensorTests::cpuLoadNeedsTwoReads()
{
    Tree t;
    t.file("proc/stat", "cpu  100 0 100 800 0 0 0 0 0 0\ncpu0 100 0 100 800 0 0 0 0 0 0\n");
    SensorHub hub(rootsOf(t));
    hub.discover();
    hub.setWanted(setOf({"cpu/total"}));
    hub.poll(0);
    QCOMPARE(hub.reading(QStringLiteral("cpu/total")).status, ReadStatus::Unavailable);
}

void SensorTests::cpuLoadIsBusyShareOfTheInterval()
{
    Tree t;
    // Busy = user+nice+system+irq+softirq+steal; idle = idle+iowait.
    t.file("proc/stat", "cpu  100 0 100 800 0 0 0 0 0 0\ncpu0 100 0 100 800 0 0 0 0 0 0\ncpu1 0 0 0 0 0 0 0 0 0 0\n");
    SensorHub hub(rootsOf(t));
    hub.discover();
    QVERIFY(hub.contains(QStringLiteral("cpu/core1")));
    hub.setWanted(setOf({"cpu/total", "cpu/core0"}));
    hub.poll(0);

    // Second read, one second later: busy +200 of +1000 total on the total; +100 of +200 on core 0.
    t.file("proc/stat", "cpu  200 0 200 1600 0 0 0 0 0 0\ncpu0 200 0 200 1600 0 0 0 0 0 0\ncpu1 0 0 0 0 0 0 0 0 0 0\n");
    hub.poll(1);
    QCOMPARE(hub.value(QStringLiteral("cpu/total"), Stat::Now), 20.0);
}

void SensorTests::memoryFromMeminfo()
{
    Tree t;
    t.file("proc/meminfo",
           "MemTotal:       16000000 kB\nMemFree:  1000 kB\nMemAvailable:    4000000 kB\n"
           "SwapTotal:      2000000 kB\nSwapFree:        1000000 kB\n");
    SensorHub hub(rootsOf(t));
    hub.discover();
    hub.setWanted(setOf({"mem/used_percent", "swap/used_percent", "mem/total_gib"}));
    hub.poll(0);
    QCOMPARE(hub.value(QStringLiteral("mem/used_percent"), Stat::Now), 75.0);
    QCOMPARE(hub.value(QStringLiteral("swap/used_percent"), Stat::Now), 50.0);
    QVERIFY(std::abs(hub.value(QStringLiteral("mem/total_gib"), Stat::Now) - 16000000.0 * 1024 / (1024.0 * 1024 * 1024)) < 1e-9);
}

void SensorTests::uptimeText()
{
    Tree t;
    t.file("proc/uptime", "3700.5 1.0\n");
    SensorHub hub(rootsOf(t));
    hub.discover();
    hub.setWanted(setOf({"uptime/text", "uptime/seconds"}));
    hub.poll(0);
    QCOMPARE(hub.reading(QStringLiteral("uptime/text")).text, QStringLiteral("1h 1m"));
    QCOMPARE(hub.value(QStringLiteral("uptime/seconds"), Stat::Now), 3700.5);
}

void SensorTests::diskRateNeedsTwoReads()
{
    Tree t;
    t.dir("sys/block/sda");
    t.dir("sys/block/loop0");  // a virtual device: left out
    // Fields after the name: sectors read is 6th, sectors written 10th, ms doing I/O 13th.
    t.file("proc/diskstats",
           "   8       0 sda 1 0 2048 0 1 0 1024 0 0 500 0 0 0\n"
           "   7       0 loop0 1 0 2048 0 1 0 1024 0 0 500 0 0 0\n");
    SensorHub hub(rootsOf(t));
    hub.discover();
    QVERIFY(hub.contains(QStringLiteral("disk/sda/read_mibps")));
    QVERIFY(!hub.contains(QStringLiteral("disk/loop0/read_mibps")));

    hub.setWanted(setOf({"disk/sda/read_mibps", "disk/sda/busy_percent"}));
    hub.poll(0);
    QCOMPARE(hub.reading(QStringLiteral("disk/sda/read_mibps")).status, ReadStatus::Unavailable);

    // One second later: 4096 more sectors read (2 MiB), I/O time up by 500 ms (50 %).
    t.file("proc/diskstats", "   8       0 sda 1 0 6144 0 1 0 1024 0 0 1000 0 0 0\n");
    hub.poll(1);
    QCOMPARE(hub.value(QStringLiteral("disk/sda/read_mibps"), Stat::Now), 2.0);
    QCOMPARE(hub.value(QStringLiteral("disk/sda/busy_percent"), Stat::Now), 50.0);
}

void SensorTests::networkRateAndState()
{
    Tree t;
    t.dir("sys/class/net/enp9s0/statistics");
    t.dir("sys/class/net/lo/statistics");
    t.file("sys/class/net/enp9s0/operstate", "up\n");
    t.file("sys/class/net/enp9s0/statistics/rx_bytes", "1048576\n");
    t.file("sys/class/net/enp9s0/statistics/tx_bytes", "0\n");
    SensorHub hub(rootsOf(t));
    hub.discover();
    QVERIFY(!hub.contains(QStringLiteral("net/lo/state")));
    hub.setWanted(setOf({"net/enp9s0/state", "net/enp9s0/down_kibps", "net/enp9s0/up_kibps"}));
    hub.poll(0);
    QCOMPARE(hub.reading(QStringLiteral("net/enp9s0/state")).text, QStringLiteral("up"));

    t.file("sys/class/net/enp9s0/statistics/rx_bytes", "2097152\n");  // +1 MiB in a second
    t.file("sys/class/net/enp9s0/statistics/tx_bytes", "10240\n");    // +10 KiB
    hub.poll(1);
    QCOMPARE(hub.value(QStringLiteral("net/enp9s0/down_kibps"), Stat::Now), 1024.0);
    QCOMPARE(hub.value(QStringLiteral("net/enp9s0/up_kibps"), Stat::Now), 10.0);
}

void SensorTests::hubReadsOnlyWantedKeys()
{
    Tree t;
    t.file("proc/uptime", "10 0\n");
    t.file("proc/meminfo", "MemTotal: 1000 kB\nMemAvailable: 500 kB\n");
    SensorHub hub(rootsOf(t));
    hub.discover();
    hub.setWanted(setOf({"uptime/seconds"}));
    hub.poll(0);
    QCOMPARE(hub.reading(QStringLiteral("uptime/seconds")).ok(), true);
    // Not wanted: the hub gives no reading, whatever the source could read.
    QCOMPARE(hub.reading(QStringLiteral("mem/used_percent")).status, ReadStatus::Unavailable);
    QVERIFY(std::isnan(hub.value(QStringLiteral("mem/used_percent"), Stat::Now)));
}

void SensorTests::hubStatisticsAndHistory()
{
    Tree t;
    t.dir("sys/class/hwmon/hwmon0");
    t.file("sys/class/hwmon/hwmon0/name", "chip\n");
    SensorHub hub(rootsOf(t));
    const QString key = QStringLiteral("hwmon/chip@hwmon0/temp1");
    t.file("sys/class/hwmon/hwmon0/temp1_input", "10000\n");
    hub.discover();
    hub.setWanted(setOf({"hwmon/chip@hwmon0/temp1"}));
    hub.poll(0);
    QCOMPARE(hub.value(key, Stat::Now), 10.0);
    t.file("sys/class/hwmon/hwmon0/temp1_input", "30000\n");
    hub.poll(1);
    t.file("sys/class/hwmon/hwmon0/temp1_input", "20000\n");
    hub.poll(2);
    QCOMPARE(hub.value(key, Stat::Now), 20.0);
    QCOMPARE(hub.value(key, Stat::Min), 10.0);
    QCOMPARE(hub.value(key, Stat::Max), 30.0);
    QCOMPARE(hub.value(key, Stat::Avg), 20.0);
    const QList<double> history = hub.history(key);
    QCOMPARE(history.size(), 3);
    QCOMPARE(history.at(0), 10.0);
    QCOMPARE(history.at(1), 30.0);
    QCOMPARE(history.at(2), 20.0);
}

void SensorTests::liveThisMachineHasCpuAndMemory()
{
    // This test reads the real /sys and /proc. It is the only one that depends on the machine.
    SensorHub hub;
    hub.discover();
    QVERIFY2(hub.contains(QStringLiteral("cpu/total")), "no CPU load sensor: is /proc/stat readable?");
    QVERIFY2(hub.contains(QStringLiteral("mem/used_percent")), "no memory sensor: is /proc/meminfo readable?");
    QSet<QString> keys = {QStringLiteral("cpu/total"), QStringLiteral("mem/used_percent")};
    hub.setWanted(keys);
    hub.poll(0);
    QThread::msleep(1100);
    hub.poll(1.1);
    const double used = hub.value(QStringLiteral("mem/used_percent"), Stat::Now);
    QVERIFY(!std::isnan(used));
    QVERIFY(used > 0 && used <= 100);
    const double cpu = hub.value(QStringLiteral("cpu/total"), Stat::Now);
    QVERIFY(!std::isnan(cpu));
    QVERIFY(cpu >= 0 && cpu <= 100);
}

int runSensorTests(int argc, char **argv)
{
    SensorTests tc;
    return QTest::qExec(&tc, argc, argv);
}

void SensorTests::readableChannelNames()
{
    QCOMPARE(channelName(QStringLiteral("temp"), QStringLiteral("junction"), QStringLiteral("2")), QStringLiteral("Junction temperature"));
    QCOMPARE(channelName(QStringLiteral("temp"), QStringLiteral("temp1"), QStringLiteral("1")), QStringLiteral("Temperature 1"));
    QCOMPARE(channelName(QStringLiteral("fan"), QStringLiteral("fan1"), QStringLiteral("1")), QStringLiteral("Fan 1"));
    QCOMPARE(channelName(QStringLiteral("fan"), QStringLiteral("cpu_fan"), QStringLiteral("2")), QStringLiteral("Cpu_fan"));
    QCOMPARE(channelName(QStringLiteral("in"), QStringLiteral("vddgfx"), QStringLiteral("0")), QStringLiteral("Core voltage"));
    QCOMPARE(channelName(QStringLiteral("in"), QString(), QStringLiteral("3")), QStringLiteral("Voltage 3"));
    QCOMPARE(channelName(QStringLiteral("freq"), QStringLiteral("sclk"), QStringLiteral("1")), QStringLiteral("Core clock"));
    QCOMPARE(channelName(QStringLiteral("power"), QStringLiteral("PPT"), QStringLiteral("1")), QStringLiteral("Package power"));
}

void SensorTests::pciNameFromIdsDatabase()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString pci = dir.path() + QStringLiteral("/devices/0000:03:00.0");
    QDir().mkpath(pci);
    QFile vendor(pci + QStringLiteral("/vendor")); QVERIFY(vendor.open(QIODevice::WriteOnly)); vendor.write("0x1002\n"); vendor.close();
    QFile device(pci + QStringLiteral("/device")); QVERIFY(device.open(QIODevice::WriteOnly)); device.write("0x7550\n"); device.close();
    const QString ids = dir.path() + QStringLiteral("/pci.ids");
    QFile db(ids);
    QVERIFY(db.open(QIODevice::WriteOnly | QIODevice::Text));
    db.write("# comment\n"
             "1002  Advanced Micro Devices, Inc. [AMD/ATI]\n"
             "\t7550  Navi 48 [Radeon RX 9070/9070 XT/9070 GRE]\n"
             "8086  Intel Corporation\n"
             "\t1234  Some device\n");
    db.close();
    QCOMPARE(pciDeviceName(QStringLiteral("0000:03:00.0"), dir.path() + QStringLiteral("/devices"), ids),
             QStringLiteral("AMD Radeon RX 9070/9070 XT/9070 GRE"));
    QCOMPARE(chipGroupName(QStringLiteral("amdgpu"), QStringLiteral("AMD Radeon RX 9070"), QStringLiteral("03:00.0")),
             QStringLiteral("AMD Radeon RX 9070 (03:00.0)"));
    QCOMPARE(pciDeviceName(QStringLiteral("0000:99:00.0"), dir.path() + QStringLiteral("/devices"), ids), QString());
}

#include "tst_sensors.moc"
