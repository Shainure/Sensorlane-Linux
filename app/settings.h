// SPDX-License-Identifier: GPL-3.0-or-later
// The app's settings: which profile the panel shows, and whether the app starts with the system.
#pragma once

#include <QString>

// ~/.config/sensorlane/settings.json: {"profile": "/path/to/profile.json"}
QString loadPanelProfilePath();
bool savePanelProfilePath(const QString &path, QString *error = nullptr);

// ~/.config/autostart/sensorlane.desktop: present means the app starts with the desktop session.
bool autostartEnabled();
bool setAutostart(bool on, QString *error = nullptr);
