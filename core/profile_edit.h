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

// A new item of a kind, placed at a point, with a sensible default size and colours.
// `key` is the sensor it reads (may be empty for text and rect).
Item newItem(ItemKind kind, const QString &key, const QPointF &at);

enum class Handle { None, Move, Left, Right, Top, Bottom, TopLeft, TopRight, BottomLeft, BottomRight };

// The handle under a point on a rectangle's edge or corner (or Move inside it), else None.
Handle handleAt(const QRectF &rect, const QPointF &point, double tolerance);

// The rectangle after dragging `handle` by `delta` from `start`. The size never goes below minSize,
// and the edge opposite a dragged edge stays where it was.
QRectF resizedRect(const QRectF &start, Handle handle, const QPointF &delta, double minSize);
