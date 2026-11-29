// SPDX-License-Identifier: GPL-3.0-or-later
#include "version.h"

#include <QCoreApplication>
#include <QFile>

QString buildLabel()
{
    QFile file(QCoreApplication::applicationDirPath() + QStringLiteral("/build_number.txt"));
    QString text;
    if (file.open(QIODevice::ReadOnly))
        text = QString::fromUtf8(file.readAll()).trimmed();
    const QString version = QStringLiteral("v%1").arg(QLatin1String(SENSORLANE_VERSION));
    return text.isEmpty() ? version : QStringLiteral("%1 · build %2").arg(version, text);
}
