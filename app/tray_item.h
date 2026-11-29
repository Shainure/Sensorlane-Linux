// SPDX-License-Identifier: GPL-3.0-or-later
// A StatusNotifierItem: the tray icon the desktop's tray host (KDE's, here) shows. Written like the
// Home Assistant companion's tray item: our own item on the session bus, so the host's click
// coordinates reach us (QSystemTrayIcon drops them, and the menu must open at the click).
#pragma once

#include <QDBusAbstractAdaptor>
#include <QDBusObjectPath>
#include <QObject>
#include <QString>

class DBusMenu;
class QMenu;

class TrayItem : public QObject
{
    Q_OBJECT

public:
    TrayItem(const QString &id, const QString &title, const QString &iconName, QObject *parent = nullptr);

    // The menu the desktop's tray host shows on a right-click. Set it before registerItem().
    void setMenu(QMenu *menu) { m_menu = menu; }
    void refreshMenu();  // the menu's entries changed
    QString menuPath() const;

    // Owns the bus name and registers with the host. False with the reason in `error` when there is no host.
    bool registerItem(QString *error);

    QString id() const { return m_id; }
    QString title() const { return m_title; }
    QString iconName() const { return m_iconName; }

Q_SIGNALS:
    void activated(int x, int y);        // left click
    void secondaryActivated(int x, int y);  // middle click
    void contextRequested(int x, int y);    // right click: the host asks for our menu here

private:
    QString m_id;
    QString m_title;
    QString m_iconName;
    QString m_service;
    QMenu *m_menu = nullptr;
    DBusMenu *m_dbusMenu = nullptr;
};

class TrayItemAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierItem")
    Q_PROPERTY(QString Category READ category)
    Q_PROPERTY(QString Id READ id)
    Q_PROPERTY(QString Title READ title)
    Q_PROPERTY(QString Status READ status)
    Q_PROPERTY(QString IconName READ iconName)
    Q_PROPERTY(bool ItemIsMenu READ itemIsMenu)
    Q_PROPERTY(QDBusObjectPath Menu READ menu)

public:
    explicit TrayItemAdaptor(TrayItem *item) : QDBusAbstractAdaptor(item), m_item(item) {}

    QString category() const { return QStringLiteral("ApplicationStatus"); }
    QString id() const { return m_item->id(); }
    QString title() const { return m_item->title(); }
    QString status() const { return QStringLiteral("Active"); }
    QString iconName() const { return m_item->iconName(); }
    bool itemIsMenu() const { return false; }
    QDBusObjectPath menu() const { return QDBusObjectPath(m_item->menuPath()); }

public Q_SLOTS:
    void Activate(int x, int y) { emit m_item->activated(x, y); }
    void SecondaryActivate(int x, int y) { emit m_item->secondaryActivated(x, y); }
    void ContextMenu(int x, int y) { emit m_item->contextRequested(x, y); }
    void Scroll(int delta, const QString &orientation) { Q_UNUSED(delta); Q_UNUSED(orientation); }
    // The host passes an activation token for focus handling. We do not raise windows from the tray, so it is not used.
    void ProvideXdgActivationToken(const QString &token) { Q_UNUSED(token); }

private:
    TrayItem *m_item;
};
