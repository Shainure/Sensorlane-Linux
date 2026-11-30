// SPDX-License-Identifier: GPL-3.0-or-later
#include "renderer.h"

#include <QDateTime>
#include <QFileInfo>
#include <QFont>
#include <QPainter>
#include <QPainterPath>
#include <QHash>

#include <algorithm>
#include <cmath>

namespace {

// The fraction of the item's range a value is at, clamped to 0..1.
double fractionOf(const Item &item, double v)
{
    const double f = (v - item.min) / (item.max - item.min);
    return std::clamp(f, 0.0, 1.0);
}

// The bound value of an item for its statistic, and whether it is a text sensor.
double numberOf(const Item &item, const SensorHub &hub)
{
    return hub.value(item.binding.key, item.binding.stat);
}

void drawOutline(QPainter &p, const Item &item, const QRectF &r)
{
    if (!item.border.isValid() || item.borderWidth <= 0)
        return;
    QPen pen(item.border, item.borderWidth);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    const double inset = item.borderWidth / 2.0;
    if (item.radius > 0)
        p.drawRoundedRect(r.adjusted(inset, inset, -inset, -inset), item.radius, item.radius);
    else
        p.drawRect(r.adjusted(inset, inset, -inset, -inset));
}

void drawText(QPainter &p, const Item &item, const SensorHub &hub)
{
    QFont font(item.fontFamily);
    font.setPixelSize(std::max(1, static_cast<int>(std::round(item.fontSize))));
    font.setBold(item.bold);
    p.setFont(font);
    p.setPen(item.color);
    Qt::Alignment align = Qt::AlignVCenter;
    if (item.align == QLatin1String("center"))     align |= Qt::AlignHCenter;
    else if (item.align == QLatin1String("right")) align |= Qt::AlignRight;
    else                                           align |= Qt::AlignLeft;
    const QString text = formatValue(item, hub);
    // The shadow is the same text in its own color, moved by its offset, drawn first (under the text).
    if (item.shadowColor.isValid()) {
        p.setPen(item.shadowColor);
        p.drawText(item.rect.translated(item.shadowOffset), align | Qt::TextDontClip, text);
        p.setPen(item.color);
    }
    p.drawText(item.rect, align | Qt::TextDontClip, text);
}

void drawButton(QPainter &p, const Item &item, const SensorHub &hub)
{
    const QRectF r = item.rect;
    p.setPen(Qt::NoPen);
    p.setBrush(item.fill);
    if (item.radius > 0)
        p.drawRoundedRect(r, item.radius, item.radius);
    else
        p.fillRect(r, item.fill);
    drawOutline(p, item, r);
    QFont font(item.fontFamily);
    font.setPixelSize(std::max(1, static_cast<int>(std::round(item.fontSize))));
    font.setBold(item.bold);
    p.setFont(font);
    p.setPen(item.color);
    p.drawText(r, Qt::AlignCenter | Qt::TextDontClip, formatValue(item, hub));
}

void drawBar(QPainter &p, const Item &item, const SensorHub &hub)
{
    const QRectF r = item.rect;
    if (item.vertical) {
        if (item.background.alpha() > 0)
            p.fillRect(r, item.background);
        const double v = numberOf(item, hub);
        if (!std::isnan(v)) {
            const double f = fractionOf(item, v);
            p.setPen(Qt::NoPen);
            p.setBrush(item.fill);
            p.drawRect(QRectF(r.left(), r.bottom() - r.height() * f, r.width(), r.height() * f));
        }
        drawOutline(p, item, r);
        return;
    }
    if (item.background.alpha() == 0) {
        // no track
    } else if (item.radius > 0) {
        p.setPen(Qt::NoPen);
        p.setBrush(item.background);
        p.drawRoundedRect(r, item.radius, item.radius);
    } else {
        p.fillRect(r, item.background);
    }
    const double v = numberOf(item, hub);
    if (!std::isnan(v)) {
        const QRectF fill(r.left(), r.top(), r.width() * fractionOf(item, v), r.height());
        p.setPen(Qt::NoPen);
        p.setBrush(item.fill);
        if (item.radius > 0)
            p.drawRoundedRect(fill, item.radius, item.radius);
        else
            p.drawRect(fill);
    }
    drawOutline(p, item, r);
}

void drawGauge(QPainter &p, const Item &item, const SensorHub &hub)
{
    const double pen = item.thickness;
    const QRectF arc = item.rect.adjusted(pen / 2, pen / 2, -pen / 2, -pen / 2);
    p.setBrush(Qt::NoBrush);
    // Qt angles are in 1/16 degree, counter-clockwise: a clockwise sweep is negative.
    QPen track(item.background, pen);
    track.setCapStyle(Qt::FlatCap);
    p.setPen(track);
    p.drawArc(arc, static_cast<int>(item.startAngle * 16), static_cast<int>(-item.sweep * 16));
    const double v = numberOf(item, hub);
    if (!std::isnan(v)) {
        QPen value(item.fill, pen);
        value.setCapStyle(Qt::FlatCap);
        p.setPen(value);
        p.drawArc(arc, static_cast<int>(item.startAngle * 16),
                  static_cast<int>(-item.sweep * fractionOf(item, v) * 16));
    }
}

void drawGraph(QPainter &p, const Item &item, const SensorHub &hub)
{
    const QRectF r = item.rect;
    const QList<double> samples = hub.history(item.binding.key);
    if (samples.size() < 2)
        return;
    // The newest sample is at the right edge; the window is SensorHub::HistoryLength wide.
    const double pitch = r.width() / (SensorHub::HistoryLength - 1);
    QPainterPath path;
    const int n = samples.size();
    for (int i = 0; i < n; ++i) {
        const double x = r.right() - (n - 1 - i) * pitch;
        const double y = r.bottom() - fractionOf(item, samples.at(i)) * r.height();
        if (i == 0)
            path.moveTo(x, y);
        else
            path.lineTo(x, y);
    }
    if (item.area) {
        QPainterPath area = path;
        area.lineTo(r.right(), r.bottom());
        area.lineTo(r.right() - (n - 1) * pitch, r.bottom());
        area.closeSubpath();
        QColor shade = item.fill;
        shade.setAlpha(80);
        p.setPen(Qt::NoPen);
        p.setBrush(shade);
        p.drawPath(area);
    }
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(item.fill, 2));
    p.drawPath(path);
}

}  // namespace

QString formatValue(const Item &item, const SensorHub &hub)
{
    QString value = QStringLiteral("--");
    if (item.binding.isSet()) {
        const SensorInfo info = hub.info(item.binding.key);
        if (info.isText && item.binding.stat == Stat::Now) {
            const Reading r = hub.reading(item.binding.key);
            if (r.ok())
                value = r.text;
        } else {
            const double v = numberOf(item, hub);
            if (!std::isnan(v))
                value = QString::number(v, 'f', item.decimals);
        }
    }
    // The unit: the override if one is set, else the sensor's own; none when the unit is hidden.
    QString unit;
    if (item.showUnit && item.binding.isSet())
        unit = item.unit.isEmpty() ? hub.info(item.binding.key).unit : item.unit;
    else if (item.showUnit)
        unit = item.unit;
    QString out = item.text;
    out.replace(QStringLiteral("{value}"), value);
    out.replace(QStringLiteral("{unit}"), unit);
    return out;
}

namespace {

// A picture, read once per path. A file that is missing or unreadable is remembered as null, so it
// is not tried again on every frame.
// The cache follows the file: a picture overwritten on disk is read again at the next frame.
QImage cachedPicture(const QString &path)
{
    struct Entry {
        QDateTime modified;
        qint64 size = -1;
        QImage image;
    };
    static QHash<QString, Entry> cache;
    const QFileInfo info(path);
    if (!info.exists())
        return QImage();
    auto it = cache.constFind(path);
    if (it == cache.constEnd() || it->modified != info.lastModified() || it->size != info.size())
        it = cache.insert(path, Entry{info.lastModified(), info.size(), QImage(path)});
    return it->image;
}

// Draws a picture into an area: stretched to fill it, or scaled to cover it (cut at its edge) or to
// fit inside it (the whole picture, centred).
void drawFitted(QPainter &p, const QRectF &area, const QImage &picture, const QString &fit)
{
    if (fit == QLatin1String("stretch")) {
        p.drawImage(area, picture);
        return;
    }
    const double pw = picture.width(), ph = picture.height();
    const bool cover = fit == QLatin1String("cover");  // any other value is contain, as the inspector shows it
    const double scale = cover ? std::max(area.width() / pw, area.height() / ph)
                               : std::min(area.width() / pw, area.height() / ph);
    const QSizeF shown(pw * scale, ph * scale);
    const QRectF target(QPointF(area.left() + (area.width() - shown.width()) / 2,
                                area.top() + (area.height() - shown.height()) / 2), shown);
    p.save();
    p.setClipRect(area);  // a cover is cut at the area's edge
    p.drawImage(target, picture);
    p.restore();
}

void drawBackground(QPainter &p, const Profile &profile)
{
    if (profile.backgroundImage.isEmpty())
        return;
    const QImage picture = cachedPicture(profile.backgroundImage);
    if (picture.isNull())
        return;
    p.save();
    p.setOpacity(profile.backgroundOpacity);
    drawFitted(p, QRectF(0, 0, profile.width, profile.height), picture, profile.backgroundFit);
    p.restore();
}

void drawImageItem(QPainter &p, const Item &item)
{
    const QImage picture = cachedPicture(item.image);
    if (picture.isNull() || item.opacity <= 0)
        return;
    p.save();
    p.setOpacity(item.opacity);
    drawFitted(p, item.rect, picture, item.imageFit);
    p.restore();
}

}  // namespace

QImage renderProfile(const Profile &profile, const SensorHub &hub)
{
    QImage image(profile.width, profile.height, QImage::Format_ARGB32_Premultiplied);
    image.fill(profile.background);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    drawBackground(p, profile);
    for (const Item &item : profile.items) {
        if (!item.visible)
            continue;
        switch (item.kind) {
        case ItemKind::Text:
            drawText(p, item, hub);
            break;
        case ItemKind::Rect: {
            const QRectF r = item.rect;
            p.setPen(Qt::NoPen);
            p.setBrush(item.fill);
            if (item.radius > 0)
                p.drawRoundedRect(r, item.radius, item.radius);
            else
                p.fillRect(r, item.fill);
            drawOutline(p, item, r);
            break;
        }
        case ItemKind::Bar:
            drawBar(p, item, hub);
            break;
        case ItemKind::Gauge:
            drawGauge(p, item, hub);
            break;
        case ItemKind::Graph:
            drawGraph(p, item, hub);
            break;
        case ItemKind::Button:
            drawButton(p, item, hub);
            break;
        case ItemKind::Image:
            drawImageItem(p, item);
            break;
        }
    }
    p.end();
    return image;
}
