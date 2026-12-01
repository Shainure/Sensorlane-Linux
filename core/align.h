// SPDX-License-Identifier: GPL-3.0-or-later
// Aligning and distributing items: where each rectangle goes. Sizes are kept; positions are whole pixels.
#pragma once

#include <QHash>
#include <QList>
#include <QPair>
#include <QRectF>
#include <QString>

enum class AlignEdge { Left, HCenter, Right, Top, VCenter, Bottom };

// What the items line up with: the outer edges of the selection, the item the selection started with
// (the key item), or the canvas.
enum class AlignReference { Selection, Key, Canvas };

// The rectangle moved so that one edge (or centre line) lines up with the target's. Its size is kept.
QRectF alignRect(const QRectF &rect, AlignEdge edge, const QRectF &target);

// Evenly spaced across the selection: the outer two stay where they are, and the others are placed
// with equal gaps between their edges. Fewer than three items are returned unchanged.
QHash<QString, QRectF> distributeRects(const QList<QPair<QString, QRectF>> &items, bool horizontal);
