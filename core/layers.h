// SPDX-License-Identifier: GPL-3.0-or-later
// The stacking order of a profile, shown as blocks: an ungrouped item is a block of one; a group is a
// block of its items, which stay together. Moving a block or an item in the list is a move of blocks.
#pragma once

#include "profile.h"

#include <QList>
#include <QStringList>

struct LayerBlock
{
    QString group;      // empty: an ungrouped item
    QStringList ids;    // the items, front to back
};

// The blocks, front to back. A group's items are gathered into the block of its front-most item.
QList<LayerBlock> layerBlocks(const Profile &profile);

// Where a dragged layer goes, relative to the target: above or below it, onto a group (joins it), or
// at the end of the list.
enum class DropPos { Above, Below, On, End };

// Moves an item (or, when isGroup, the whole group named `key`) to the place given by the target (an item
// id, or a group name when targetIsGroup). Returns false when nothing changes. The profile's items are
// rearranged and their `group` set to match the block they end in.
bool moveLayer(Profile &profile, const QString &key, bool isGroup, const QString &target, bool targetIsGroup, DropPos pos);
