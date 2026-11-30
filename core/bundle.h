// SPDX-License-Identifier: GPL-3.0-or-later
// A profile bundle (.slp): a zip with profile.json at the root and the pictures in assets/. The profile
// and everything it uses travel together. A plain .json profile still loads, with pictures beside it.
#pragma once

#include "profile.h"

#include <QString>

// True for a bundle path (the .slp extension).
bool isBundlePath(const QString &path);

// Reads a bundle: its profile.json, and its pictures extracted to a cache folder (assetsDir), where the
// profile's relative picture paths resolve. The cache is keyed by the file's path, size and time.
bool readBundle(const QString &path, QByteArray &json, QString &assetsDir, QString *error = nullptr);

// Writes a bundle: the profile, and the picture it uses copied into assets/. Written to a temporary file
// first, so a failed save never leaves a damaged bundle.
bool writeBundle(const QString &path, const Profile &profile, QString *error = nullptr);

// The picture as the user sees it: a picture taken from a bundle shows as its place in the bundle
// ("assets/Panel M.png"), anything else as its path.
QString pictureLabel(const QString &path);

// The extension a new bundle gets.
inline QString bundleSuffix() { return QStringLiteral("slp"); }
