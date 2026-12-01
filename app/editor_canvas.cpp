// SPDX-License-Identifier: GPL-3.0-or-later
#include "editor_canvas.h"

#include <QFileInfo>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>

#include <cstdio>
#include <QElapsedTimer>

#include <algorithm>
#include <cmath>

// SENSORLANE_TRACE=1 prints how long each paint and each drag step takes, to find slow parts.
namespace {
const bool traceOn = qEnvironmentVariableIsSet("SENSORLANE_TRACE");
QElapsedTimer traceClock;
qint64 lastPaintEnd = -1;
}

namespace {

// The handles drawn on the selected item, and their positions on its rectangle.
QList<QPointF> handlePoints(const QRectF &r)
{
    const QPointF cx((r.left() + r.right()) / 2, (r.top() + r.bottom()) / 2);
    return {r.topLeft(), QPointF(cx.x(), r.top()), r.topRight(), QPointF(r.right(), cx.y()),
            r.bottomRight(), QPointF(cx.x(), r.bottom()), r.bottomLeft(), QPointF(r.left(), cx.y())};
}

// The cursor for a handle: diagonal, vertical or horizontal resizing, or a move.
Qt::CursorShape cursorFor(Handle h)
{
    switch (h) {
    case Handle::TopLeft:
    case Handle::BottomRight: return Qt::SizeFDiagCursor;
    case Handle::TopRight:
    case Handle::BottomLeft:  return Qt::SizeBDiagCursor;
    case Handle::Left:
    case Handle::Right:       return Qt::SizeHorCursor;
    case Handle::Top:
    case Handle::Bottom:      return Qt::SizeVerCursor;
    case Handle::Move:        return Qt::SizeAllCursor;
    default:                  return Qt::ArrowCursor;
    }
}

}  // namespace

EditorCanvas::EditorCanvas(QWidget *parent) : QWidget(parent)
{
    // The checkerboard tile, owned by this widget (a static would outlive the application).
    m_checker = QPixmap(16, 16);
    m_checker.fill(QColor(QStringLiteral("#bdbdc4")));
    QPainter t(&m_checker);
    t.fillRect(0, 0, 8, 8, QColor(QStringLiteral("#8c8c94")));
    t.fillRect(8, 8, 8, 8, QColor(QStringLiteral("#8c8c94")));
    t.end();
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setMinimumSize(200, 150);
    m_previewTimer.setSingleShot(true);
    m_previewTimer.setInterval(16);
    connect(&m_previewTimer, &QTimer::timeout, this, [this] { flushPreview(); });
}

void EditorCanvas::flushPreview()
{
    if (!m_hasPending)
        return;
    m_hasPending = false;
    const qint64 started = traceOn ? traceClock.nsecsElapsed() : 0;
    if (m_pendingGroup)
        emit groupPreview(m_groupIndices, m_pendingGroupRects);  // the window updates the canvas here
    else
        emit rectPreview(m_pendingIndex, m_pendingRect);
    if (traceOn)
        fprintf(stderr, "trace: preview flushed, window took %.2f ms\n", (traceClock.nsecsElapsed() - started) / 1e6);
}

void EditorCanvas::setProfile(const Profile &profile)
{
    m_profile = profile;
    updateLayout();
    update();
}

void EditorCanvas::setFrame(const QImage &frame)
{
    m_frame = frame;
    rescaleFrame();
    update();
}

void EditorCanvas::rescaleFrame()
{
    m_frameScaled = QPixmap();
    if (m_frame.isNull())
        return;
    const QSize size = QSizeF(m_profile.width * m_scale, m_profile.height * m_scale).toSize();
    if (size.isEmpty())
        return;
    m_frameScaled = QPixmap::fromImage(m_frame.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
}

void EditorCanvas::setMargin(int pixels)
{
    m_margin = std::max(0, pixels);
    updateLayout();
    update();
}

void EditorCanvas::setGrid(const Grid &grid, bool show)
{
    m_grid = grid;
    m_showGrid = show;
    update();
}

void EditorCanvas::setSelected(int index)
{
    setSelection(index >= 0 ? QList<int>{index} : QList<int>(), index);
}

void EditorCanvas::setSelection(const QList<int> &indices, int primary)
{
    m_selection = indices;
    m_selected = primary;
    update();
}

void EditorCanvas::updateLayout()
{
    const double cw = std::max(1, m_profile.width);
    const double ch = std::max(1, m_profile.height);
    // The preview fits inside the widget less the margin on every side, and is centred there.
    const double availW = std::max(1.0, width() - 2.0 * m_margin);
    const double availH = std::max(1.0, height() - 2.0 * m_margin);
    m_scale = std::min(availW / cw, availH / ch);
    if (m_scale <= 0)
        m_scale = 1;
    const QSizeF shown(cw * m_scale, ch * m_scale);
    m_offset = QPointF(m_margin + (availW - shown.width()) / 2, m_margin + (availH - shown.height()) / 2);
    rescaleFrame();
}

void EditorCanvas::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    updateLayout();
}

QPointF EditorCanvas::toCanvas(const QPointF &p) const
{
    return (p - m_offset) / m_scale;
}

QRectF EditorCanvas::toWidget(const QRectF &r) const
{
    return QRectF(r.topLeft() * m_scale + m_offset, r.size() * m_scale);
}

void EditorCanvas::paintEvent(QPaintEvent *)
{
    if (traceOn && !traceClock.isValid())
        traceClock.start();
    const qint64 started = traceOn ? traceClock.nsecsElapsed() : 0;
    if (traceOn && lastPaintEnd >= 0)
        fprintf(stderr, "trace: paint gap %.1f ms\n", (started - lastPaintEnd) / 1e6);
    QPainter p(this);
    p.fillRect(rect(), QColor(QStringLiteral("#17171b")));
    const QRectF canvas = toWidget(QRectF(0, 0, m_profile.width, m_profile.height));
    // A checkerboard behind the canvas, so a transparent background shows as transparent.
    p.fillRect(canvas, QBrush(m_checker));
    // The frame already has the background (with its alpha); the background is drawn only before a frame exists.
    if (!m_frameScaled.isNull())
        p.drawPixmap(canvas.topLeft(), m_frameScaled);
    else
        p.fillRect(canvas, m_profile.background);
    p.setPen(QPen(QColor(QStringLiteral("#3a3a44")), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRect(canvas.adjusted(-0.5, -0.5, 0.5, 0.5));
    // An image item whose picture is missing draws nothing on the panel; here it shows a dashed outline.
    p.setPen(QPen(QColor(QStringLiteral("#ff6b6b")), 1, Qt::DashLine));
    for (const Item &item : m_profile.items) {
        if (item.kind == ItemKind::Image && !item.image.isEmpty() && !QFileInfo::exists(item.image))
            p.drawRect(toWidget(item.rect));
    }

    if (traceOn) {
        lastPaintEnd = traceClock.nsecsElapsed();
        fprintf(stderr, "trace: paint took %.2f ms\n", (lastPaintEnd - started) / 1e6);
    }
    if (m_showGrid && m_grid.step > 1 && m_scale * m_grid.step >= 4) {
        // Faint lines at offset + k * step, under the selection. Only where the cells are not too small to see.
        p.setPen(QPen(QColor(255, 255, 255, 40), 1));
        const double cell = m_grid.step;
        const double startX = m_grid.offsetX + std::floor((0 - m_grid.offsetX) / cell) * cell;
        for (double x = startX; x <= m_profile.width; x += cell) {
            const double px = toWidget(QRectF(x, 0, 0, 0)).left();
            if (x >= 0) p.drawLine(QPointF(px, canvas.top()), QPointF(px, canvas.bottom()));
        }
        const double startY = m_grid.offsetY + std::floor((0 - m_grid.offsetY) / cell) * cell;
        for (double y = startY; y <= m_profile.height; y += cell) {
            const double py = toWidget(QRectF(0, y, 0, 0)).top();
            if (y >= 0) p.drawLine(QPointF(canvas.left(), py), QPointF(canvas.right(), py));
        }
    }
    if (m_selected < 0 || m_selected >= m_profile.items.size())
        return;
    const QRectF box = toWidget(m_profile.items.at(m_selected).rect);
    p.setRenderHint(QPainter::Antialiasing, true);
    if (m_selection.size() > 1) {
        // Several selected: each is outlined, and a yellow box goes round them all. No handles: they are for one item.
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(QStringLiteral("#4da3ff")), 1.5, Qt::DashLine));
        QRectF group;
        bool first = true;
        for (int index : std::as_const(m_selection)) {
            if (index < 0 || index >= m_profile.items.size())
                continue;
            const QRectF r = toWidget(m_profile.items.at(index).rect);
            // The key item (the align reference) is outlined solid; the others dashed.
            p.setPen(index == m_selected ? QPen(QColor(QStringLiteral("#ffffff")), 2) : QPen(QColor(QStringLiteral("#4da3ff")), 1.5, Qt::DashLine));
            p.drawRect(r);
            group = first ? r : group.united(r);
            first = false;
        }
        if (!first) {
            p.setPen(QPen(QColor(QStringLiteral("#ffd166")), 1.5));
            p.drawRect(group.adjusted(-5, -5, 5, 5));
        }
        return;
    }
    p.setPen(QPen(QColor(QStringLiteral("#4da3ff")), 1.5, Qt::DashLine));
    p.drawRect(box);
    p.setPen(QPen(QColor(QStringLiteral("#ffffff")), 1));
    p.setBrush(QColor(QStringLiteral("#4da3ff")));
    for (const QPointF &h : handlePoints(box))
        p.drawRect(QRectF(h - QPointF(4, 4), QSizeF(8, 8)));
}

void EditorCanvas::mousePressEvent(QMouseEvent *event)
{
    setFocus();
    if (event->button() != Qt::LeftButton)
        return;
    const QPointF p = toCanvas(event->position());
    const int hit = itemAt(m_profile, p);
    // Ctrl or Shift click adds the item to the selection, or removes it: nothing is dragged.
    if (event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier)) {
        if (hit >= 0)
            emit selectionToggled(hit);
        return;
    }
    // Pressing an item of a selection of several drags the whole selection (its handles are not shown).
    if (m_selection.size() > 1 && isSelected(hit)) {
        m_groupDrag = true;
        m_groupIndices = m_selection;
        m_groupStart.clear();
        for (int index : std::as_const(m_groupIndices))
            m_groupStart.append(m_profile.items.at(index).rect);
        m_startRect = m_profile.items.at(hit).rect;  // the item under the pointer sets the snapping
        m_handle = Handle::Move;
        m_startPoint = p;
        m_dragging = true;
        emit editBegun();
        update();
        return;
    }
    // The selected item's handles take priority over the item under the pointer.
    Handle handle = Handle::None;
    if (m_selection.size() <= 1 && m_selected >= 0 && m_selected < m_profile.items.size())
        handle = handleAt(m_profile.items.at(m_selected).rect, p, handleTolerance());
    if (handle == Handle::None) {
        if (hit != m_selected) {
            m_selected = hit;
            emit selectionChanged(hit);
        }
        if (hit < 0)
            return;
        handle = Handle::Move;
    }
    m_groupDrag = false;
    m_dragging = true;
    m_handle = handle;
    m_startRect = m_profile.items.at(m_selected).rect;
    m_startPoint = p;
    emit editBegun();
    update();
}

void EditorCanvas::mouseMoveEvent(QMouseEvent *event)
{
    const qint64 handlerStart = traceOn ? traceClock.nsecsElapsed() : 0;
    if (traceOn)
        fprintf(stderr, "trace: move received (dragging %d)\n", int(m_dragging));
    const QPointF p = toCanvas(event->position());
    if (!m_dragging) {
        Handle h = Handle::None;
        if (m_selection.size() <= 1 && m_selected >= 0 && m_selected < m_profile.items.size())
            h = handleAt(m_profile.items.at(m_selected).rect, p, handleTolerance());
        if (h == Handle::None && itemAt(m_profile, p) >= 0)
            h = Handle::Move;
        setCursor(cursorFor(h));
        return;
    }
    const QPointF delta = p - m_startPoint;
    if (m_groupDrag) {
        // The anchor item snaps to the grid, and the others move by the same amount.
        QRectF anchor = m_startRect.translated(delta);
        if (!(event->modifiers() & Qt::ControlModifier))
            anchor = snapRect(anchor, Handle::Move, m_grid, MinItemSize);
        anchor.moveTopLeft(QPointF(std::round(anchor.left()), std::round(anchor.top())));  // a move keeps the size exactly
        const QPointF shift = anchor.topLeft() - m_startRect.topLeft();
        m_pendingGroupRects.clear();
        for (const QRectF &r : std::as_const(m_groupStart))
            m_pendingGroupRects.append(r.translated(shift));
        m_pendingGroup = true;
        m_hasPending = true;
        if (!m_previewTimer.isActive())
            m_previewTimer.start();
        return;
    }
    QRectF next = resizedRect(m_startRect, m_handle, delta, MinItemSize);
    // On the guide grid, unless Ctrl is held: the grid only helps placement, it never moves anything by itself.
    if (!(event->modifiers() & Qt::ControlModifier))
        next = snapRect(next, m_handle, m_grid, MinItemSize);
    // Whole canvas pixels.
    if (m_handle == Handle::Move) {
        // A move keeps the size: only the position is rounded (rounding both edges would change a fractional size).
        next.moveTopLeft(QPointF(std::round(next.left()), std::round(next.top())));
    } else {
        next = QRectF(QPointF(std::round(next.left()), std::round(next.top())),
                      QPointF(std::round(next.right()), std::round(next.bottom())));
    }
    // Coalesced: the latest rectangle is sent at most every 16 ms, so a fast mouse costs no more.
    m_pendingIndex = m_selected;
    m_pendingRect = next;
    m_pendingGroup = false;
    m_hasPending = true;
    if (!m_previewTimer.isActive())
        m_previewTimer.start();
    if (traceOn)
        fprintf(stderr, "trace: move handled in %.3f ms\n", (traceClock.nsecsElapsed() - handlerStart) / 1e6);
}

void EditorCanvas::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || !m_dragging)
        return;
    m_dragging = false;
    m_previewTimer.stop();
    flushPreview();  // the last position, before the edit ends
    const QString label = m_handle == Handle::Move ? QStringLiteral("Move") : QStringLiteral("Resize");
    emit editEnded(label);
}

void EditorCanvas::keyPressEvent(QKeyEvent *event)
{
    const int count = event->modifiers() & Qt::ShiftModifier ? 10 : 1;
    switch (event->key()) {
    case Qt::Key_Left:  emit nudged(-1, 0, count); return;
    case Qt::Key_Right: emit nudged(1, 0, count); return;
    case Qt::Key_Up:    emit nudged(0, -1, count); return;
    case Qt::Key_Down:  emit nudged(0, 1, count); return;
    default: QWidget::keyPressEvent(event);
    }
}
