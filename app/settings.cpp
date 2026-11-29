// SPDX-License-Identifier: GPL-3.0-or-later
#include "settings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

namespace {
QString settingsPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/sensorlane/settings.json");
}
QString autostartPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/autostart/sensorlane.desktop");
}
}  // namespace

QString loadPanelProfilePath()
{
    QFile file(settingsPath());
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(file.readAll()).object().value(QLatin1String("profile")).toString();
}

bool savePanelProfilePath(const QString &path, QString *error)
{
    QDir().mkpath(QFileInfo(settingsPath()).absolutePath());
    QJsonObject o;
    o.insert(QStringLiteral("profile"), path);
    QFile file(settingsPath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = QStringLiteral("cannot write %1").arg(settingsPath());
        return false;
    }
    file.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
    return true;
}

bool autostartEnabled()
{
    return QFileInfo::exists(autostartPath());
}

bool setAutostart(bool on, QString *error)
{
    if (!on) {
        QFile::remove(autostartPath());
        return true;
    }
    QDir().mkpath(QFileInfo(autostartPath()).absolutePath());
    QFile file(autostartPath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = QStringLiteral("cannot write %1").arg(autostartPath());
        return false;
    }
    file.write(QStringLiteral("[Desktop Entry]\nType=Application\nName=Sensorlane\nComment=Sensors on a panel\n"
                              "Exec=%1\nIcon=utilities-system-monitor\nX-GNOME-Autostart-enabled=true\n")
                   .arg(QCoreApplication::applicationFilePath())
                   .toUtf8());
    return true;
}
