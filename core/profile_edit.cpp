// SPDX-License-Identifier: GPL-3.0-or-later
#include "profile_edit.h"

#include <QFontMetricsF>
#include <algorithm>
#include <cmath>

#include <QSet>

#include <algorithm>
#include <cmath>

int itemAt(const Profile &profile, const QPointF &point)
{
    // Items are drawn in order, so the last one that contains the point is the topmost.
    for (int i = profile.items.size() - 1; i >= 0; --i) {
        const Item &item = profile.items.at(i);
        if (item.visible && item.rect.contains(point))
            return i;
    }
    return -1;
}

QString uniqueItemId(const Profile &profile, const QString &base)
{
    QSet<QString> used;
    for (const Item &item : profile.items)
        used.insert(item.id);
    if (!used.contains(base))
        return base;
    for (int n = 2;; ++n) {
        const QString candidate = QStringLiteral("%1-%2").arg(base).arg(n);
        if (!used.contains(candidate))
            return candidate;
    }
}

Item newItem(ItemKind kind, const QString &key, const QPointF &at)
{
    Item item;
    item.kind = kind;
    item.binding.key = key;
    item.binding.stat = Stat::Now;
    const QString base = itemKindToString(kind);
    item.id = base;
    switch (kind) {
    case ItemKind::Text:
        item.rect = QRectF(at.x(), at.y(), 40, 40);  // a text item is as wide as its text: Fit to text sets it
        item.text = key.isEmpty() ? QStringLiteral("Text") : QStringLiteral("{value}{unit}");
        item.fontSize = 24;
        break;
    case ItemKind::Rect:
        item.rect = QRectF(at.x(), at.y(), 120, 80);
        item.fill = QColor(QStringLiteral("#303038"));
        item.radius = 6;
        break;
    case ItemKind::Bar:
        item.rect = QRectF(at.x(), at.y(), 240, 20);
        item.radius = 4;
        break;
    case ItemKind::Gauge:
        item.rect = QRectF(at.x(), at.y(), 140, 140);
        break;
    case ItemKind::Graph:
        item.rect = QRectF(at.x(), at.y(), 260, 110);
        item.area = true;
        break;
    case ItemKind::Image:
        item.rect = QRectF(at.x(), at.y(), 160, 120);
        break;
    case ItemKind::Button:
        item.rect = QRectF(at.x(), at.y(), 160, 48);
        item.text = QStringLiteral("Button");
        item.fontSize = 20;
        item.bold = true;
        item.fill = QColor(QStringLiteral("#3a6ea5"));
        item.color = QColor(QStringLiteral("#ffffff"));
        item.radius = 8;
        break;
    }
    return item;
}

Handle handleAt(const QRectF &rect, const QPointF &point, double tolerance)
{
    const bool nearLeft = std::abs(point.x() - rect.left()) <= tolerance;
    const bool nearRight = std::abs(point.x() - rect.right()) <= tolerance;
    const bool nearTop = std::abs(point.y() - rect.top()) <= tolerance;
    const bool nearBottom = std::abs(point.y() - rect.bottom()) <= tolerance;
    const bool inX = point.x() >= rect.left() - tolerance && point.x() <= rect.right() + tolerance;
    const bool inY = point.y() >= rect.top() - tolerance && point.y() <= rect.bottom() + tolerance;
    if (!inX || !inY)
        return Handle::None;
    if (nearLeft && nearTop)     return Handle::TopLeft;
    if (nearRight && nearTop)    return Handle::TopRight;
    if (nearLeft && nearBottom)  return Handle::BottomLeft;
    if (nearRight && nearBottom) return Handle::BottomRight;
    if (nearLeft)                return Handle::Left;
    if (nearRight)               return Handle::Right;
    if (nearTop)                 return Handle::Top;
    if (nearBottom)              return Handle::Bottom;
    return rect.contains(point) ? Handle::Move : Handle::None;
}

QRectF resizedRect(const QRectF &start, Handle handle, const QPointF &delta, double minSize)
{
    double left = start.left(), right = start.right(), top = start.top(), bottom = start.bottom();
    switch (handle) {
    case Handle::Move:
        return start.translated(delta);
    case Handle::None:
        return start;
    case Handle::Left:
    case Handle::TopLeft:
    case Handle::BottomLeft:
        left = std::min(start.left() + delta.x(), right - minSize);
        break;
    case Handle::Right:
    case Handle::TopRight:
    case Handle::BottomRight:
        right = std::max(start.right() + delta.x(), left + minSize);
        break;
    default:
        break;
    }
    switch (handle) {
    case Handle::Top:
    case Handle::TopLeft:
    case Handle::TopRight:
        top = std::min(start.top() + delta.y(), bottom - minSize);
        break;
    case Handle::Bottom:
    case Handle::BottomLeft:
    case Handle::BottomRight:
        bottom = std::max(start.bottom() + delta.y(), top + minSize);
        break;
    default:
        break;
    }
    return QRectF(QPointF(left, top), QPointF(right, bottom));
}

double fitValueWidth(const Item &item, const QString &shownText)
{
    QFont font(item.fontFamily);
    font.setPixelSize(std::max(1, static_cast<int>(std::round(item.fontSize))));
    font.setBold(item.bold);
    return std::max(MinItemSize, std::ceil(QFontMetricsF(font).horizontalAdvance(shownText)) + 4);
}

double fitTextWidth(const Item &item, const QString &unit)
{
    // The widest value the item usually shows: three whole digits (a percentage reaches 100), then the decimal
    // places the item shows, then the unit. Not a fixed ".0": that made every item two characters too wide.
    QString digits = QStringLiteral("000");
    if (item.decimals > 0)
        digits += QLatin1Char('.') + QString(item.decimals, QLatin1Char('0'));
    QString sample = item.text;
    sample.replace(QStringLiteral("{value}"), digits);
    // "Show unit" off: the unit is not drawn, so it takes no room.
    sample.replace(QStringLiteral("{unit}"), item.showUnit ? unit : QString());
    QFont font(item.fontFamily);
    font.setPixelSize(std::max(1, static_cast<int>(std::round(item.fontSize))));
    font.setBold(item.bold);
    return std::max(MinItemSize, std::ceil(QFontMetricsF(font).horizontalAdvance(sample)) + 4);
}

namespace {

// The grid lines around a value: the one at or below it, and the one at or above it.
double lineBelow(double v, int offset, int step)
{
    return offset + std::floor((v - offset) / step) * step;
}

double lineAbove(double v, int offset, int step)
{
    return offset + std::ceil((v - offset) / step) * step;
}

// The grid line nearest to a value (the lower one when it is exactly halfway).
double nearestLine(double v, int offset, int step)
{
    const double below = lineBelow(v, offset, step);
    const double above = below + step;
    return (v - below) <= (above - v) ? below : above;
}

}  // namespace

QRectF snapRect(const QRectF &rect, Handle handle, const Grid &grid, double minSize)
{
    if (grid.step <= 1)
        return rect;
    const int s = grid.step;
    auto snapX = [&grid, s](double v) { return nearestLine(v, grid.offsetX, s); };
    auto snapY = [&grid, s](double v) { return nearestLine(v, grid.offsetY, s); };
    double left = rect.left(), right = rect.right(), top = rect.top(), bottom = rect.bottom();
    switch (handle) {
    case Handle::Move: {
        // The size is kept: only the top-left corner is placed on the grid.
        const double w = rect.width(), h = rect.height();
        left = snapX(left);
        top = snapY(top);
        right = left + w;
        bottom = top + h;
        break;
    }
    case Handle::Left:
    case Handle::TopLeft:
    case Handle::BottomLeft:
        left = std::min(snapX(left), right - minSize);
        break;
    case Handle::Right:
    case Handle::TopRight:
    case Handle::BottomRight:
        right = std::max(snapX(right), left + minSize);
        break;
    default:
        break;
    }
    switch (handle) {
    case Handle::Top:
    case Handle::TopLeft:
    case Handle::TopRight:
        top = std::min(snapY(top), bottom - minSize);
        break;
    case Handle::Bottom:
    case Handle::BottomLeft:
    case Handle::BottomRight:
        bottom = std::max(snapY(bottom), top + minSize);
        break;
    default:
        break;
    }
    return QRectF(QPointF(left, top), QPointF(right, bottom));
}

QRectF gridStepped(const QRectF &rect, int dirX, int dirY, int count, const Grid &grid)
{
    if (grid.step <= 1)
        return rect.translated(dirX * count, dirY * count);
    const int s = grid.step;
    auto move = [s, count](double v, int dir, int offset) {
        if (dir == 0)
            return v;
        const double floorLine = lineBelow(v, offset, s);
        if (dir > 0)
            return floorLine + count * s;                 // the next line up, or count lines from the one below
        const double ceilLine = lineAbove(v, offset, s);  // the line at or above; from there count lines back
        return ceilLine - count * s;
    };
    return QRectF(QPointF(move(rect.left(), dirX, grid.offsetX), move(rect.top(), dirY, grid.offsetY)), rect.size());
}
