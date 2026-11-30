// SPDX-License-Identifier: GPL-3.0-or-later
#include "sensorhub.h"

#include "sources.h"

#include <algorithm>
#include <utility>

SensorHub::SensorHub(const Sysfs &fs)
{
    for (auto &source : defaultSources(fs))
        m_sources.push_back(std::move(source));
}

SensorHub::~SensorHub() = default;

void SensorHub::setPaused(bool paused)
{
    for (auto &source : m_sources)
        source->setPaused(paused);
}

void SensorHub::forEachSource(const std::function<void(SensorSource &)> &fn)
{
    for (auto &source : m_sources)
        fn(*source);
}

void SensorHub::setChangeHandler(const std::function<void()> &onChange)
{
    for (auto &source : m_sources)
        source->setChangeHandler(onChange);
}

SensorInfo SensorHub::info(const QString &key) const
{
    return m_info.value(key);
}

void SensorHub::discover()
{
    QList<SensorInfo> catalogue;
    QHash<QString, SensorInfo> byKey;
    QHash<QString, int> sourceOf;
    for (int i = 0; i < int(m_sources.size()); ++i) {
        QList<SensorInfo> found;
        m_sources[i]->discover(found);
        for (SensorInfo info : std::as_const(found)) {
            if (byKey.contains(info.key))
                continue;  // two sensors with one key: the first is kept
            if (const auto it = m_renames.constFind(info.key); it != m_renames.constEnd())
                info.name = it.value();
            byKey.insert(info.key, info);
            sourceOf.insert(info.key, i);
            catalogue.append(info);
        }
    }
    std::sort(catalogue.begin(), catalogue.end(),
              [](const SensorInfo &a, const SensorInfo &b) { return a.key < b.key; });
    m_catalogue = std::move(catalogue);
    m_info = std::move(byKey);
    m_sourceOf = std::move(sourceOf);
}

void SensorHub::pollPrefix(const QString &prefix, double nowSec)
{
    const QSet<QString> saved = m_wanted;
    QSet<QString> only;
    for (const QString &key : saved) {
        if (key.startsWith(prefix))
            only.insert(key);
    }
    m_wanted = only;
    poll(nowSec);
    m_wanted = saved;
}

void SensorHub::poll(double nowSec)
{
    // Group the wanted keys by the source that reads them.
    QHash<int, QSet<QString>> perSource;
    for (const QString &key : std::as_const(m_wanted)) {
        if (auto it = m_sourceOf.constFind(key); it != m_sourceOf.constEnd())
            perSource[it.value()].insert(key);
        else
            m_series[key].last = Reading::fail(ReadStatus::Unavailable);
    }

    for (auto it = perSource.begin(); it != perSource.end(); ++it) {
        // Slow sensors are read only when their interval has passed; in between they keep the last value.
        QSet<QString> due;
        for (const QString &key : std::as_const(it.value())) {
            const double interval = m_info.value(key).minInterval;
            if (interval > 0 && nowSec - m_series.value(key).lastRead < interval)
                continue;
            due.insert(key);
        }
        if (due.isEmpty())
            continue;
        QHash<QString, Reading> out;
        m_sources[it.key()]->read(due, nowSec, out);
        for (const QString &key : std::as_const(due)) {
            Series &series = m_series[key];
            series.lastRead = nowSec;
            series.last = out.value(key, Reading::fail(ReadStatus::Unavailable));
            if (!series.last.ok() || std::isnan(series.last.number))
                continue;
            const double v = series.last.number;
            if (series.count == 0) {
                series.min = series.max = v;
            } else {
                series.min = std::min(series.min, v);
                series.max = std::max(series.max, v);
            }
            series.sum += v;
            ++series.count;
            series.hist.append(v);
            if (series.hist.size() > HistoryLength)
                series.hist.removeFirst();
        }
    }
}

Reading SensorHub::reading(const QString &key) const
{
    if (!m_wanted.contains(key))
        return Reading::fail(ReadStatus::Unavailable);
    return m_series.value(key).last;
}

double SensorHub::value(const QString &key, Stat stat) const
{
    const Series series = m_series.value(key);
    if (!m_wanted.contains(key) || series.count == 0 && stat != Stat::Now)
        return NAN;
    switch (stat) {
    case Stat::Now:
        return series.last.ok() ? series.last.number : NAN;
    case Stat::Min:
        return series.min;
    case Stat::Max:
        return series.max;
    case Stat::Avg:
        return series.sum / series.count;
    }
    return NAN;
}

QList<double> SensorHub::history(const QString &key) const
{
    return m_series.value(key).hist;
}
