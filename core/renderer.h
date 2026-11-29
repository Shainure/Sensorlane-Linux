// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "profile.h"
#include "sensorhub.h"

#include <QImage>

// Draws the profile at its canvas size, from the hub's current readings. A value that
// isn't there draws as "--" (text) or as an empty track (bar, gauge, graph).
QImage renderProfile(const Profile &profile, const SensorHub &hub);

// The text an item's template gives for a value. Exposed for tests.
QString formatValue(const Item &item, const SensorHub &hub);
