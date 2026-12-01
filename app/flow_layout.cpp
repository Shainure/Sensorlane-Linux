// SPDX-License-Identifier: GPL-3.0-or-later
#include "flow_layout.h"

#include <algorithm>

namespace {
constexpr int MinimumRowWidth = 200;  // the narrowest a bar is asked to be (its items wrap within it)
}

FlowLayout::FlowLayout(QWidget *parent, int spacing) : QLayout(parent), m_spacing(spacing)
{
    setContentsMargins(6, 4, 6, 4);  // the bar's own padding, so its buttons do not touch the edges
}

FlowLayout::~FlowLayout()
{
    qDeleteAll(m_items);
}

void FlowLayout::addItem(QLayoutItem *item)
{
    m_items.append(item);
}

int FlowLayout::count() const
{
    return m_items.size();
}

QLayoutItem *FlowLayout::itemAt(int index) const
{
    return index >= 0 && index < m_items.size() ? m_items.at(index) : nullptr;
}

QLayoutItem *FlowLayout::takeAt(int index)
{
    return index >= 0 && index < m_items.size() ? m_items.takeAt(index) : nullptr;
}

Qt::Orientations FlowLayout::expandingDirections() const
{
    return Qt::Horizontal;
}

bool FlowLayout::hasHeightForWidth() const
{
    return true;
}

int FlowLayout::heightForWidth(int width) const
{
    const QMargins m = contentsMargins();
    return layoutRows(QRect(0, 0, width - m.left() - m.right(), 0), true) + m.top() + m.bottom();
}

void FlowLayout::setGeometry(const QRect &rect)
{
    QLayout::setGeometry(rect);
    const QMargins m = contentsMargins();
    layoutRows(rect.adjusted(m.left(), m.top(), -m.right(), -m.bottom()), false);
}

QSize FlowLayout::sizeHint() const
{
    // As wide as all its items in one row.
    int width = 0;
    for (const QLayoutItem *item : m_items) {
        if (!item->isEmpty())
            width += item->sizeHint().width() + m_spacing;
    }
    // Its content (without the spacing after the last item), with the margins added back once.
    const QMargins m = contentsMargins();
    const int content = std::max(0, width - m_spacing) + m.left() + m.right();
    return QSize(content, heightForWidth(content));
}

QSize FlowLayout::minimumSize() const
{
    // The narrowest the bar is asked to be: no narrower than a few buttons, or every item would take a row of its
    // own and the bar would be tall enough to stop the window from shrinking.
    int widest = 0;
    for (const QLayoutItem *item : m_items) {
        if (!item->isEmpty())
            widest = std::max(widest, item->minimumSize().width());
    }
    const QMargins m = contentsMargins();
    const int width = std::max(widest, MinimumRowWidth) + m.left() + m.right();
    return QSize(width, heightForWidth(width));
}

int FlowLayout::layoutRows(const QRect &rect, bool testOnly) const
{
    // The items of a row are centred on the row's height, so a label and a button line up.
    QList<QPair<QLayoutItem *, QSize>> row;
    int rowWidth = 0;
    int rowHeight = 0;
    int y = rect.y();
    auto placeRow = [&] {
        if (row.isEmpty())
            return;
        int x = rect.x();
        for (const auto &entry : std::as_const(row)) {
            if (!testOnly)
                entry.first->setGeometry(QRect(QPoint(x, y + (rowHeight - entry.second.height()) / 2), entry.second));
            x += entry.second.width() + m_spacing;
        }
        y += rowHeight + m_spacing;
        row.clear();
        rowWidth = 0;
        rowHeight = 0;
    };
    for (QLayoutItem *item : m_items) {
        if (item->isEmpty())
            continue;
        const QSize size = item->sizeHint();
        if (!row.isEmpty() && rowWidth + m_spacing + size.width() > rect.width())
            placeRow();  // out of room on this row: the item starts the next one
        rowWidth = row.isEmpty() ? size.width() : rowWidth + m_spacing + size.width();
        rowHeight = std::max(rowHeight, size.height());
        row.append(qMakePair(item, size));
    }
    placeRow();
    const int used = y - rect.y();
    return used > 0 ? used - m_spacing : 0;
}
