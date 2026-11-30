// SPDX-License-Identifier: GPL-3.0-or-later
// The one application: the sensor feed, the panel (the desktop window), the editor, and the tray icon.
// Every view gets the same frames from here, so an edit shows on the panel at once and a save reloads it.
#pragma once

#include "defaults.h"
#include "feed.h"
#include "homeassistant.h"
#include "profile.h"

#include <QImage>
#include <QObject>
#include <QPointer>
#include <QTimer>

class QAction;
class QMenu;
class TrayItem;
class DesktopWindow;
class EditorWindow;

class AppController : public QObject
{
    Q_OBJECT

public:
    explicit AppController(QObject *parent = nullptr);
    ~AppController() override;

    Feed &feed() { return m_feed; }
    const QString &profilePath() const { return m_path; }
    bool paused() const { return m_paused; }

    // This computer's defaults (see defaults.h). Saved when set.
    Defaults computerDefaults() const { return m_computerDefaults; }
    void setComputerDefaults(const Defaults &defaults);

    // Shows a profile on the panel. The path is remembered for the next start.
    void setProfile(const Profile &profile, const QString &path);
    // Gives a sensor a name of the user's choosing (empty: back to the sensor's own). Kept for this machine.
    void renameSensor(const QString &key, const QString &name);
    // Renders the profile as it is now, without reading the sensors again: after an edit.
    void renderNow();

    void openEditor();
    void openHaSettings();
    void openEditor(const QString &path);  // with a profile file: it becomes the panel's profile
    void setPanelVisible(bool on);
    void togglePaused();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

signals:
    void frameReady(const QImage &frame);  // the editor's preview gets each frame

private:
    void tick();
    void pushFrame(const QImage &frame);
    void buildMenus();
    void updateActions();
    void quit();

    Feed m_feed;
    HaClient m_actions;  // the quick-action buttons
    DesktopWindow *m_panel = nullptr;
    QTimer m_tick;       // sensors, every second
    QTimer m_changed;    // a Home Assistant change: redraw soon, once for a burst
    bool m_paused = false;
    QString m_path;      // the panel's profile file, empty for the default
    Defaults m_computerDefaults = loadComputerDefaults();

    TrayItem *m_tray = nullptr;
    QMenu *m_trayMenu = nullptr;
    QMenu *m_panelMenu = nullptr;
    QAction *m_pauseAction = nullptr;
    QAction *m_panelAction = nullptr;
    QAction *m_autostartAction = nullptr;
    QAction *m_onTopAction = nullptr;
    QAction *m_restartAction = nullptr;
    QPointer<EditorWindow> m_editor;
    QPointer<class HaSettingsDialog> m_haSettings;
};
