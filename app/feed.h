// SPDX-License-Identifier: GPL-3.0-or-later
// Drives one profile: lists sensors every 10 s, reads only the keys the profile uses, and
// renders a frame. Shared by the preview window and the desktop window.
#pragma once

#include "profile.h"
#include "renderer.h"
#include "sensorhub.h"

#include <QElapsedTimer>
#include <QImage>

#include <functional>
#include <QHash>
#include <QSet>
#include <utility>

class Feed
{
public:
    explicit Feed(Profile profile) : m_profile(std::move(profile)) { m_clock.start(); }

    const Profile &profile() const { return m_profile; }
    void setProfile(Profile profile) { m_profile = std::move(profile); }
    SensorHub &hub() { return m_hub; }

    // Other views (the editor's draft, the sensor picker) ask for keys the profile does not use. Each owner
    // gives its keys; the tick reads the union, so nothing is read twice and nothing is read for nobody.
    void watch(const void *owner, const QSet<QString> &keys) { m_watchers.insert(owner, keys); }
    void unwatch(const void *owner) { m_watchers.remove(owner); }

    // Calls `onChange` when a sensor changes between the feed's own ticks (Home Assistant).
    void setOnChange(const std::function<void()> &onChange) { m_hub.setChangeHandler(onChange); }

    // A sensor source changed between ticks (Home Assistant): reads only that source's keys, then renders.
    QImage renderChanged(const QString &prefix)
    {
        m_hub.pollPrefix(prefix, m_clock.elapsed() / 1000.0);
        return renderProfile(m_profile, m_hub);
    }

    // Renders the profile with the readings already taken: for an edit, so the picture follows it.
    QImage render() const { return renderProfile(m_profile, m_hub); }

    // Renders another profile (the editor's unsaved draft) with the same readings. The feed's own
    // profile, the one the panel shows, does not change.
    QImage renderWith(const Profile &profile) const { return renderProfile(profile, m_hub); }

    // Reads the profile's sensors now and renders one frame at the canvas size.
    QImage tick()
    {
        const double now = m_clock.elapsed() / 1000.0;
        // Sensors that arrive later (Home Assistant's states at launch) are found as soon as a profile asks for them.
        QSet<QString> wanted = m_profile.keys();
        for (auto it = m_watchers.cbegin(); it != m_watchers.cend(); ++it)
            wanted.unite(it.value());
        bool unknown = false;
        for (const QString &key : std::as_const(wanted)) {
            if (!m_hub.contains(key)) {
                unknown = true;
                break;
            }
        }
        if (unknown || now - m_lastDiscover > 10) {
            m_hub.discover();
            m_lastDiscover = now;
        }
        m_hub.setWanted(wanted);
        m_hub.poll(now);
        return renderProfile(m_profile, m_hub);
    }

private:
    QHash<const void *, QSet<QString>> m_watchers;
    Profile m_profile;
    SensorHub m_hub;
    QElapsedTimer m_clock;
    double m_lastDiscover = -1e9;
};
