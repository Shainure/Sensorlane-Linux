// SPDX-License-Identifier: GPL-3.0-or-later
#include "sysfs.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

Sysfs::Sysfs(QString sysRoot, QString procRoot)
    : m_sys(std::move(sysRoot)), m_proc(std::move(procRoot))
{
}

QString Sysfs::sys(const QString &rel) const
{
    return m_sys + QLatin1Char('/') + rel;
}

QString Sysfs::proc(const QString &rel) const
{
    return m_proc + QLatin1Char('/') + rel;
}

Sysfs::Status Sysfs::readFile(const QString &path, QString &text) const
{
    text.clear();
    const QFileInfo info(path);
    if (!info.exists())          // a dangling link counts as missing
        return Status::Missing;
    if (!info.isFile())          // a folder, FIFO or device: never read, never waited on
        return Status::Failed;
    if (!info.isReadable())      // the mode says no: the OS would refuse the read
        return Status::Denied;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return file.error() == QFileDevice::PermissionsError ? Status::Denied : Status::Failed;
    const QByteArray bytes = file.read(4096);
    if (file.error() != QFileDevice::NoError)
        return Status::Failed;
    text = QString::fromUtf8(bytes).trimmed();
    return Status::Ok;
}

QStringList Sysfs::list(const QString &path) const
{
    QDir dir(path);
    if (!dir.exists())
        return {};
    QStringList names = dir.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System, QDir::Name);
    return names;
}

QString Sysfs::realPath(const QString &path)
{
    const QString canonical = QFileInfo(path).canonicalFilePath();
    return canonical;
}
