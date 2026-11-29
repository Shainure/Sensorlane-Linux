// SPDX-License-Identifier: GPL-3.0-or-later
#include "secret_store.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>

namespace {
const char *Service = "org.kde.kwalletd6";
const char *ObjectPath = "/modules/kwalletd6";
const char *Interface = "org.kde.KWallet";
const char *AppId = "sensorlane";
const char *Folder = "Sensorlane";
const char *Key = "ha_token";

QDBusInterface wallet()
{
    return QDBusInterface(QLatin1String(Service), QLatin1String(ObjectPath), QLatin1String(Interface),
                          QDBusConnection::sessionBus());
}

// Opens the default wallet and our folder in it. Returns the handle, or -1 with `error` set.
int openFolder(QString *error)
{
    QDBusInterface kwallet = wallet();
    QDBusReply<QString> name = kwallet.call(QStringLiteral("networkWallet"));
    if (!name.isValid()) {
        if (error)
            *error = name.error().message();
        return -1;
    }
    // The window id is 0: KWallet asks for an unlock without a parent window, when it is locked.
    QDBusReply<int> handle = kwallet.call(QStringLiteral("open"), name.value(), qlonglong(0), QLatin1String(AppId));
    if (!handle.isValid() || handle.value() < 0) {
        if (error)
            *error = QStringLiteral("KWallet is locked or access was not allowed");
        return -1;
    }
    QDBusReply<bool> has = kwallet.call(QStringLiteral("hasFolder"), handle.value(), QLatin1String(Folder), QLatin1String(AppId));
    if (has.isValid() && !has.value())
        kwallet.call(QStringLiteral("createFolder"), handle.value(), QLatin1String(Folder), QLatin1String(AppId));
    return handle.value();
}

void closeWallet(int handle)
{
    wallet().call(QStringLiteral("close"), handle, false, QLatin1String(AppId));
}
}  // namespace

bool secretStoreAvailable()
{
    QDBusReply<bool> enabled = wallet().call(QStringLiteral("isEnabled"));
    return enabled.isValid() && enabled.value();
}

QString readHaToken(QString *error)
{
    const int handle = openFolder(error);
    if (handle < 0)
        return {};
    QDBusReply<QString> value = wallet().call(QStringLiteral("readPassword"), handle, QLatin1String(Folder),
                                              QLatin1String(Key), QLatin1String(AppId));
    closeWallet(handle);
    return value.isValid() ? value.value() : QString();
}

bool writeHaToken(const QString &token, QString *error)
{
    const int handle = openFolder(error);
    if (handle < 0)
        return false;
    QDBusReply<int> status = wallet().call(QStringLiteral("writePassword"), handle, QLatin1String(Folder),
                                           QLatin1String(Key), token, QLatin1String(AppId));
    closeWallet(handle);
    if (!status.isValid() || status.value() != 0) {
        if (error)
            *error = QStringLiteral("KWallet write failed");
        return false;
    }
    return readHaToken(error) == token;
}
