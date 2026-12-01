// SPDX-License-Identifier: GPL-3.0-or-later
// The icons of the align toolbar, drawn in the palette's text color, so they read in any theme and need no icon theme.
#pragma once

#include <QIcon>

enum class AlignIcon {
    Left, HCenter, Right, Top, VCenter, Bottom,
    DistributeH, DistributeV,
    RefSelection, RefKey, RefCanvas,
    SameWidth, SameHeight, SameSize,
};

QIcon alignIcon(AlignIcon icon);
