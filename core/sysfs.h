// SPDX-License-Identifier: GPL-3.0-or-later
// Reads the kernel's virtual files (/sys, /proc) as the normal user. The roots are
// injectable so tests can read a fixture tree instead of the real machine.
#pragma once

#include <QString>
#include <QStringList>

class Sysfs
{
public:
    enum class Status { Ok, Missing, Denied, Failed };

    explicit Sysfs(QString sysRoot = QStringLiteral("/sys"),
                   QString procRoot = QStringLiteral("/proc"));

    // Absolute path of a path relative to the sysfs / procfs root.
    QString sys(const QString &rel) const;
    QString proc(const QString &rel) const;

    // File text, trimmed. At most 4096 bytes are read; anything but a regular file fails.
    Status readFile(const QString &path, QString &text) const;
    Status readSys(const QString &rel, QString &text) const { return readFile(sys(rel), text); }
    Status readProc(const QString &rel, QString &text) const { return readFile(proc(rel), text); }

    // Names in a directory, sorted. Empty when it can't be listed.
    QStringList list(const QString &path) const;

    // Canonical path (links resolved), or empty.
    static QString realPath(const QString &path);

    const QString &sysRoot() const { return m_sys; }
    const QString &procRoot() const { return m_proc; }

private:
    QString m_sys;
    QString m_proc;
};
