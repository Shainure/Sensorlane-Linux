// SPDX-License-Identifier: GPL-3.0-or-later
// The editor's canvas: the live frame of the profile, with the selected item's outline and
// handles. Drag an item to move it, drag a handle to resize it, arrow keys nudge it.
// Changes are reported to the window, which records them in the undo history.
#pragma once

#include "profile.h"

#include <QImage>
#include <QPixmap>
#include <QTimer>
#include <QPointF>
#include <QRectF>
#include <QWidget>

class QResizeEvent;

#include "profile_edit.h"

class EditorCanvas : public QWidget
{
    Q_OBJECT

public:
    explicit EditorCanvas(QWidget *parent = nullptr);

    void setProfile(const Profile &profile);   // the geometry shown and edited
    void setFrame(const QImage &frame);        // the live picture under the outlines
    void setSelected(int index);
    // The selected items. Each is outlined; the handles show only when one item is selected.
    void setSelection(const QList<int> &indices, int primary);
    // The empty space around the preview, in pixels, so its edges do not touch the surrounding panels.
    void setMargin(int pixels);
    // The guide grid: snapping while dragging, and lines when shown (editor only, never in the panel).
    void setGrid(const Grid &grid, bool show);
    int selected() const { return m_selected; }

signals:
    void selectionChanged(int index);
    void selectionToggled(int index);  // Ctrl or Shift click: add the item to the selection, or remove it
    void groupPreview(const QList<int> &indices, const QList<QRectF> &rects);  // a drag of several: their new rectangles
    void editBegun();
    void rectPreview(int index, QRectF rect);  // during a drag: the item's new rectangle
    void editEnded(const QString &label);      // the drag is over: one undo step
    void nudged(int dirX, int dirY, int count); // an arrow key: a direction per axis, and 1 (or 10 with Shift) lines/pixels

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void updateLayout();
    void rescaleFrame();
    void flushPreview();
    QPointF toCanvas(const QPointF &widgetPoint) const;
    QRectF toWidget(const QRectF &canvasRect) const;
    double handleTolerance() const { return 6.0 / m_scale; }

    Profile m_profile;
    Grid m_grid;
    bool m_showGrid = false;
    QImage m_frame;
    QPixmap m_checker;      // the tile behind a transparent canvas
    QPixmap m_frameScaled;  // the frame at the size it is shown: scaled once, not on every paint
    int m_selected = -1;
    QList<int> m_selection;  // every selected item (m_selected is the one the handles belong to when alone)
    bool isSelected(int index) const { return m_selection.contains(index); }
    double m_scale = 1.0;
    int m_margin = 20;
    QPointF m_offset;     // widget position of the canvas's top-left corner

    bool m_dragging = false;
    bool m_groupDrag = false;     // dragging several selected items together
    QList<int> m_groupIndices;    // their indices, and their rectangles when the drag began
    QList<QRectF> m_groupStart;
    bool m_pendingGroup = false;  // the pending preview is a group (not one rectangle)
    QList<QRectF> m_pendingGroupRects;
    QTimer m_previewTimer;  // drag updates are sent at most every 16 ms
    bool m_hasPending = false;
    int m_pendingIndex = -1;
    QRectF m_pendingRect;
    Handle m_handle = Handle::None;
    QRectF m_startRect;
    QPointF m_startPoint;  // in canvas coordinates
};
