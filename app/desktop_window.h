// SPDX-License-Identifier: GPL-3.0-or-later
// The panel: a borderless window that shows the profile. KWin moves and resizes it, so it can be dragged
// to any screen. Drag anywhere to move it; drag its bottom-right corner to resize. Its position, size and
// keep-above setting are remembered (the position comes back from KWin through KWinPanel).
#pragma once

#include "desktop_state.h"
#include "feed.h"
#include "profile.h"

#include <QImage>
#include <QTimer>
#include <QWidget>

class HaClient;
class KWinPanel;
class QMenu;

class DesktopWindow : public QWidget
{
public:
    // `actions` runs the quick-action buttons; it must outlive the window.
    // embedded: the owner (the app) reads the sensors and gives each frame with showFrame(); the window
    // does not read them itself. Standalone: the window reads them every second.
    DesktopWindow(Feed &feed, DesktopState state, HaClient *actions, bool embedded = false);

    void showFrame(const QImage &image)
    {
        m_image = image;
        update();
    }

    bool alwaysOnTop() const { return m_state.alwaysOnTop; }
    void setAlwaysOnTop(bool on);

    // Puts the panel back in the middle of the primary screen: the fallback when it is off-screen or stuck.
    void resetPosition();

    // The menu shown on a right-click (the panel's own menu, from the app).
    void setMenu(QMenu *menu) { m_menu = menu; }

protected:
    void closeEvent(QCloseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    void refresh();
    void saveState();
    void configureKWin(bool forcePosition);
    void runButton(const Item &item);

    HaClient *m_actions;
    QMenu *m_menu = nullptr;

    Feed &m_feed;
    DesktopState m_state;
    KWinPanel *m_kwin = nullptr;
    QTimer m_timer;       // redraws every second
    QTimer m_saveTimer;   // saves the size and position once they have settled
    QTimer m_changed;     // a sensor changed (Home Assistant): redraw soon, once for a burst of changes
    QImage m_image;
};
