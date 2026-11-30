// SPDX-License-Identifier: GPL-3.0-or-later
// A profile is one canvas of items. Items are drawn in order (first at the back). Numeric
// items bind to a sensor key and a statistic. Stored as JSON, format "sensorlane.profile/1".
#pragma once

#include "sensor.h"

#include <QByteArray>
#include <QColor>
#include <QMap>
#include <QVariant>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QSet>
#include <QString>
#include <QStringList>

enum class ItemKind { Text, Rect, Bar, Gauge, Graph, Button, Image };

struct Binding
{
    QString key;
    Stat stat = Stat::Now;
    bool isSet() const { return !key.isEmpty(); }
};

struct Item
{
    QString id;      // unique in the profile, [A-Za-z0-9_-]
    QString name;    // for people
    QString group;   // the group this item is listed under in the editor (empty: none). Display only.
    ItemKind kind = ItemKind::Text;
    QRectF rect;
    bool visible = true;
    Binding binding;

    // Text: a template. {value} is the bound number (or text), {unit} the unit.
    QString text = QStringLiteral("{value}{unit}");
    QString fontFamily = QStringLiteral("Inter");
    double fontSize = 24;
    bool bold = false;
    QString align = QStringLiteral("left");  // left, center, right

    // Bar, gauge, graph: the range the value maps onto. Sensor items: the decimals shown, and the unit:
    // `unit` overrides the sensor's own unit (empty means the sensor's); `showUnit` off hides it.
    double min = 0;
    double max = 100;
    int decimals = 0;
    QString unit;
    bool showUnit = true;

    // Colors. fill: the bar, the gauge's value arc, the graph's line. background: the bar's
    // track and the gauge's track. border: the outline of rect and bar.
    QColor color = QColor(Qt::white);
    QColor fill = QColor(Qt::green);
    QColor background = QColor(60, 60, 60);
    QColor border;  // invalid means no border
    double borderWidth = 0;
    double radius = 0;

    // Gauge: the arc starts at startAngle (degrees, 0 at 3 o'clock, counter-clockwise) and
    // runs sweep degrees clockwise. thickness is the arc width.
    double startAngle = 225;
    double sweep = 270;
    double thickness = 10;

    // Text: a shadow drawn under the text, offset by shadowOffset (pixels). An invalid shadowColor means no shadow.
    QPointF shadowOffset;
    QColor shadowColor;

    // Bar: fills from the bottom up when set (a bar taller than it is wide is drawn this way).
    bool vertical = false;

    // Graph: fills the area under the line.
    bool area = false;

    // Button: a quick action. Pressing it calls a Home Assistant service on an entity (domain.service),
    // after asking first when `confirm` is set. Its text is the button's label.
    QString haEntity;
    QString haService;
    bool confirm = false;

    // Image: a decorative picture (no sensor). Its fit is cover, contain or stretch, as for the
    // background; opacity runs from 0 (invisible) to 1 (solid).
    QString image;
    QString imageFit = QStringLiteral("contain");
    double opacity = 1.0;
};

// Defaults: a value per property of an item kind, keyed "<kind>.<property>" (for example "text.fontSize").
// See defaults.h for the rules.
struct Defaults
{
    QMap<QString, QVariant> values;
    bool isEmpty() const { return values.isEmpty(); }
};

// The editor's grid: a guide for moving items, saved with the profile. It never moves an item by itself.
// Lines fall at offset + k * step. A step of 1 means no grid.
struct Grid
{
    int step = 1;
    int offsetX = 0;
    int offsetY = 0;
    bool isDefault() const { return step == 1 && offsetX == 0 && offsetY == 0; }
};

struct Profile
{
    QString name = QStringLiteral("Untitled");
    int width = 800;
    int height = 480;
    QColor background = QColor(Qt::black);
    // A picture drawn over the background and under the items. Its fit: cover (fills the canvas,
    // cropped), contain (whole picture, background around it) or stretch (fills, distorted).
    QString backgroundImage;
    QString backgroundFit = QStringLiteral("cover");
    double backgroundOpacity = 1.0;  // 0 (invisible) to 1 (solid), the picture only
    QList<Item> items;
    Defaults defaults;  // this profile's own defaults (see defaults.h); the computer's fill in the rest
    Grid grid;          // the editor's guide grid (see Grid)

    // Every key the visible items read.
    QSet<QString> keys() const;
};

ItemKind itemKindFromString(const QString &kind, bool *ok);
QString itemKindToString(ItemKind kind);

// The problems that stop a profile from drawing as written (empty when it's fine).
QStringList validateProfile(const Profile &profile);

// The JSON text of a profile (what saveProfile writes).
QByteArray profileToJson(const Profile &profile);

// Reads and writes the JSON file. Load returns false with the reasons in `errors`.
bool loadProfile(const QString &path, Profile &profile, QStringList &errors);
bool saveProfile(const QString &path, const Profile &profile, QString &error);
