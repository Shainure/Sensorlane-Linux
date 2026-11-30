// SPDX-License-Identifier: GPL-3.0-or-later
// Defaults per item kind and property. Two tiers: a profile's own value wins for a property; when the
// profile does not set it, this computer's value is used; when neither sets it, the built-in value.
// Every property is independent of the others.
#pragma once

#include "profile.h"

#include <QJsonObject>

enum class DefaultType { Bool, Number, Integer, Text, Color, Choice };

// The kind a default key belongs to: "text", "rect", "bar", "gauge", "graph", "button".
QString defaultKindName(ItemKind kind);
QString defaultKey(ItemKind kind, const QString &property);

// The properties that have defaults for a kind, in the order the Defaults tab shows them.
QStringList defaultPropertiesOf(ItemKind kind);
DefaultType defaultTypeOf(const QString &property);
// The choices of a Choice property (alignment: left, center, right).
QStringList defaultChoicesOf(const QString &property);

// The value a property has on an item, and the value written to it.
QVariant itemPropertyValue(const Item &item, const QString &property);
void setItemPropertyValue(Item &item, const QString &property, const QVariant &value);

// The built-in values, for every property of every kind.
Defaults builtinDefaults();

// The values in use: the profile's where it sets them, else the computer's, else built in.
Defaults effectiveDefaults(const Defaults &profile, const Defaults &computer);

// Sets a new item's properties from the defaults in use.
void applyDefaultsToNewItem(Item &item, const Defaults &effective);

// Writes the values the profile or this computer sets (not the built-in ones) to every item of the kind.
// Returns how many values changed.
int applyDefaultsToItems(Profile &profile, const Defaults &profileDefaults, const Defaults &computerDefaults);

// JSON: a flat object of key -> value. Colors are stored as #rrggbb or #aarrggbb.
QJsonObject defaultsToJson(const Defaults &defaults);
Defaults defaultsFromJson(const QJsonObject &object);

// The computer's defaults, saved in ~/.config/sensorlane/defaults.json.
Defaults loadComputerDefaults();
bool saveComputerDefaults(const Defaults &defaults, QString *error = nullptr);
