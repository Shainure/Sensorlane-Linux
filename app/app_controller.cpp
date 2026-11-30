// SPDX-License-Identifier: GPL-3.0-or-later
#include "app_controller.h"

#include "desktop_state.h"
#include "desktop_window.h"
#include "editor_window.h"
#include "ha_settings_dialog.h"
#include "names.h"
#include "settings.h"

#include <QAction>
#include <QApplication>
#include <QEvent>
#include <QMenu>
#include <QMessageBox>
#include "tray_item.h"

AppController::AppController(QObject *parent) : QObject(parent), m_feed(Profile())
{
    m_feed.hub().setRenames(sensorRenames());
    m_feed.hub().discover();
    m_actions.setConfig(loadHaConfig());

    // The panel: a window of this process, fed by pushFrame (no sensor reads of its own).
    m_panel = new DesktopWindow(m_feed, loadDesktopState(), &m_actions, true);
    m_panel->installEventFilter(this);  // Show and Hide keep the menu's check in step

    m_tick.setInterval(1000);
    connect(&m_tick, &QTimer::timeout, this, [this] { tick(); });
    m_tick.start();

    m_changed.setSingleShot(true);
    m_changed.setInterval(50);
    connect(&m_changed, &QTimer::timeout, this, [this] {
        if (!m_paused)
            pushFrame(m_feed.renderChanged(QStringLiteral("ha/")));
    });
    m_feed.setOnChange([this] { if (!m_changed.isActive()) m_changed.start(); });

    buildMenus();
    updateActions();
    m_panel->show();  // after the menus: the panel's Show event updates them
}

AppController::~AppController()
{
    delete m_panel;
    m_panel = nullptr;
}

void AppController::buildMenus()
{
    auto *pause = new QAction(this);
    connect(pause, &QAction::triggered, this, [this] { togglePaused(); });
    m_pauseAction = pause;

    auto *edit = new QAction(tr("Edit profile…"), this);
    connect(edit, &QAction::triggered, this, [this] { openEditor(); });

    m_panelAction = new QAction(tr("Show panel"), this);
    m_panelAction->setCheckable(true);
    connect(m_panelAction, &QAction::triggered, this, [this](bool on) { setPanelVisible(on); });

    m_onTopAction = new QAction(tr("Always on top"), this);
    m_onTopAction->setCheckable(true);
    connect(m_onTopAction, &QAction::triggered, this, [this](bool on) {
        if (m_panel)
            m_panel->setAlwaysOnTop(on);
        updateActions();
    });

    // The fallback when the panel is stuck or off-screen: back to the top-left of the main screen.
    m_restartAction = new QAction(tr("Restart position"), this);
    connect(m_restartAction, &QAction::triggered, this, [this] {
        if (m_panel)
            m_panel->resetPosition();
    });

    m_autostartAction = new QAction(tr("Start with the system"), this);
    m_autostartAction->setCheckable(true);
    connect(m_autostartAction, &QAction::triggered, this, [this](bool on) {
        QString error;
        if (!setAutostart(on, &error))
            QMessageBox::warning(nullptr, tr("Start with the system"), error);
        updateActions();
    });

    auto *haSettings = new QAction(tr("Home Assistant…"), this);
    connect(haSettings, &QAction::triggered, this, [this] { openHaSettings(); });

    auto *quitAction = new QAction(tr("Quit"), this);
    connect(quitAction, &QAction::triggered, this, [this] { quit(); });

    // The panel's menu (right-click on the panel) and the tray's menu share the same actions.
    m_panelMenu = new QMenu;
    m_panelMenu->addAction(m_pauseAction);
    m_panelMenu->addAction(edit);
    m_panelMenu->addSeparator();
    m_panelMenu->addAction(m_panelAction);
    m_panelMenu->addAction(m_onTopAction);  // the panel only: the settings window is not affected
    m_panelMenu->addAction(m_restartAction);
    m_panelMenu->addAction(haSettings);
    m_panelMenu->addAction(m_autostartAction);
    m_panelMenu->addSeparator();
    m_panelMenu->addAction(quitAction);
    m_panel->setMenu(m_panelMenu);

    m_trayMenu = new QMenu;
    m_trayMenu->addAction(m_pauseAction);
    m_trayMenu->addAction(edit);
    m_trayMenu->addSeparator();
    m_trayMenu->addAction(m_panelAction);
    m_trayMenu->addAction(m_onTopAction);
    m_trayMenu->addAction(m_restartAction);
    m_trayMenu->addAction(haSettings);
    m_trayMenu->addAction(m_autostartAction);
    m_trayMenu->addSeparator();
    m_trayMenu->addAction(quitAction);

    m_tray = new TrayItem(QStringLiteral("sensorlane"), tr("Sensorlane"), QStringLiteral("utilities-system-monitor"), this);
    m_tray->setMenu(m_trayMenu);  // the tray host draws it (a DBusMenu); a popup cannot open from a tray click
    connect(m_tray, &TrayItem::activated, this, [this](int, int) { setPanelVisible(!m_panel->isVisible()); });
    QString error;
    if (!m_tray->registerItem(&error)) {
        // No tray host: the app still runs, with the panel's own menu.
        qWarning("tray: %s", qPrintable(error));
        m_tray->deleteLater();
        m_tray = nullptr;
    }
}

void AppController::updateActions()
{
    m_pauseAction->setText(m_paused ? tr("Resume") : tr("Pause"));
    m_panelAction->setChecked(m_panel && m_panel->isVisible());
    m_onTopAction->setChecked(m_panel && m_panel->alwaysOnTop());
    m_autostartAction->setChecked(autostartEnabled());
    if (m_tray)
        m_tray->refreshMenu();
}

bool AppController::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_panel && (event->type() == QEvent::Show || event->type() == QEvent::Hide))
        updateActions();
    return QObject::eventFilter(watched, event);
}

void AppController::tick()
{
    if (!m_paused)
        pushFrame(m_feed.tick());
}

void AppController::pushFrame(const QImage &frame)
{
    if (m_panel)
        m_panel->showFrame(frame);
    emit frameReady(frame);
}

void AppController::renderNow()
{
    pushFrame(m_feed.render());
}

void AppController::setProfile(const Profile &profile, const QString &path)
{
    m_feed.setProfile(profile);
    if (path != m_path) {
        // A different profile file: the panel takes its canvas size, and the choice is remembered.
        m_path = path;
        QString error;
        if (!savePanelProfilePath(path, &error))
            qWarning("%s", qPrintable(error));
        if (m_panel)
            m_panel->resize(profile.width, profile.height);
    }
    renderNow();
}

void AppController::openEditor()
{
    if (m_editor) {
        m_editor->raise();
        m_editor->activateWindow();
        return;
    }
    m_editor = new EditorWindow(*this, m_path);
    m_editor->setAttribute(Qt::WA_DeleteOnClose);
    m_editor->show();
}

void AppController::openEditor(const QString &path)
{
    if (m_editor)
        m_editor->close();  // a different profile: the editor opens it fresh
    m_editor = new EditorWindow(*this, path);
    m_editor->setAttribute(Qt::WA_DeleteOnClose);
    m_editor->show();
}

void AppController::openHaSettings()
{
    if (m_haSettings) {
        m_haSettings->raise();
        m_haSettings->activateWindow();
        return;
    }
    // Saved: the actions and the Home Assistant connection use the new address and token straight away.
    m_haSettings = new HaSettingsDialog([this] {
        m_actions.setConfig(loadHaConfig());
        m_feed.hub().forEachSource([](SensorSource &source) {
            if (auto *ha = dynamic_cast<HaSource *>(&source))
                ha->reconnect();
        });
        m_feed.hub().discover();
    });
    m_haSettings->show();
}

void AppController::setComputerDefaults(const Defaults &defaults)
{
    m_computerDefaults = defaults;
    QString error;
    if (!saveComputerDefaults(defaults, &error))
        qWarning("%s", qPrintable(error));
}

void AppController::renameSensor(const QString &key, const QString &name)
{
    QHash<QString, QString> renames = sensorRenames();
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty())
        renames.remove(key);
    else
        renames.insert(key, trimmed);
    QString error;
    if (!saveSensorRenames(renames, &error))
        qWarning("%s", qPrintable(error));
    m_feed.hub().setRenames(renames);
    m_feed.hub().discover();  // the catalogue takes the new name at once
}

void AppController::setPanelVisible(bool on)
{
    if (!m_panel)
        return;
    m_panel->setVisible(on);
    updateActions();
}

void AppController::togglePaused()
{
    m_paused = !m_paused;
    m_feed.hub().setPaused(m_paused);  // stops the Home Assistant connection too
    updateActions();
}

void AppController::quit()
{
    // One action ends everything: the editor is closed first (it may ask about unsaved changes, and
    // the user can cancel the quit there), then the panel and the tray go with the app.
    if (m_editor && !m_editor->close())
        return;
    QApplication::quit();
}
