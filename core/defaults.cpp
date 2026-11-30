// SPDX-License-Identifier: GPL-3.0-or-later
#include "defaults.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <functional>
#include <QJsonDocument>
#include <QStandardPaths>

namespace {

struct Property
{
    DefaultType type;
    std::function<QVariant(const Item &)> get;
    std::function<void(Item &, const QVariant &)> set;
    QStringList choices;
};

const QHash<QString, Property> &properties()
{
    static const QHash<QString, Property> table = [] {
        QHash<QString, Property> t;
        auto color = [&t](const QString &name, std::function<QColor &(Item &)> field) {
            t.insert(name, {DefaultType::Color,
                            [field](const Item &i) { return QVariant::fromValue(field(const_cast<Item &>(i))); },
                            [field](Item &i, const QVariant &v) { field(i) = v.value<QColor>(); }, {}});
        };
        auto number = [&t](const QString &name, std::function<double &(Item &)> field) {
            t.insert(name, {DefaultType::Number, [field](const Item &i) { return QVariant(field(const_cast<Item &>(i))); },
                            [field](Item &i, const QVariant &v) { field(i) = v.toDouble(); }, {}});
        };
        auto integer = [&t](const QString &name, std::function<int &(Item &)> field) {
            t.insert(name, {DefaultType::Integer, [field](const Item &i) { return QVariant(field(const_cast<Item &>(i))); },
                            [field](Item &i, const QVariant &v) { field(i) = v.toInt(); }, {}});
        };
        auto flag = [&t](const QString &name, std::function<bool &(Item &)> field) {
            t.insert(name, {DefaultType::Bool, [field](const Item &i) { return QVariant(field(const_cast<Item &>(i))); },
                            [field](Item &i, const QVariant &v) { field(i) = v.toBool(); }, {}});
        };
        color("fill", [](Item &i) -> QColor & { return i.fill; });
        color("background", [](Item &i) -> QColor & { return i.background; });
        color("color", [](Item &i) -> QColor & { return i.color; });
        number("fontSize", [](Item &i) -> double & { return i.fontSize; });
        number("min", [](Item &i) -> double & { return i.min; });
        number("max", [](Item &i) -> double & { return i.max; });
        number("borderWidth", [](Item &i) -> double & { return i.borderWidth; });
        number("radius", [](Item &i) -> double & { return i.radius; });
        number("startAngle", [](Item &i) -> double & { return i.startAngle; });
        number("sweep", [](Item &i) -> double & { return i.sweep; });
        number("thickness", [](Item &i) -> double & { return i.thickness; });
        number("shadowX", [](Item &i) -> double & { return i.shadowOffset.rx(); });
        number("shadowY", [](Item &i) -> double & { return i.shadowOffset.ry(); });
        integer("decimals", [](Item &i) -> int & { return i.decimals; });
        flag("bold", [](Item &i) -> bool & { return i.bold; });
        flag("showUnit", [](Item &i) -> bool & { return i.showUnit; });
        flag("area", [](Item &i) -> bool & { return i.area; });
        flag("vertical", [](Item &i) -> bool & { return i.vertical; });
        flag("confirm", [](Item &i) -> bool & { return i.confirm; });
        t.insert("fontFamily", {DefaultType::Text, [](const Item &i) { return QVariant(i.fontFamily); },
                                [](Item &i, const QVariant &v) { i.fontFamily = v.toString(); }, {}});
        t.insert("align", {DefaultType::Choice, [](const Item &i) { return QVariant(i.align); },
                           [](Item &i, const QVariant &v) { i.align = v.toString(); },
                           {QStringLiteral("left"), QStringLiteral("center"), QStringLiteral("right")}});
        // A switch for a color that may be invalid: "on" means the color is set.
        t.insert("shadow", {DefaultType::Bool, [](const Item &i) { return QVariant(i.shadowColor.isValid()); },
                            [](Item &i, const QVariant &v) {
                                if (!v.toBool())
                                    i.shadowColor = QColor();
                                else if (!i.shadowColor.isValid())
                                    i.shadowColor = QColor(0, 0, 0, 170);
                            }, {}});
        // A border is drawn only with a color and a width: switching it on gives it both, if they are missing.
        t.insert("borderOn", {DefaultType::Bool, [](const Item &i) { return QVariant(i.border.isValid()); },
                              [](Item &i, const QVariant &v) {
                                  if (!v.toBool()) {
                                      i.border = QColor();
                                      return;
                                  }
                                  if (!i.border.isValid())
                                      i.border = QColor(255, 255, 255);
                                  if (i.borderWidth <= 0)
                                      i.borderWidth = 1;
                              }, {}});
        color("shadowColor", [](Item &i) -> QColor & { return i.shadowColor; });
        color("border", [](Item &i) -> QColor & { return i.border; });
        return t;
    }();
    return table;
}

QStringList propertiesOfKind(ItemKind kind)
{
    switch (kind) {
    case ItemKind::Text:
        return {"fontFamily", "fontSize", "bold", "align", "color", "decimals", "showUnit", "shadow", "shadowX", "shadowY", "shadowColor"};
    case ItemKind::Rect:
        return {"fill", "borderOn", "border", "borderWidth", "radius"};
    case ItemKind::Bar:
        return {"min", "max", "fill", "background", "borderOn", "border", "borderWidth", "radius", "vertical"};
    case ItemKind::Gauge:
        return {"min", "max", "fill", "background", "startAngle", "sweep", "thickness"};
    case ItemKind::Graph:
        return {"min", "max", "fill", "area"};
    case ItemKind::Button:
        return {"fontFamily", "fontSize", "bold", "color", "fill", "borderOn", "border", "borderWidth", "radius", "confirm"};
    case ItemKind::Image:
        return {};  // a picture has no defaults: its fit and opacity are set per item
    }
    return {};
}

}  // namespace

QString defaultKindName(ItemKind kind)
{
    return itemKindToString(kind);
}

QString defaultKey(ItemKind kind, const QString &property)
{
    return defaultKindName(kind) + QLatin1Char('.') + property;
}

QStringList defaultPropertiesOf(ItemKind kind)
{
    return propertiesOfKind(kind);
}

DefaultType defaultTypeOf(const QString &property)
{
    return properties().value(property).type;
}

QStringList defaultChoicesOf(const QString &property)
{
    return properties().value(property).choices;
}

QVariant itemPropertyValue(const Item &item, const QString &property)
{
    const Property p = properties().value(property);
    return p.get ? p.get(item) : QVariant();
}

void setItemPropertyValue(Item &item, const QString &property, const QVariant &value)
{
    const Property p = properties().value(property);
    if (p.set)
        p.set(item, value);
}

Defaults builtinDefaults()
{
    // The values a fresh item of each kind has, with the few the app sets on purpose.
    Defaults d;
    for (ItemKind kind : {ItemKind::Text, ItemKind::Rect, ItemKind::Bar, ItemKind::Gauge, ItemKind::Graph, ItemKind::Button}) {
        Item fresh;
        fresh.kind = kind;
        fresh.shadowColor = QColor(0, 0, 0, 170);  // a text shadow is on by default: see the "shadow" value below
        fresh.shadowOffset = QPointF(2, 2);
        fresh.decimals = 0;
        for (const QString &property : propertiesOfKind(kind))
            d.values.insert(defaultKey(kind, property), itemPropertyValue(fresh, property));
    }
    d.values.insert(defaultKey(ItemKind::Text, "shadow"), true);
    d.values.insert(defaultKey(ItemKind::Button, "borderOn"), false);
    d.values.insert(defaultKey(ItemKind::Rect, "borderOn"), false);
    d.values.insert(defaultKey(ItemKind::Bar, "borderOn"), false);

    // The look of a new item: a calm palette (dark surfaces, a soft blue accent), not the raw colors of a fresh item.
    const QColor accent(0x4f, 0xa3, 0xff);
    const QColor track(0x2a, 0x2d, 0x34);
    const QColor edge(0x8a, 0x8f, 0x98);
    d.values.insert(defaultKey(ItemKind::Text, "color"), QColor(0xe6, 0xe6, 0xea));
    d.values.insert(defaultKey(ItemKind::Text, "shadowColor"), QColor(0, 0, 0, 150));
    for (ItemKind kind : {ItemKind::Bar, ItemKind::Gauge, ItemKind::Graph}) {
        d.values.insert(defaultKey(kind, "fill"), accent);
        d.values.insert(defaultKey(kind, "background"), track);
    }
    d.values.insert(defaultKey(ItemKind::Rect, "fill"), QColor(0x30, 0x30, 0x38));
    d.values.insert(defaultKey(ItemKind::Button, "fill"), QColor(0x3a, 0x3f, 0x4b));
    for (ItemKind kind : {ItemKind::Rect, ItemKind::Bar, ItemKind::Button}) {
        d.values.insert(defaultKey(kind, "border"), edge);  // the border color, when one is switched on
        d.values.insert(defaultKey(kind, "borderWidth"), 1.0);
    }
    d.values.insert(defaultKey(ItemKind::Button, "color"), QColor(0xe6, 0xe6, 0xea));
    return d;
}

Defaults effectiveDefaults(const Defaults &profile, const Defaults &computer)
{
    const Defaults built = builtinDefaults();
    Defaults e;
    for (auto it = built.values.cbegin(); it != built.values.cend(); ++it) {
        if (profile.values.contains(it.key()))
            e.values.insert(it.key(), profile.values.value(it.key()));
        else if (computer.values.contains(it.key()))
            e.values.insert(it.key(), computer.values.value(it.key()));
        else
            e.values.insert(it.key(), it.value());
    }
    return e;
}

void applyDefaultsToNewItem(Item &item, const Defaults &effective)
{
    for (const QString &property : propertiesOfKind(item.kind)) {
        const QString key = defaultKey(item.kind, property);
        if (effective.values.contains(key))
            setItemPropertyValue(item, property, effective.values.value(key));
    }
}

int applyDefaultsToItems(Profile &profile, const Defaults &profileDefaults, const Defaults &computerDefaults)
{
    // Only the values someone set: the built-in ones would reset properties the user never touched.
    int changed = 0;
    for (Item &item : profile.items) {
        for (const QString &property : propertiesOfKind(item.kind)) {
            const QString key = defaultKey(item.kind, property);
            QVariant value;
            if (profileDefaults.values.contains(key))
                value = profileDefaults.values.value(key);
            else if (computerDefaults.values.contains(key))
                value = computerDefaults.values.value(key);
            else
                continue;
            if (itemPropertyValue(item, property) != value) {
                setItemPropertyValue(item, property, value);
                ++changed;
            }
        }
    }
    return changed;
}

namespace {
QJsonValue toJson(const QString &property, const QVariant &value)
{
    if (defaultTypeOf(property) == DefaultType::Color) {
        const QColor c = value.value<QColor>();
        return QJsonValue(c.alpha() == 255 ? c.name(QColor::HexRgb) : c.name(QColor::HexArgb));
    }
    return QJsonValue::fromVariant(value);
}

QVariant fromJson(const QString &property, const QJsonValue &value)
{
    switch (defaultTypeOf(property)) {
    case DefaultType::Color: return QVariant::fromValue(QColor(value.toString()));
    case DefaultType::Bool: return value.toBool();
    case DefaultType::Number: return value.toDouble();
    case DefaultType::Integer: return value.toInt();
    case DefaultType::Text:
    case DefaultType::Choice: return value.toString();
    }
    return {};
}

QString propertyOf(const QString &key)
{
    return key.section(QLatin1Char('.'), 1);
}
}  // namespace

QJsonObject defaultsToJson(const Defaults &defaults)
{
    QJsonObject o;
    for (auto it = defaults.values.cbegin(); it != defaults.values.cend(); ++it)
        o.insert(it.key(), toJson(propertyOf(it.key()), it.value()));
    return o;
}

Defaults defaultsFromJson(const QJsonObject &object)
{
    Defaults d;
    for (auto it = object.constBegin(); it != object.constEnd(); ++it) {
        if (!properties().contains(propertyOf(it.key())))
            continue;  // a key this version does not know is kept out of use, not an error
        d.values.insert(it.key(), fromJson(propertyOf(it.key()), it.value()));
    }
    return d;
}

namespace {
QString defaultsFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/sensorlane/defaults.json");
}
}  // namespace

Defaults loadComputerDefaults()
{
    QFile file(defaultsFile());
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return defaultsFromJson(QJsonDocument::fromJson(file.readAll()).object());
}

bool saveComputerDefaults(const Defaults &defaults, QString *error)
{
    QDir().mkpath(QFileInfo(defaultsFile()).absolutePath());
    QFile file(defaultsFile());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = QStringLiteral("cannot write %1").arg(defaultsFile());
        return false;
    }
    file.write(QJsonDocument(defaultsToJson(defaults)).toJson(QJsonDocument::Indented));
    return true;
}
