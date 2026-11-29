// SPDX-License-Identifier: GPL-3.0-or-later
#include "dbusmenu.h"

#include <QAction>
#include <QDBusArgument>
#include <QDBusMetaType>
#include <QDBusConnection>
#include <QDBusVariant>
#include <QMenu>

// Item ids are the menu's entries in order, from 1. The root (0) holds them all.
constexpr int RootId = 0;

QDBusArgument &operator<<(QDBusArgument &arg, const DBusMenuNode &node)
{
    arg.beginStructure();
    arg << node.id << node.properties;
    arg.beginArray(qMetaTypeId<QDBusVariant>());
    for (const DBusMenuNode &child : node.children)
        arg << QDBusVariant(QVariant::fromValue(child));
    arg.endArray();
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, DBusMenuNode &node)
{
    arg.beginStructure();
    arg >> node.id >> node.properties;
    arg.beginArray();
    while (!arg.atEnd()) {
        QDBusVariant v;
        arg >> v;
        node.children.append(v.variant().value<DBusMenuNode>());
    }
    arg.endArray();
    arg.endStructure();
    return arg;
}

DBusMenuAdaptor::DBusMenuAdaptor(DBusMenu *menu) : QDBusAbstractAdaptor(menu), m_menu(menu)
{
}

void DBusMenuAdaptor::GetLayout(int parentId, int recursionDepth, const QStringList &propertyNames,
                                uint &revision, DBusMenuNode &layout)
{
    Q_UNUSED(parentId);
    Q_UNUSED(recursionDepth);
    Q_UNUSED(propertyNames);
    revision = m_menu->revision();
    layout = m_menu->layout(1);
}

void DBusMenuAdaptor::Event(int id, const QString &eventId, const QDBusVariant &data, uint timestamp)
{
    Q_UNUSED(data);
    Q_UNUSED(timestamp);
    if (eventId == QLatin1String("clicked"))
        m_menu->trigger(id);
}

bool DBusMenuAdaptor::AboutToShow(int id)
{
    Q_UNUSED(id);
    return false;  // the layout is current already
}

DBusMenu::DBusMenu(QMenu *menu, QObject *parent) : QObject(parent), m_menu(menu)
{
    qDBusRegisterMetaType<DBusMenuNode>();
    m_adaptor = new DBusMenuAdaptor(this);
}

bool DBusMenu::registerAt(const QString &service, const QString &path, QString *error)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.registerObject(path, this)) {
        if (error)
            *error = QStringLiteral("could not register the tray menu at %1").arg(path);
        return false;
    }
    Q_UNUSED(service);
    return true;
}

void DBusMenu::refresh()
{
    ++m_revision;
    Q_EMIT m_adaptor->LayoutUpdated(m_revision, RootId);
}

DBusMenuNode DBusMenu::layout(int depth) const
{
    Q_UNUSED(depth);
    DBusMenuNode root;
    root.id = RootId;
    int id = 1;
    for (QAction *action : m_menu->actions()) {
        DBusMenuNode node;
        node.id = id++;
        if (action->isSeparator()) {
            node.properties.insert(QStringLiteral("type"), QStringLiteral("separator"));
        } else {
            // dbusmenu marks a keyboard mnemonic with "_", where Qt uses "&".
            QString label = action->text();
            label.replace(QLatin1Char('&'), QLatin1Char('_'));
            node.properties.insert(QStringLiteral("label"), label);
            node.properties.insert(QStringLiteral("enabled"), action->isEnabled());
            node.properties.insert(QStringLiteral("visible"), action->isVisible());
            if (action->isCheckable()) {
                // A checkmark: the host draws the box, with its state.
                node.properties.insert(QStringLiteral("toggle-type"), QStringLiteral("checkmark"));
                node.properties.insert(QStringLiteral("toggle-state"), action->isChecked() ? 1 : 0);
            }
        }
        root.children.append(node);
    }
    return root;
}

void DBusMenu::trigger(int id)
{
    const QList<QAction *> actions = m_menu->actions();
    if (id >= 1 && id <= actions.size() && !actions.at(id - 1)->isSeparator())
        actions.at(id - 1)->trigger();
}
