// SPDX-License-Identifier: GPL-3.0-or-later
#include "profile.h"

#include "bundle.h"
#include "defaults.h"

#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>

namespace {

const char *const FormatName = "sensorlane.profile/1";

QString colorText(const QColor &c)
{
    return c.alpha() == 255 ? c.name(QColor::HexRgb) : c.name(QColor::HexArgb);
}

Stat statFromString(const QString &s, bool *ok)
{
    *ok = true;
    if (s == QLatin1String("now") || s.isEmpty()) return Stat::Now;
    if (s == QLatin1String("min")) return Stat::Min;
    if (s == QLatin1String("max")) return Stat::Max;
    if (s == QLatin1String("avg")) return Stat::Avg;
    *ok = false;
    return Stat::Now;
}

QString statToString(Stat s)
{
    switch (s) {
    case Stat::Now: return QStringLiteral("now");
    case Stat::Min: return QStringLiteral("min");
    case Stat::Max: return QStringLiteral("max");
    case Stat::Avg: return QStringLiteral("avg");
    }
    return QStringLiteral("now");
}

// Reads a color member, or keeps the default when absent. Sets *ok false when it is not a color.
bool readColor(const QJsonObject &o, const char *name, QColor &out)
{
    if (!o.contains(QLatin1String(name)))
        return true;
    const QColor c(o.value(QLatin1String(name)).toString());
    if (!c.isValid())
        return false;
    out = c;
    return true;
}

}  // namespace

QSet<QString> Profile::keys() const
{
    QSet<QString> keys;
    for (const Item &item : items) {
        if (item.visible && item.binding.isSet())
            keys.insert(item.binding.key);
    }
    return keys;
}

ItemKind itemKindFromString(const QString &kind, bool *ok)
{
    *ok = true;
    if (kind == QLatin1String("text"))  return ItemKind::Text;
    if (kind == QLatin1String("rect"))  return ItemKind::Rect;
    if (kind == QLatin1String("bar"))   return ItemKind::Bar;
    if (kind == QLatin1String("gauge")) return ItemKind::Gauge;
    if (kind == QLatin1String("graph")) return ItemKind::Graph;
    if (kind == QLatin1String("button")) return ItemKind::Button;
    if (kind == QLatin1String("image")) return ItemKind::Image;
    *ok = false;
    return ItemKind::Text;
}

QString itemKindToString(ItemKind kind)
{
    switch (kind) {
    case ItemKind::Text:  return QStringLiteral("text");
    case ItemKind::Rect:  return QStringLiteral("rect");
    case ItemKind::Bar:   return QStringLiteral("bar");
    case ItemKind::Gauge: return QStringLiteral("gauge");
    case ItemKind::Graph: return QStringLiteral("graph");
    case ItemKind::Button: return QStringLiteral("button");
    case ItemKind::Image: return QStringLiteral("image");
    }
    return QStringLiteral("text");
}

QStringList validateProfile(const Profile &profile)
{
    QStringList errors;
    if (profile.width <= 0 || profile.height <= 0 || profile.width > 16384 || profile.height > 16384)
        errors << QStringLiteral("the canvas must be 1 to 16384 pixels across and down");
    QSet<QString> ids;
    static const QRegularExpression idPattern(QStringLiteral("^[A-Za-z0-9_.-]{1,64}$"));
    for (int i = 0; i < profile.items.size(); ++i) {
        const Item &item = profile.items.at(i);
        const QString where = QStringLiteral("item %1 (%2)").arg(i + 1).arg(item.id.isEmpty() ? QStringLiteral("no id") : item.id);
        if (!idPattern.match(item.id).hasMatch())
            errors << where + QStringLiteral(": the id must be 1 to 64 letters, digits, '.', '_' or '-'");
        else if (ids.contains(item.id))
            errors << where + QStringLiteral(": the id is used twice");
        ids.insert(item.id);
        if (item.rect.width() < 0 || item.rect.height() < 0)
            errors << where + QStringLiteral(": w and h must not be negative");
        if (item.kind == ItemKind::Image) {
            if (item.imageFit != QLatin1String("cover") && item.imageFit != QLatin1String("contain") && item.imageFit != QLatin1String("stretch"))
                errors << where + QStringLiteral(": the picture fit must be cover, contain or stretch");
            if (item.opacity < 0 || item.opacity > 1)
                errors << where + QStringLiteral(": the opacity must be from 0 to 1");
        }
        if (item.kind == ItemKind::Button) {
            const int dot = item.haService.indexOf(QLatin1Char('.'));
            if (item.haEntity.isEmpty() || dot <= 0 || dot == item.haService.size() - 1)
                errors << where + QStringLiteral(": a button needs an entity and a service (domain.service)");
        }
        const bool needsKey = item.kind == ItemKind::Bar || item.kind == ItemKind::Gauge || item.kind == ItemKind::Graph;
        if (needsKey && !item.binding.isSet())
            errors << where + QStringLiteral(": this kind needs a sensor binding");
        if (item.kind != ItemKind::Text && item.kind != ItemKind::Rect && item.kind != ItemKind::Image && item.max <= item.min)
            errors << where + QStringLiteral(": max must be greater than min");
        if (item.fontSize <= 0)
            errors << where + QStringLiteral(": the font size must be positive");
    }
    return errors;
}

bool loadProfile(const QString &path, Profile &profile, QStringList &errors)
{
    // A bundle (.slp) is read from its zip; its pictures are extracted, and relative paths resolve there.
    // A plain profile's relative paths resolve beside the file.
    QByteArray json;
    QString baseDir;
    if (isBundlePath(path)) {
        QString error;
        if (!readBundle(path, json, baseDir, &error)) {
            errors << error;
            return false;
        }
    } else {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            errors << QStringLiteral("cannot open %1").arg(path);
            return false;
        }
        json = file.readAll();
        baseDir = QFileInfo(path).absolutePath();
    }
    QJsonParseError parse;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parse);
    if (doc.isNull() || !doc.isObject()) {
        errors << QStringLiteral("%1 is not a JSON object: %2").arg(path, parse.errorString());
        return false;
    }
    const QJsonObject root = doc.object();
    if (root.value(QLatin1String("format")).toString() != QLatin1String(FormatName)) {
        errors << QStringLiteral("format must be \"%1\"").arg(QLatin1String(FormatName));
        return false;
    }

    Profile p;
    p.name = root.value(QLatin1String("name")).toString(p.name);
    p.width = root.value(QLatin1String("width")).toInt(p.width);
    p.height = root.value(QLatin1String("height")).toInt(p.height);
    if (!readColor(root, "background", p.background)) {
        errors << QStringLiteral("background is not a color");
        return false;
    }
    p.backgroundImage = root.value(QLatin1String("backgroundImage")).toString();
    if (!p.backgroundImage.isEmpty() && QFileInfo(p.backgroundImage).isRelative())
        p.backgroundImage = QDir(baseDir).absoluteFilePath(p.backgroundImage);
    p.backgroundFit = root.value(QLatin1String("backgroundFit")).toString(p.backgroundFit);
    p.backgroundOpacity = qBound(0.0, root.value(QLatin1String("backgroundOpacity")).toDouble(1.0), 1.0);
    p.defaults = defaultsFromJson(root.value(QLatin1String("defaults")).toObject());
    // Read back as integers, and a step is kept within a sensible range.
    const QJsonObject grid = root.value(QLatin1String("grid")).toObject();
    p.grid.step = qBound(1, grid.value(QLatin1String("step")).toInt(1), 1000);
    p.grid.offsetX = grid.value(QLatin1String("offsetX")).toInt(0);
    p.grid.offsetY = grid.value(QLatin1String("offsetY")).toInt(0);
    if (p.backgroundFit != QLatin1String("cover") && p.backgroundFit != QLatin1String("contain")
        && p.backgroundFit != QLatin1String("stretch"))
        errors << QStringLiteral("backgroundFit must be cover, contain or stretch");

    const QJsonArray items = root.value(QLatin1String("items")).toArray();
    for (const QJsonValue &value : items) {
        const QJsonObject o = value.toObject();
        Item item;
        item.id = o.value(QLatin1String("id")).toString();
        item.name = o.value(QLatin1String("name")).toString();
        bool kindOk = false;
        item.kind = itemKindFromString(o.value(QLatin1String("kind")).toString(), &kindOk);
        if (!kindOk) {
            errors << QStringLiteral("item %1: unknown kind").arg(item.id);
            continue;
        }
        item.rect = QRectF(o.value(QLatin1String("x")).toDouble(), o.value(QLatin1String("y")).toDouble(),
                           o.value(QLatin1String("w")).toDouble(), o.value(QLatin1String("h")).toDouble());
        item.visible = o.value(QLatin1String("visible")).toBool(true);
        item.group = o.value(QLatin1String("group")).toString();

        const QJsonObject b = o.value(QLatin1String("binding")).toObject();
        item.binding.key = b.value(QLatin1String("key")).toString();
        bool statOk = false;
        item.binding.stat = statFromString(b.value(QLatin1String("stat")).toString(), &statOk);
        if (!statOk)
            errors << QStringLiteral("item %1: stat must be now, min, max or avg").arg(item.id);

        item.text = o.value(QLatin1String("text")).toString(item.text);
        const QJsonObject font = o.value(QLatin1String("font")).toObject();
        item.fontFamily = font.value(QLatin1String("family")).toString(item.fontFamily);
        item.fontSize = font.value(QLatin1String("size")).toDouble(item.fontSize);
        item.bold = font.value(QLatin1String("bold")).toBool(item.bold);
        item.align = o.value(QLatin1String("align")).toString(item.align);

        item.min = o.value(QLatin1String("min")).toDouble(item.min);
        item.max = o.value(QLatin1String("max")).toDouble(item.max);
        item.decimals = o.value(QLatin1String("decimals")).toInt(item.decimals);
        item.unit = o.value(QLatin1String("unit")).toString();
        item.showUnit = o.value(QLatin1String("showUnit")).toBool(true);
        const QJsonObject shadow = o.value(QLatin1String("shadow")).toObject();
        if (!shadow.isEmpty()) {
            item.shadowOffset = QPointF(shadow.value(QLatin1String("x")).toDouble(), shadow.value(QLatin1String("y")).toDouble());
            if (!readColor(shadow, "color", item.shadowColor))
                errors << QStringLiteral("item %1: the shadow color is not valid").arg(item.id);
        }

        bool colorsOk = readColor(o, "color", item.color) && readColor(o, "fill", item.fill)
                        && readColor(o, "background", item.background);
        if (o.contains(QLatin1String("border")))
            colorsOk = colorsOk && readColor(o, "border", item.border);
        if (!colorsOk)
            errors << QStringLiteral("item %1: a color is not valid").arg(item.id);
        item.borderWidth = o.value(QLatin1String("borderWidth")).toDouble(item.borderWidth);
        item.radius = o.value(QLatin1String("radius")).toDouble(item.radius);
        item.startAngle = o.value(QLatin1String("startAngle")).toDouble(item.startAngle);
        item.sweep = o.value(QLatin1String("sweep")).toDouble(item.sweep);
        item.thickness = o.value(QLatin1String("thickness")).toDouble(item.thickness);
        item.area = o.value(QLatin1String("area")).toBool(item.area);
        item.vertical = o.value(QLatin1String("vertical")).toBool(item.vertical);
        item.haEntity = o.value(QLatin1String("entity")).toString();
        item.haService = o.value(QLatin1String("service")).toString();
        item.confirm = o.value(QLatin1String("confirm")).toBool(false);
        item.image = o.value(QLatin1String("image")).toString();
        if (!item.image.isEmpty() && QFileInfo(item.image).isRelative())
            item.image = QDir(baseDir).absoluteFilePath(item.image);
        item.imageFit = o.value(QLatin1String("imageFit")).toString(item.imageFit);
        item.opacity = qBound(0.0, o.value(QLatin1String("opacity")).toDouble(1.0), 1.0);

        p.items.append(item);
    }

    const QStringList problems = validateProfile(p);
    errors << problems;
    if (!errors.isEmpty())
        return false;
    profile = p;
    return true;
}

QByteArray profileToJson(const Profile &profile)
{
    QJsonObject root;
    root.insert(QStringLiteral("format"), QLatin1String(FormatName));
    root.insert(QStringLiteral("name"), profile.name);
    root.insert(QStringLiteral("width"), profile.width);
    root.insert(QStringLiteral("height"), profile.height);
    root.insert(QStringLiteral("background"), colorText(profile.background));
    if (!profile.defaults.isEmpty())
        root.insert(QStringLiteral("defaults"), defaultsToJson(profile.defaults));
    if (!profile.grid.isDefault()) {
        QJsonObject grid;
        grid.insert(QStringLiteral("step"), profile.grid.step);
        grid.insert(QStringLiteral("offsetX"), profile.grid.offsetX);
        grid.insert(QStringLiteral("offsetY"), profile.grid.offsetY);
        root.insert(QStringLiteral("grid"), grid);
    }
    if (!profile.backgroundImage.isEmpty()) {
        root.insert(QStringLiteral("backgroundImage"), profile.backgroundImage);
        root.insert(QStringLiteral("backgroundFit"), profile.backgroundFit);
        if (profile.backgroundOpacity != 1.0)
            root.insert(QStringLiteral("backgroundOpacity"), profile.backgroundOpacity);
    }

    QJsonArray items;
    for (const Item &item : profile.items) {
        QJsonObject o;
        o.insert(QStringLiteral("id"), item.id);
        if (!item.name.isEmpty())
            o.insert(QStringLiteral("name"), item.name);
        o.insert(QStringLiteral("kind"), itemKindToString(item.kind));
        o.insert(QStringLiteral("x"), item.rect.x());
        o.insert(QStringLiteral("y"), item.rect.y());
        o.insert(QStringLiteral("w"), item.rect.width());
        o.insert(QStringLiteral("h"), item.rect.height());
        if (!item.visible)
            o.insert(QStringLiteral("visible"), false);
        if (!item.group.isEmpty())
            o.insert(QStringLiteral("group"), item.group);
        if (item.binding.isSet()) {
            QJsonObject b;
            b.insert(QStringLiteral("key"), item.binding.key);
            b.insert(QStringLiteral("stat"), statToString(item.binding.stat));
            o.insert(QStringLiteral("binding"), b);
        }
        // Written for every kind, so a property set in the editor is never dropped on save.
        o.insert(QStringLiteral("decimals"), item.decimals);
        o.insert(QStringLiteral("unit"), item.unit);
        if (!item.showUnit)
            o.insert(QStringLiteral("showUnit"), false);
        if (item.shadowColor.isValid()) {
            QJsonObject shadow;
            shadow.insert(QStringLiteral("x"), item.shadowOffset.x());
            shadow.insert(QStringLiteral("y"), item.shadowOffset.y());
            shadow.insert(QStringLiteral("color"), colorText(item.shadowColor));
            o.insert(QStringLiteral("shadow"), shadow);
        }
        switch (item.kind) {
        case ItemKind::Text: {
            o.insert(QStringLiteral("text"), item.text);
            QJsonObject font;
            font.insert(QStringLiteral("family"), item.fontFamily);
            font.insert(QStringLiteral("size"), item.fontSize);
            font.insert(QStringLiteral("bold"), item.bold);
            o.insert(QStringLiteral("font"), font);
            o.insert(QStringLiteral("align"), item.align);
            o.insert(QStringLiteral("color"), colorText(item.color));
            break;
        }
        case ItemKind::Rect:
            o.insert(QStringLiteral("fill"), colorText(item.fill));
            break;
        case ItemKind::Bar:
        case ItemKind::Gauge:
        case ItemKind::Graph:
            o.insert(QStringLiteral("min"), item.min);
            o.insert(QStringLiteral("max"), item.max);
            o.insert(QStringLiteral("fill"), colorText(item.fill));
            o.insert(QStringLiteral("background"), colorText(item.background));
            if (item.kind == ItemKind::Gauge) {
                o.insert(QStringLiteral("startAngle"), item.startAngle);
                o.insert(QStringLiteral("sweep"), item.sweep);
                o.insert(QStringLiteral("thickness"), item.thickness);
            }
            if (item.kind == ItemKind::Graph)
                o.insert(QStringLiteral("area"), item.area);
            if (item.kind == ItemKind::Bar && item.vertical)
                o.insert(QStringLiteral("vertical"), true);
            break;
        case ItemKind::Image:
            o.insert(QStringLiteral("image"), item.image);
            o.insert(QStringLiteral("imageFit"), item.imageFit);
            if (item.opacity != 1.0)
                o.insert(QStringLiteral("opacity"), item.opacity);
            break;
        case ItemKind::Button:
            o.insert(QStringLiteral("text"), item.text);
            o.insert(QStringLiteral("entity"), item.haEntity);
            o.insert(QStringLiteral("service"), item.haService);
            if (item.confirm)
                o.insert(QStringLiteral("confirm"), true);
            {
                QJsonObject font;
                font.insert(QStringLiteral("family"), item.fontFamily);
                font.insert(QStringLiteral("size"), item.fontSize);
                font.insert(QStringLiteral("bold"), item.bold);
                o.insert(QStringLiteral("font"), font);
            }
            o.insert(QStringLiteral("color"), colorText(item.color));
            o.insert(QStringLiteral("fill"), colorText(item.fill));
            o.insert(QStringLiteral("radius"), item.radius);
            break;
        }
        if (item.kind == ItemKind::Rect || item.kind == ItemKind::Bar)
            o.insert(QStringLiteral("radius"), item.radius);
        if (item.border.isValid())
            o.insert(QStringLiteral("border"), colorText(item.border));
        if (item.borderWidth > 0)
            o.insert(QStringLiteral("borderWidth"), item.borderWidth);
        items.append(o);
    }
    root.insert(QStringLiteral("items"), items);
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

bool saveProfile(const QString &path, const Profile &profile, QString &error)
{
    if (isBundlePath(path)) {
        QString why;
        if (!writeBundle(path, profile, &why)) {
            error = why;
            return false;
        }
        return true;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        error = QStringLiteral("cannot write %1").arg(path);
        return false;
    }
    // A picture inside the profile's folder is saved as a relative path, so the folder can be moved as a whole.
    Profile out = profile;
    const QDir dir(QFileInfo(path).absoluteDir());
    // A picture is kept relative when it is inside the folder: the background and each image item's.
    auto relativeTo = [&dir](QString &picture) {
        if (picture.isEmpty())
            return;
        const QString relative = dir.relativeFilePath(picture);
        if (!relative.startsWith(QLatin1String("../")) && QFileInfo(relative).isRelative())
            picture = relative;
    };
    relativeTo(out.backgroundImage);
    for (Item &item : out.items) {
        if (item.kind == ItemKind::Image)
            relativeTo(item.image);
    }
    file.write(profileToJson(out));
    return true;
}
