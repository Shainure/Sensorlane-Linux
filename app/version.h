// SPDX-License-Identifier: GPL-3.0-or-later
// The version of this program. The build number is added at run time from the file beside the
// program (see buildLabel()), so every link shows a new number.
#pragma once

#include <QString>

#define SENSORLANE_VERSION "0.2"

// "v0.2 · build 7", or "v0.2" when no build number was written.
QString buildLabel();
