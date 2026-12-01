// SPDX-License-Identifier: GPL-3.0-or-later
#include "align_icons.h"

#include <QApplication>
#include <QPainter>
#include <QPalette>
#include <QPixmap>

namespace {

// Three boxes of different sizes, lined up by one edge or centre, with the guide line they line up on.
// Vertical: the guide is a vertical line and the boxes stand side by side on the left, centre or right.
void drawAlign(QPainter &p, AlignIcon icon, const QColor &ink)
{
    p.setPen(Qt::NoPen);
    p.setBrush(ink);
    const int widths[] = {12, 8, 14};
    if (icon == AlignIcon::Left || icon == AlignIcon::HCenter || icon == AlignIcon::Right) {
        const int guide = icon == AlignIcon::Left ? 4 : icon == AlignIcon::HCenter ? 12 : 20;
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(ink, 1.5));
        p.drawLine(guide, 3, guide, 21);
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        for (int i = 0; i < 3; ++i) {
            const int w = widths[i];
            const int x = icon == AlignIcon::Left ? 7 : icon == AlignIcon::HCenter ? 12 - w / 2 : 17 - w;
            p.drawRect(QRect(x, 4 + i * 6, w, 4));
        }
        return;
    }
    // Horizontal: the guide is a horizontal line and the boxes stand in a row at the top, middle or bottom.
    const int guide = icon == AlignIcon::Top ? 4 : icon == AlignIcon::VCenter ? 12 : 20;
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(ink, 1.5));
    p.drawLine(3, guide, 21, guide);
    p.setPen(Qt::NoPen);
    p.setBrush(ink);
    for (int i = 0; i < 3; ++i) {
        const int h = widths[i];
        const int y = icon == AlignIcon::Top ? 7 : icon == AlignIcon::VCenter ? 12 - h / 2 : 17 - h;
        p.drawRect(QRect(4 + i * 6, y, 4, h));
    }
}

void drawDistribute(QPainter &p, bool horizontal, const QColor &ink)
{
    p.setPen(Qt::NoPen);
    p.setBrush(ink);
    // Three equal boxes with equal gaps between them: the outer two at the ends, the middle one centred.
    for (int i = 0; i < 3; ++i) {
        const int at = 3 + i * 8;
        if (horizontal)
            p.drawRect(QRect(at, 8, 5, 8));
        else
            p.drawRect(QRect(8, at, 8, 5));
    }
}

void drawSame(QPainter &p, AlignIcon icon, const QColor &ink)
{
    p.setPen(Qt::NoPen);
    p.setBrush(ink);
    if (icon == AlignIcon::SameWidth) {
        // Two boxes with the same width, one above the other.
        p.drawRect(QRect(3, 4, 18, 6));
        p.drawRect(QRect(3, 14, 18, 4));
    } else if (icon == AlignIcon::SameHeight) {
        // Two boxes with the same height, side by side.
        p.drawRect(QRect(3, 4, 6, 16));
        p.drawRect(QRect(13, 4, 8, 16));
    } else {
        // Two squares of the same size.
        p.drawRect(QRect(3, 3, 9, 9));
        p.drawRect(QRect(12, 12, 9, 9));
    }
}

void drawReference(QPainter &p, AlignIcon icon, const QColor &ink)
{
    if (icon == AlignIcon::RefSelection) {
        // A dashed frame round two boxes: the bounds of the selection.
        p.setPen(QPen(ink, 1.2, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRect(2, 2, 20, 20));
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawRect(QRect(5, 6, 6, 5));
        p.drawRect(QRect(13, 13, 6, 5));
    } else if (icon == AlignIcon::RefKey) {
        // Two boxes; the key item is the solid one with a heavy frame.
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawRect(QRect(14, 14, 7, 7));
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(ink, 2));
        p.drawRect(QRect(3, 3, 9, 9));
    } else {
        // The canvas: a frame, with one box in the middle of it.
        p.setPen(QPen(ink, 1.5));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRect(2, 2, 20, 20));
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawRect(QRect(8, 8, 8, 8));
    }
}

}  // namespace

QIcon alignIcon(AlignIcon icon)
{
    const QColor ink = QApplication::palette().color(QPalette::WindowText);
    QPixmap pixmap(24, 24);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing, true);
    switch (icon) {
    case AlignIcon::Left:
    case AlignIcon::HCenter:
    case AlignIcon::Right:
    case AlignIcon::Top:
    case AlignIcon::VCenter:
    case AlignIcon::Bottom:
        drawAlign(p, icon, ink);
        break;
    case AlignIcon::DistributeH:
        drawDistribute(p, true, ink);
        break;
    case AlignIcon::DistributeV:
        drawDistribute(p, false, ink);
        break;
    case AlignIcon::RefSelection:
    case AlignIcon::RefKey:
    case AlignIcon::RefCanvas:
        drawReference(p, icon, ink);
        break;
    case AlignIcon::SameWidth:
    case AlignIcon::SameHeight:
    case AlignIcon::SameSize:
        drawSame(p, icon, ink);
        break;
    }
    p.end();
    return QIcon(pixmap);
}
