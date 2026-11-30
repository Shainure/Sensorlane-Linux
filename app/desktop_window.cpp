// SPDX-License-Identifier: GPL-3.0-or-later
#include "desktop_window.h"

#include "homeassistant.h"
#include "kwin_panel.h"
#include "profile_edit.h"

#include <QCloseEvent>
#include <QContextMenuEvent>
#include <QGuiApplication>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QResizeEvent>
#include <QScreen>
#include <QWindow>

#include <algorithm>

namespace {
constexpr int GripSize = 18;  // the bottom-right corner that resizes
constexpr int MinWidth = 160;
constexpr int MinHeight = 90;
}

DesktopWindow::DesktopWindow(Feed &feed, DesktopState state, HaClient *actions, bool embedded)
    : m_feed(feed), m_state(std::move(state)), m_actions(actions)
{
    if (m_actions) {
        connect(m_actions, &HaClient::serviceDone, this, [this](const QString &service, const QString &entity, bool ok, const QString &message) {
            if (!ok)
                QMessageBox::warning(this, tr("Quick action failed"), tr("%1 on %2: %3").arg(service, entity, message));
        });
    }
    // Tool: a utility window. KWin is told to keep it off the taskbar (see KWinPanel).
    setWindowFlags(Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus | Qt::Tool);
    // A transparent background (its alpha in the profile) shows what is behind the window.
    setAttribute(Qt::WA_TranslucentBackground);
    setWindowTitle(QStringLiteral("Sensorlane panel"));  // the title the KWin script finds the window by
    setMinimumSize(MinWidth, MinHeight);
    const Profile &p = feed.profile();
    resize(m_state.width > 0 ? m_state.width : p.width, m_state.height > 0 ? m_state.height : p.height);

    if (!embedded) {
        m_timer.setInterval(1000);
        QObject::connect(&m_timer, &QTimer::timeout, this, [this] { refresh(); });
        m_timer.start();

        m_changed.setSingleShot(true);
        m_changed.setInterval(50);
        // A Home Assistant change only redraws with the readings already taken: sensors are read once a second.
        QObject::connect(&m_changed, &QTimer::timeout, this, [this] {
            m_image = m_feed.renderChanged(QStringLiteral("ha/"));
            update();
        });
        feed.setOnChange([this] { if (!m_changed.isActive()) m_changed.start(); });
    }

    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(500);
    QObject::connect(&m_saveTimer, &QTimer::timeout, this, [this] { saveState(); });

    m_kwin = new KWinPanel(this);
    connect(m_kwin, &KWinPanel::moved, this, [this](const QRect &r) {
        m_state.hasPosition = true;
        m_state.x = r.x();
        m_state.y = r.y();
        m_saveTimer.start();
    });
    configureKWin(false);

    if (m_state.clickThrough)
        setMask(QRegion());  // an empty input region: pointer events go to the window below
    if (!embedded)
        refresh();
}

void DesktopWindow::configureKWin(bool forcePosition)
{
    KWinPanel::Settings s;
    s.onTop = m_state.alwaysOnTop;
    s.hasPosition = m_state.hasPosition;
    s.position = QRect(m_state.x, m_state.y, width(), height());
    s.forcePosition = forcePosition;
    m_kwin->configure(s);
}

void DesktopWindow::setAlwaysOnTop(bool on)
{
    // Only the stacking changes: the window is not hidden or re-created, so it stays where it is.
    m_state.alwaysOnTop = on;
    configureKWin(false);
    m_saveTimer.start();
}

void DesktopWindow::resetPosition()
{
    const QRect area = QGuiApplication::primaryScreen()->availableGeometry();
    const QPoint centre = area.center() - QPoint(width() / 2, height() / 2);
    m_state.hasPosition = true;
    m_state.x = centre.x();
    m_state.y = centre.y();
    configureKWin(true);
    m_saveTimer.start();
}

void DesktopWindow::refresh()
{
    m_image = m_feed.tick();
    update();
}

void DesktopWindow::closeEvent(QCloseEvent *event)
{
    // Closing the panel hides it: the app keeps running (its tray icon shows it again).
    event->ignore();
    hide();
}

void DesktopWindow::contextMenuEvent(QContextMenuEvent *event)
{
    // Non-blocking: a menu run with exec() would wait inside the event and grab the mouse.
    if (m_menu)
        m_menu->popup(event->globalPos());
}

void DesktopWindow::paintEvent(QPaintEvent *)
{
    if (m_image.isNull())
        return;
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.drawImage(rect(), m_image);
}

void DesktopWindow::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    m_saveTimer.start();
}

void DesktopWindow::runButton(const Item &item)
{
    if (item.confirm) {
        const auto answer = QMessageBox::question(this, tr("Quick action"),
                                                  tr("Run %1 on %2?").arg(item.haService, item.haEntity));
        if (answer != QMessageBox::Yes)
            return;
    }
    if (m_actions)
        m_actions->callService(item.haService, item.haEntity);
}

void DesktopWindow::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    // A press on a button runs it. The window's own coordinates are scaled to the canvas's.
    const Profile &profile = m_feed.profile();
    const QPointF canvasPoint(event->position().x() * profile.width / std::max(1, width()),
                              event->position().y() * profile.height / std::max(1, height()));
    const int hit = itemAt(profile, canvasPoint);
    if (hit >= 0 && profile.items.at(hit).kind == ItemKind::Button) {
        runButton(profile.items.at(hit));
        return;
    }
    // KWin takes over the drag or the resize until the mouse is released.
    if (QRect(width() - GripSize, height() - GripSize, GripSize, GripSize).contains(event->position().toPoint())) {
        if (windowHandle())
            windowHandle()->startSystemResize(Qt::BottomEdge | Qt::RightEdge);
    } else if (windowHandle()) {
        windowHandle()->startSystemMove();
    }
}

void DesktopWindow::saveState()
{
    m_state.width = width();
    m_state.height = height();
    QString error;
    if (!saveDesktopState(m_state, &error))
        qWarning("%s", qPrintable(error));
}
