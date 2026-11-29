// SPDX-License-Identifier: GPL-3.0-or-later
#include "desktop_state.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

QString desktopStatePath()
{
    const QString config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    return config + QStringLiteral("/sensorlane/desktop.json");
}

DesktopState loadDesktopState()
{
    DesktopState state;
    QFile file(desktopStatePath());
    if (!file.open(QIODevice::ReadOnly))
        return state;
    const QJsonObject o = QJsonDocument::fromJson(file.readAll()).object();
    state.width = o.value(QLatin1String("width")).toInt();
    state.height = o.value(QLatin1String("height")).toInt();
    state.clickThrough = o.value(QLatin1String("clickThrough")).toBool();
    state.alwaysOnTop = o.value(QLatin1String("alwaysOnTop")).toBool();
    if (o.contains(QLatin1String("x")) && o.contains(QLatin1String("y"))) {
        state.hasPosition = true;
        state.x = o.value(QLatin1String("x")).toInt();
        state.y = o.value(QLatin1String("y")).toInt();
    }
    return state;
}

bool saveDesktopState(const DesktopState &state, QString *error)
{
    const QString path = desktopStatePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QJsonObject o;
    o.insert(QStringLiteral("width"), state.width);
    o.insert(QStringLiteral("height"), state.height);
    o.insert(QStringLiteral("clickThrough"), state.clickThrough);
    o.insert(QStringLiteral("alwaysOnTop"), state.alwaysOnTop);
    if (state.hasPosition) {
        o.insert(QStringLiteral("x"), state.x);
        o.insert(QStringLiteral("y"), state.y);
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = QStringLiteral("cannot write %1").arg(path);
        return false;
    }
    file.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
    return true;
}
