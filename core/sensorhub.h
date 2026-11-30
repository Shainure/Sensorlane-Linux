// SPDX-License-Identifier: GPL-3.0-or-later
// The hub owns the sources, keeps the catalogue of sensors, and reads only the keys a
// profile uses ("demand-driven", as in InfoPanel 2.0). It also keeps min, max, average
// and a short history for each key that is read.
#pragma once

#include "sensor.h"
#include "sysfs.h"

#include <functional>
#include <memory>
#include <vector>

class SensorHub
{
public:
    static constexpr int HistoryLength = 120;

    explicit SensorHub(const Sysfs &fs = Sysfs());
    ~SensorHub();

    // Names the user gave sensors (key -> name). They replace a sensor's own name in the catalogue.
    void setRenames(const QHash<QString, QString> &renames) { m_renames = renames; }

    // Lists the sensors of every source now (cheap; the app calls it every few seconds).
    void discover();
    const QList<SensorInfo> &catalogue() const { return m_catalogue; }
    bool contains(const QString &key) const { return m_info.contains(key); }
    SensorInfo info(const QString &key) const;

    // The keys read by the next poll(). Keys not listed are not read at all.
    void setWanted(const QSet<QString> &keys) { m_wanted = keys; }
    const QSet<QString> &wanted() const { return m_wanted; }

    // Pauses the sources that hold a connection (see SensorSource::setPaused).
    void setPaused(bool paused);

    // Calls `fn` for each source (the app reconnects Home Assistant this way).
    void forEachSource(const std::function<void(SensorSource &)> &fn);

    // The sources' value changes that happen between polls (see SensorSource::setChangeHandler).
    void setChangeHandler(const std::function<void()> &onChange);

    // Reads every wanted key, at monotonic time `nowSec`.
    void poll(double nowSec);
    // Reads only the wanted keys that start with `prefix` (for sources that changed, e.g. "ha/").
    void pollPrefix(const QString &prefix, double nowSec);

    Reading reading(const QString &key) const;
    // The value of a numeric sensor for a statistic, or NaN when there is none.
    double value(const QString &key, Stat stat) const;
    // The last up-to-HistoryLength numeric values, oldest first.
    QList<double> history(const QString &key) const;

private:
    struct Series
    {
        Reading last;
        double lastRead = -1e18;  // when it was last read (seconds), for SensorInfo::minInterval
        QList<double> hist;
        double min = 0, max = 0, sum = 0;
        long count = 0;
    };

    std::vector<std::unique_ptr<SensorSource>> m_sources;
    QList<SensorInfo> m_catalogue;
    QHash<QString, SensorInfo> m_info;
    QHash<QString, int> m_sourceOf;  // key -> index in m_sources
    QSet<QString> m_wanted;
    QHash<QString, Series> m_series;
    QHash<QString, QString> m_renames;
};
