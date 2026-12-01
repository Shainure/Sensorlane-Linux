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
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, [this] {
        // KWin not ready yet: try again in a little while (about two minutes at most).
        ++m_attempts;
        if (!load(m_settings) && m_attempts < 60)
            m_retry.start(2000);
    });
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
    m_settings = s;
    m_attempts = 0;
    m_retry.stop();
    if (!load(s))
        m_retry.start(2000);
}

bool KWinPanel::load(const Settings &s)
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
        return false;
    script.write(QStringLiteral(R"JS(
var TITLE = '%1';
var ON_TOP = %2;
var HAS_POS = %3;
var POS = { x: %4, y: %5, width: %6, height: %7 };
var FORCE = %8;
var last = HAS_POS ? POS : null;
var free = null;   // where the panel was last, not maximized or tiled: where a drop on a screen edge goes back to
var restoring = false;  // a snap-back is under way: KWin's intermediate sizes are not the panel's place
var restoreTries = 0;

function isPanel(w) {
    return w.resourceClass === 'sensorlane' && w.caption.indexOf(TITLE) === 0;
}
function rect(g) {
    return { x: Math.round(g.x), y: Math.round(g.y), width: Math.round(g.width), height: Math.round(g.height) };
}
// Maximized (both ways) or in a tile of KWin's quick tiling. Read as "no" when a KWin version lacks the property.
function isTiled(w) {
    return (w.maximizeMode || 0) > 0 || (w.tile !== null && w.tile !== undefined);
}
// KWin maximizes or tiles a window dropped on a screen edge. The panel is a plain window that stays where
// it is dropped, so that is undone: the panel goes back to where it was. The place is set once KWin has
// finished un-maximizing (setting it straight away is lost to that change).
function keepFree(w) {
    if (isTiled(w)) {
        if (!free)
            return;
        restoring = true;
        if (w.tile)
            w.tile = null;
        w.setMaximize(false, false);
        return;
    }
    if (restoring && free) {
        restoring = false;
        w.frameGeometry = free;
    }
}
function reportPlace(g) {
    last = g;
    callDBus('org.sensorlane.Panel', '/Panel', 'org.sensorlane.Panel', 'reportGeometry',
             g.x + ' ' + g.y + ' ' + g.width + ' ' + g.height);
}
function setup(w) {
    w.skipTaskbar = true;
    w.skipPager = true;
    w.skipSwitcher = true;
    w.keepAbove = ON_TOP;
    // The remembered position is applied to the panel, whether it is new or was already open when the script loaded.
    if (last) {
        w.frameGeometry = { x: last.x, y: last.y, width: w.frameGeometry.width, height: w.frameGeometry.height };
        if (FORCE) { last = null; }   // the forced position is applied once
    }
    // Where a snap-back goes: the panel's place from the start (until it is moved).
    if (last)
        free = rect(last);
    else if (!isTiled(w))
        free = rect(w.frameGeometry);
    if (isTiled(w))
        keepFree(w);
    w.frameGeometryChanged.connect(function () {
        // A snap-back in progress: KWin's own restore can land after ours, so the place is set again until it holds.
        if (restoring) {
            if (isTiled(w) || !free)
                return;
            var r = rect(w.frameGeometry);
            if (r.x === free.x && r.y === free.y && r.width === free.width && r.height === free.height) {
                restoring = false;
                restoreTries = 0;
                reportPlace(r);
            } else if (restoreTries < 10) {
                restoreTries++;
                w.frameGeometry = free;
            } else {
                restoring = false;
                restoreTries = 0;
            }
            return;
        }
        // KWin can report a maximized size before it marks the window maximized: so this reports only the
        // place the panel is in, and never takes a maximized size as the place to go back to.
        if (isTiled(w))
            return;
        reportPlace(rect(w.frameGeometry));
    });
    // While the panel is dragged, its place is where the drag has got to: that is where a drop on a screen edge goes back to.
    if (w.interactiveMoveResizeStepped) w.interactiveMoveResizeStepped.connect(function () {
        if (!isTiled(w))
            free = rect(w.frameGeometry);
    });
    // Each of these may be missing in some KWin versions: a missing signal must not stop the position from working.
    if (w.maximizedChanged) w.maximizedChanged.connect(function () { keepFree(w); });
    if (w.quickTileModeChanged) w.quickTileModeChanged.connect(function () { keepFree(w); });
    if (w.tileChanged) w.tileChanged.connect(function () { keepFree(w); });
    if (w.interactiveMoveResizeFinished) w.interactiveMoveResizeFinished.connect(function () { keepFree(w); });
}
for (const w of workspace.windowList()) {
    if (isPanel(w)) setup(w);
}
workspace.windowAdded.connect(function (w) {
    if (isPanel(w)) setup(w);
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
        QFile::remove(file);  // KWin not ready (or not here): the caller retries, the panel keeps its plain window
        return false;
    }
    m_scriptName = name;
    m_scriptFile = file;
    QDir().mkpath(QFileInfo(recordPath()).absolutePath());
    QFile record(recordPath());
    if (record.open(QIODevice::WriteOnly | QIODevice::Truncate))
        record.write(name.toUtf8());
    kwin.call(QStringLiteral("start"));
    return true;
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
