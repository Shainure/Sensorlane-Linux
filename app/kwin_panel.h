// SPDX-License-Identifier: GPL-3.0-or-later
// The panel's window properties that only KWin can set on Wayland: its position (remembered and restored),
// keep-above, and no taskbar entry. A small KWin script does it. The script reports the panel's
// position back to this process over D-Bus, so the app can save it.
#pragma once

#include <QObject>
#include <QRect>
#include <QString>
#include <QTimer>

class KWinPanel : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.sensorlane.Panel")  // the interface the KWin script calls

public:
    struct Settings
    {
        bool onTop = false;
        bool hasPosition = false;   // a remembered position: a new panel window is placed there
        QRect position;             // the remembered position (global, logical pixels)
        bool forcePosition = false; // move the open panel to `position` now (Restart position)
    };

    explicit KWinPanel(QObject *parent = nullptr);
    ~KWinPanel() override;

    // Loads (or reloads) the script with these settings. Without a window to move, an open panel stays where it is.
    void configure(const Settings &settings);

Q_SIGNALS:
    void moved(const QRect &geometry);  // the panel was moved or resized by the user (or by KWin)

public Q_SLOTS:
    // Called by the KWin script over D-Bus.
    // "x y width height" (a string: KWin sends JavaScript numbers as doubles, which an int slot would not take).
    void reportGeometry(const QString &geometry);

private:
    void unload();
    bool load(const Settings &settings);  // writes the script and loads it; false when KWin does not take it

    Settings m_settings;        // the last settings given, for a retry
    QTimer m_retry;             // KWin's scripting may not be up yet when the app starts at login
    int m_attempts = 0;
    QString m_scriptName;
    QString m_scriptFile;
    QRect m_last;  // the last position reported, handed to the script on the next configure
    bool m_hasLast = false;
};
