// SPDX-License-Identifier: GPL-3.0-or-later
// Editing rules for profiles, kept free of widgets so they can be tested: which item is under
// a point, which handle is grabbed, how a rectangle is resized, and how new items start.
#pragma once

#include "profile.h"

#include <QPointF>
#include <QRectF>

// The index of the topmost visible item under the point, or -1.
int itemAt(const Profile &profile, const QPointF &point);

// An id not used by any item, derived from a base such as "text".
QString uniqueItemId(const Profile &profile, const QString &base);

// The width a text item needs for its text as it reads now: {value} as three digits, {unit} as `unit`.
// `font` is the family; the size and weight come from the item.
double fitTextWidth(const Item &item, const QString &unit);

// The width a text item needs for the text it shows now (its value, as read, with the unit): "Fit to value".
double fitValueWidth(const Item &item, const QString &shownText);

// A new item of a kind, placed at a point, with a sensible default size and colors.
// `key` is the sensor it reads (may be empty for text and rect).
Item newItem(ItemKind kind, const QString &key, const QPointF &at);

// The smallest width or height an item can have: small enough to fit anything, big enough to stay visible.
constexpr double MinItemSize = 10;

enum class Handle { None, Move, Left, Right, Top, Bottom, TopLeft, TopRight, BottomLeft, BottomRight };

// The handle under a point on a rectangle's edge or corner (or Move inside it), else None.
Handle handleAt(const QRectF &rect, const QPointF &point, double tolerance);

// Grid snapping, for the editor's guide grid (see Grid). A step of 1 means no grid: nothing snaps.
// A move snaps the top-left corner and keeps the size; a resize snaps the edges being dragged, and the
// minimum size still holds. The snapped rectangle may be off the grid where the minimum size forces it.
QRectF snapRect(const QRectF &rect, Handle handle, const Grid &grid, double minSize);

// The rectangle after an arrow key: `direction` is -1, 0 or 1 per axis. On the grid, the item moves
// `count` lines in that direction. Off the grid, the first press goes to the next line, so the item
// aligns; a step of 1 moves `count` pixels.
QRectF gridStepped(const QRectF &rect, int dirX, int dirY, int count, const Grid &grid);

// The rectangle after dragging `handle` by `delta` from `start`. The size never goes below minSize,
// and the edge opposite a dragged edge stays where it was.
QRectF resizedRect(const QRectF &start, Handle handle, const QPointF &delta, double minSize);
