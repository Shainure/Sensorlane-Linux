// SPDX-License-Identifier: GPL-3.0-or-later
#include "kwin_panel.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QStringList>

namespace {
const char *ServiceName = "org.sensorlane.Panel";
const char *ObjectPath = "/Panel";
const char *Title = "Sensorlane panel";  // the panel's window title: how the script finds the window

QDBusInterface kwinScripting()
{
    return QDBusInterface(QStringLiteral("org.kde.KWin"), QStringLiteral("/Scripting"),
                          QStringLiteral("org.kde.kwin.Scripting"), QDBusConnection::sessionBus());
}
}  // namespace

namespace {
// The name of the script this app loaded. Kept on disk, so a run that was killed (and so never unloaded
// its script) does not leave a second script moving the panel.
QString recordPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/kwin-panel-loaded.txt");
}
}  // namespace

KWinPanel::KWinPanel(QObject *parent) : QObject(parent)
{
    // Scripts left by a run that was killed: their files are removed (the script itself is unloaded above).
    const QDir cache(QStandardPaths::writableLocation(QStandardPaths::CacheLocation));
    for (const QString &old : cache.entryList({QStringLiteral("kwin-panel-*.js")}, QDir::Files))
        QFile::remove(cache.filePath(old));

    QFile record(recordPath());
    if (record.open(QIODevice::ReadOnly)) {
        const QString stale = QString::fromUtf8(record.readAll()).trimmed();
        if (!stale.isEmpty())
            kwinScripting().call(QStringLiteral("unloadScript"), stale);
        record.close();
        QFile::remove(recordPath());
    }

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.registerService(QLatin1String(ServiceName)))
        bus.registerObject(QLatin1String(ObjectPath), this, QDBusConnection::ExportAllSlots);
    else
        qWarning("panel: could not own %s; the panel's position is not remembered", ServiceName);
}

KWinPanel::~KWinPanel()
{
    unload();
    QDBusConnection::sessionBus().unregisterObject(QLatin1String(ObjectPath));
}

void KWinPanel::unload()
{
    if (m_scriptName.isEmpty())
        return;
    kwinScripting().call(QStringLiteral("unloadScript"), m_scriptName);
    QFile::remove(m_scriptFile);
    QFile::remove(recordPath());
    m_scriptName.clear();
    m_scriptFile.clear();
}

void KWinPanel::configure(const Settings &s)
{
    // The position to place a new window at: the last one reported, else the one given.
    QRect remembered = s.hasPosition ? s.position : QRect();
    bool haveRemembered = s.hasPosition;
    if (m_hasLast) {
        remembered = m_last;
        haveRemembered = true;
    }
    if (s.forcePosition && s.hasPosition) {
        remembered = s.position;
        haveRemembered = true;
    }

    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QDir().mkpath(dir);
    const QString stamp = QString::number(QDateTime::currentMSecsSinceEpoch());
    const QString file = dir + QStringLiteral("/kwin-panel-%1.js").arg(stamp);
    QFile script(file);
    if (!script.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;
    script.write(QStringLiteral(R"JS(
var TITLE = '%1';
var ON_TOP = %2;
var HAS_POS = %3;
var POS = { x: %4, y: %5, width: %6, height: %7 };
var FORCE = %8;
var last = HAS_POS ? POS : null;

function isPanel(w) {
    return w.resourceClass === 'sensorlane' && w.caption.indexOf(TITLE) === 0;
}
function setup(w, isNew) {
    w.skipTaskbar = true;
    w.skipPager = true;
    w.skipSwitcher = true;
    w.keepAbove = ON_TOP;
    if (last && (FORCE || isNew)) {
        w.frameGeometry = { x: last.x, y: last.y, width: w.frameGeometry.width, height: w.frameGeometry.height };
        if (FORCE) { last = null; }   // the forced position is applied once
    }
    w.frameGeometryChanged.connect(function () {
        var g = w.frameGeometry;
        last = { x: Math.round(g.x), y: Math.round(g.y), width: Math.round(g.width), height: Math.round(g.height) };
        callDBus('org.sensorlane.Panel', '/Panel', 'org.sensorlane.Panel', 'reportGeometry',
                 last.x + ' ' + last.y + ' ' + last.width + ' ' + last.height);
    });
}
for (const w of workspace.windowList()) {
    if (isPanel(w)) setup(w, false);
}
workspace.windowAdded.connect(function (w) {
    if (isPanel(w)) setup(w, true);
});
)JS").arg(QLatin1String(Title))
                      .arg(s.onTop ? "true" : "false")
                      .arg(haveRemembered ? "true" : "false")
                      .arg(remembered.x()).arg(remembered.y())
                      .arg(remembered.width()).arg(remembered.height())
                      .arg(s.forcePosition ? "true" : "false")
                      .toUtf8());
    script.close();

    unload();
    const QString name = QStringLiteral("sensorlane-panel-%1").arg(stamp);
    QDBusInterface kwin = kwinScripting();
    QDBusReply<int> loaded = kwin.call(QStringLiteral("loadScript"), file, name);
    if (!loaded.isValid()) {
        QFile::remove(file);  // no KWin here: the panel keeps its plain window
        return;
    }
    m_scriptName = name;
    m_scriptFile = file;
    QDir().mkpath(QFileInfo(recordPath()).absolutePath());
    QFile record(recordPath());
    if (record.open(QIODevice::WriteOnly | QIODevice::Truncate))
        record.write(name.toUtf8());
    kwin.call(QStringLiteral("start"));
}

void KWinPanel::reportGeometry(const QString &geometry)
{
    const QStringList v = geometry.split(QLatin1Char(' '));
    if (v.size() != 4)
        return;
    m_last = QRect(v[0].toInt(), v[1].toInt(), v[2].toInt(), v[3].toInt());
    m_hasLast = true;
    Q_EMIT moved(m_last);
}
