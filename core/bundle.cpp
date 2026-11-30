// SPDX-License-Identifier: GPL-3.0-or-later
#include "bundle.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

#include <private/qzipreader_p.h>
#include <private/qzipwriter_p.h>

namespace {
const char *ProfileEntry = "profile.json";
const char *AssetsFolder = "assets/";
}

bool isBundlePath(const QString &path)
{
    return QFileInfo(path).suffix().compare(bundleSuffix(), Qt::CaseInsensitive) == 0;
}

QString pictureLabel(const QString &path)
{
    const int root = path.indexOf(QLatin1String("/bundles/"));
    if (root < 0)
        return path;
    const int assets = path.indexOf(QLatin1String("/assets/"), root);
    return assets < 0 ? path : path.mid(assets + 1);
}

bool readBundle(const QString &path, QByteArray &json, QString &assetsDir, QString *error)
{
    auto fail = [error](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    QZipReader zip(path);
    if (zip.status() != QZipReader::NoError)
        return fail(QStringLiteral("cannot read %1 (not a bundle?)").arg(path));
    json = zip.fileData(QLatin1String(ProfileEntry));
    if (json.isEmpty())
        return fail(QStringLiteral("%1 has no %2").arg(path, QLatin1String(ProfileEntry)));

    // Extracted once per version of the file: the key changes when the bundle is saved again.
    const QFileInfo info(path);
    QCryptographicHash key(QCryptographicHash::Sha1);
    key.addData(info.absoluteFilePath().toUtf8());
    key.addData(QByteArray::number(info.size()));
    key.addData(QByteArray::number(info.lastModified().toMSecsSinceEpoch()));
    const QString root = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/bundles/")
                         + QString::fromLatin1(key.result().toHex());
    const QString assets = root + QLatin1Char('/') + QLatin1String(AssetsFolder);
    if (!QDir(assets).exists()) {
        QDir().mkpath(assets);
        for (const QZipReader::FileInfo &entry : zip.fileInfoList()) {
            if (!entry.filePath.startsWith(QLatin1String(AssetsFolder)) || entry.isDir)
                continue;
            QFile out(root + QLatin1Char('/') + entry.filePath);
            QDir().mkpath(QFileInfo(out).absolutePath());
            if (out.open(QIODevice::WriteOnly | QIODevice::Truncate))
                out.write(zip.fileData(entry.filePath));
        }
    }
    assetsDir = root;
    return true;
}

bool writeBundle(const QString &path, const Profile &profile, QString *error)
{
    auto fail = [error](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    Profile out = profile;
    QByteArray picture;
    QString pictureName;
    if (!out.backgroundImage.isEmpty()) {
        QFile source(out.backgroundImage);
        if (!source.open(QIODevice::ReadOnly))
            return fail(QStringLiteral("the picture %1 cannot be read; the bundle was not saved").arg(out.backgroundImage));
        picture = source.readAll();
        pictureName = QFileInfo(out.backgroundImage).fileName();
        out.backgroundImage = QLatin1String(AssetsFolder) + pictureName;
    }
    const QByteArray json = profileToJson(out);

    // Written beside the target, then moved into place: an interrupted save leaves the old bundle intact.
    const QString temporary = path + QStringLiteral(".tmp");
    {
        QZipWriter zip(temporary);
        if (zip.status() != QZipWriter::NoError)
            return fail(QStringLiteral("cannot write %1").arg(path));
        zip.addFile(QLatin1String(ProfileEntry), json);
        if (!pictureName.isEmpty())
            zip.addFile(QLatin1String(AssetsFolder) + pictureName, picture);
        zip.close();
    }
    if (QFile::exists(path) && !QFile::remove(path))
        return fail(QStringLiteral("cannot replace %1").arg(path));
    if (!QFile::rename(temporary, path))
        return fail(QStringLiteral("cannot move the bundle into place at %1").arg(path));
    return true;
}
