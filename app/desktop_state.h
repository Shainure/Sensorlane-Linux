// SPDX-License-Identifier: GPL-3.0-or-later
// The desktop window's saved settings: its size and the click-through setting. Stored at
// ~/.config/sensorlane/desktop.json. The position isn't saved: Wayland doesn't let an app
// place its own window.
#pragma once

#include <QString>

struct DesktopState
{
    int width = 0;   // 0 means the profile's canvas size
    int height = 0;
    bool clickThrough = false;  // clicks pass through the window (it can't be moved then)
    bool alwaysOnTop = false;   // the panel stays above other windows (the settings window is not affected)
    bool hasPosition = false;   // x and y are the last position KWin reported (see KWinPanel)
    int x = 0;
    int y = 0;
};

QString desktopStatePath();
DesktopState loadDesktopState();
bool saveDesktopState(const DesktopState &state, QString *error = nullptr);
