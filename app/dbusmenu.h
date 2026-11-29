// SPDX-License-Identifier: GPL-3.0-or-later
// The tray menu as a DBusMenu (com.canonical.dbusmenu): the tray host draws it, at the icon, with the
// desktop's own look. A plain popup cannot be opened from a tray click on Wayland (the click did not
// reach one of our windows, so there is no window to attach the popup to).
#pragma once

#include <QDBusAbstractAdaptor>
#include <QDBusVariant>
#include <QObject>
#include <QVariantMap>

class QMenu;
class QAction;

// One node of the menu tree: id, properties, children. Marshalled as (ia{sv}av).
struct DBusMenuNode
{
    int id = 0;
    QVariantMap properties;
    QList<DBusMenuNode> children;
};
Q_DECLARE_METATYPE(DBusMenuNode)

class DBusMenu;

class DBusMenuAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "com.canonical.dbusmenu")
    Q_PROPERTY(uint Version READ version)
    Q_PROPERTY(QString TextDirection READ textDirection)
    Q_PROPERTY(QString Status READ status)
    Q_PROPERTY(QStringList IconThemePath READ iconThemePath)

public:
    explicit DBusMenuAdaptor(DBusMenu *menu);

    uint version() const { return 3; }
    QString textDirection() const { return QStringLiteral("ltr"); }
    QString status() const { return QStringLiteral("normal"); }
    QStringList iconThemePath() const { return {}; }

public Q_SLOTS:
    void GetLayout(int parentId, int recursionDepth, const QStringList &propertyNames, uint &revision, DBusMenuNode &layout);
    void Event(int id, const QString &eventId, const QDBusVariant &data, uint timestamp);
    bool AboutToShow(int id);

Q_SIGNALS:
    void LayoutUpdated(uint revision, int parent);

private:
    DBusMenu *m_menu;
};

// Exports a QMenu's actions. Its layout is read from the menu each time, so it always shows the current text.
class DBusMenu : public QObject
{
    Q_OBJECT

public:
    DBusMenu(QMenu *menu, QObject *parent);

    // Registers the menu at `path` on the session bus (the item's own bus name). False if that fails.
    bool registerAt(const QString &service, const QString &path, QString *error);

    // The menu's entries changed (a label, a checkmark): the host reads them again.
    void refresh();

    DBusMenuNode layout(int depth) const;
    void trigger(int id);
    uint revision() const { return m_revision; }

private:
    friend class DBusMenuAdaptor;
    QMenu *m_menu;
    DBusMenuAdaptor *m_adaptor;
    uint m_revision = 1;
};
