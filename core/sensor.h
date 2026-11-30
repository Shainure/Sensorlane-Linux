// SPDX-License-Identifier: GPL-3.0-or-later
// The sensor model: what a sensor is, what one reading holds, and the interface every
// source implements. Keys are our own names (see docs/findings.md section 1 for why).
#pragma once

#include <QHash>
#include <QtGlobal>
#include <QSet>
#include <QString>

#include <cmath>
#include <functional>

enum class ReadStatus { Ok, Unavailable, Denied, Failed };

// What a binding reads from a numeric sensor.
enum class Stat { Now, Min, Max, Avg };

struct SensorInfo
{
    QString key;     // stable name, e.g. "hwmon/amdgpu@pci-0000:03:00.0/temp1"
    QString name;    // for people, e.g. "edge"
    QString group;   // for people, e.g. "amdgpu"
    QString unit;    // e.g. "°C" (empty for none)
    bool isText = false;  // a text sensor (its reading is `text`, not `number`)
    // Seconds between reads, for a sensor whose read is slow (a drive's temperature wakes the drive, about
    // 0.2 s). 0 means read on every poll. The hub keeps the last value in between.
    double minInterval = 0;
};

struct Reading
{
    ReadStatus status = ReadStatus::Unavailable;
    double number = NAN;  // set for numeric sensors when status == Ok
    QString text;         // set for text sensors when status == Ok

    bool ok() const { return status == ReadStatus::Ok; }
    static Reading num(double v) { Reading r; r.status = ReadStatus::Ok; r.number = v; return r; }
    static Reading str(QString t) { Reading r; r.status = ReadStatus::Ok; r.text = std::move(t); return r; }
    static Reading fail(ReadStatus s) { Reading r; r.status = s; return r; }
};

// One source of sensors (hwmon, CPU, memory, ...). The hub asks it to list its sensors
// now and then, and to read only the keys something uses.
class SensorSource
{
public:
    virtual ~SensorSource() = default;

    // Lists the sensors found now, appending to `out`.
    virtual void discover(QList<SensorInfo> &out) = 0;

    // Called by the hub: a source whose values can change between polls (Home Assistant's WebSocket)
    // calls `onChange` when they do. Sources polled on a timer ignore it.
    virtual void setChangeHandler(std::function<void()> onChange) { Q_UNUSED(onChange); }

    // Pause: a source that holds a connection or a background job stops it (Home Assistant's socket).
    virtual void setPaused(bool paused) { Q_UNUSED(paused); }

    // Reads the sensors in `wanted` (a subset of this source's keys) at monotonic time
    // `nowSec`, filling `out`. Rate-based sensors give no value on their first read, or
    // after a gap in reads (the counters they difference are then too old).
    virtual void read(const QSet<QString> &wanted, double nowSec, QHash<QString, Reading> &out) = 0;
};
