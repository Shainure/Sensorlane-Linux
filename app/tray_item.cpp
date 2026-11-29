// SPDX-License-Identifier: GPL-3.0-or-later
#include "tray_item.h"

#include "dbusmenu.h"

#include <QMenu>

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusReply>

namespace {
const char *ItemPath = "/StatusNotifierItem";
const char *WatcherService = "org.kde.StatusNotifierWatcher";
const char *WatcherPath = "/StatusNotifierWatcher";
const char *WatcherInterface = "org.kde.StatusNotifierWatcher";
}

TrayItem::TrayItem(const QString &id, const QString &title, const QString &iconName, QObject *parent)
    : QObject(parent), m_id(id), m_title(title), m_iconName(iconName)
{
}

bool TrayItem::registerItem(QString *error)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        if (error)
            *error = QStringLiteral("no session bus");
        return false;
    }
    m_service = QStringLiteral("org.kde.StatusNotifierItem-%1-1").arg(QCoreApplication::applicationPid());
    if (!bus.registerService(m_service)) {
        if (error)
            *error = QStringLiteral("could not own bus name %1").arg(m_service);
        return false;
    }
    new TrayItemAdaptor(this);
    if (!bus.registerObject(QLatin1String(ItemPath), this)) {
        if (error)
            *error = QStringLiteral("could not register the tray item");
        return false;
    }
    if (m_menu) {
        m_dbusMenu = new DBusMenu(m_menu, this);
        if (!m_dbusMenu->registerAt(m_service, QStringLiteral("/MenuBar"), error)) {
            m_dbusMenu = nullptr;
            return false;
        }
    }

    QDBusInterface watcher(QLatin1String(WatcherService), QLatin1String(WatcherPath),
                           QLatin1String(WatcherInterface), bus);
    QDBusReply<void> reply = watcher.call(QStringLiteral("RegisterStatusNotifierItem"), m_service);
    if (!reply.isValid()) {
        if (error)
            *error = QStringLiteral("no tray host: %1").arg(reply.error().message());
        return false;
    }
    return true;
}

QString TrayItem::menuPath() const
{
    return m_dbusMenu ? QStringLiteral("/MenuBar") : QStringLiteral("/NO_DBUSMENU");
}

void TrayItem::refreshMenu()
{
    if (m_dbusMenu)
        m_dbusMenu->refresh();
}
