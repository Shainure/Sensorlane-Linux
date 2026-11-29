// SPDX-License-Identifier: GPL-3.0-or-later
// The Home Assistant token, kept in KWallet (the KDE secret store), not in a file.
#pragma once

#include <QString>

// True when KWallet is running and enabled.
bool secretStoreAvailable();

// The stored token, or empty when there is none (or KWallet is not available: `error` says why).
QString readHaToken(QString *error = nullptr);

// Stores the token in KWallet, and returns true once it can be read back the same.
bool writeHaToken(const QString &token, QString *error = nullptr);
