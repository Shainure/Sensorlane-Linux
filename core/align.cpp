// SPDX-License-Identifier: GPL-3.0-or-later
#include "align.h"

#include <algorithm>
#include <cmath>

QRectF alignRect(const QRectF &rect, AlignEdge edge, const QRectF &target)
{
    double x = rect.left();
    double y = rect.top();
    switch (edge) {
    case AlignEdge::Left:    x = std::round(target.left()); break;
    case AlignEdge::HCenter: x = std::round(target.center().x() - rect.width() / 2); break;
    case AlignEdge::Right:   x = std::round(target.right() - rect.width()); break;
    case AlignEdge::Top:     y = std::round(target.top()); break;
    case AlignEdge::VCenter: y = std::round(target.center().y() - rect.height() / 2); break;
    case AlignEdge::Bottom:  y = std::round(target.bottom() - rect.height()); break;
    }
    return QRectF(x, y, rect.width(), rect.height());
}

QHash<QString, QRectF> distributeRects(const QList<QPair<QString, QRectF>> &items, bool horizontal)
{
    QHash<QString, QRectF> out;
    for (const auto &item : items)
        out.insert(item.first, item.second);
    if (items.size() < 3)
        return out;

    // Along the axis: the start and the length of each rectangle.
    auto start = [horizontal](const QRectF &r) { return horizontal ? r.left() : r.top(); };
    auto length = [horizontal](const QRectF &r) { return horizontal ? r.width() : r.height(); };
    QList<QPair<QString, QRectF>> sorted = items;
    std::stable_sort(sorted.begin(), sorted.end(), [&start](const auto &a, const auto &b) { return start(a.second) < start(b.second); });

    double total = 0;
    for (const auto &item : sorted)
        total += length(item.second);
    const double first = start(sorted.first().second);
    const double last = start(sorted.last().second) + length(sorted.last().second);
    const double gap = (last - first - total) / (sorted.size() - 1);

    double position = first;
    for (int i = 0; i < sorted.size(); ++i) {
        const QRectF &r = sorted.at(i).second;
        const double placed = std::round(position);
        out.insert(sorted.at(i).first, horizontal ? QRectF(placed, r.top(), r.width(), r.height())
                                                  : QRectF(r.left(), placed, r.width(), r.height()));
        position += length(r) + gap;
    }
    return out;
}
