// SPDX-License-Identifier: GPL-3.0-or-later
#include "layers.h"

#include <QHash>

#include <utility>

QList<LayerBlock> layerBlocks(const Profile &profile)
{
    QList<LayerBlock> blocks;
    QHash<QString, int> groupBlock;
    // The items are stored back to front; the list shows them front to back.
    for (int i = profile.items.size() - 1; i >= 0; --i) {
        const Item &item = profile.items.at(i);
        if (item.group.isEmpty()) {
            blocks.append(LayerBlock{QString(), {item.id}});
            continue;
        }
        auto it = groupBlock.find(item.group);
        if (it == groupBlock.end()) {
            groupBlock.insert(item.group, blocks.size());
            blocks.append(LayerBlock{item.group, {item.id}});
        } else {
            blocks[it.value()].ids.append(item.id);
        }
    }
    return blocks;
}

namespace {

int blockOfId(const QList<LayerBlock> &blocks, const QString &id)
{
    for (int b = 0; b < blocks.size(); ++b)
        if (blocks.at(b).ids.contains(id))
            return b;
    return -1;
}

int blockOfGroup(const QList<LayerBlock> &blocks, const QString &group)
{
    for (int b = 0; b < blocks.size(); ++b)
        if (!group.isEmpty() && blocks.at(b).group == group)
            return b;
    return -1;
}

}  // namespace

bool moveLayer(Profile &profile, const QString &key, bool isGroup, const QString &target, bool targetIsGroup, DropPos pos)
{
    QList<LayerBlock> blocks = layerBlocks(profile);

    // Take the moving part out of the list.
    LayerBlock moving;
    if (isGroup) {
        const int b = blockOfGroup(blocks, key);
        if (b < 0)
            return false;
        moving = blocks.takeAt(b);
    } else {
        const int b = blockOfId(blocks, key);
        if (b < 0)
            return false;
        moving.ids = {key};
        blocks[b].ids.removeAll(key);
        if (blocks[b].ids.isEmpty())
            blocks.removeAt(b);
    }

    if (pos == DropPos::End) {
        blocks.append(moving);
    } else if (targetIsGroup) {
        const int t = blockOfGroup(blocks, target);
        if (t < 0)
            return false;
        if (pos == DropPos::On) {
            if (isGroup)
                return false;  // a group is not put inside a group
            blocks[t].ids.append(moving.ids);  // joins the group
        } else {
            if (!isGroup)
                moving.group.clear();  // above or below a group row: a plain item, beside the group
            blocks.insert(pos == DropPos::Above ? t : t + 1, moving);
        }
    } else {
        const int t = blockOfId(blocks, target);
        if (t < 0)
            return false;
        const bool after = pos != DropPos::Above;
        if (!isGroup && !blocks[t].group.isEmpty()) {
            // Dropped next to an item of a group: the item joins that group, at that place.
            int at = blocks[t].ids.indexOf(target) + (after ? 1 : 0);
            for (const QString &id : std::as_const(moving.ids))
                blocks[t].ids.insert(at++, id);
        } else {
            if (!isGroup)
                moving.group.clear();
            blocks.insert(after ? t + 1 : t, moving);
        }
    }

    // Back to the profile: front to back in the blocks, stored back to front, each item with its block's group.
    QHash<QString, Item> byId;
    for (const Item &item : profile.items)
        byId.insert(item.id, item);
    QList<Item> stored;
    for (int b = blocks.size() - 1; b >= 0; --b) {
        for (int k = blocks[b].ids.size() - 1; k >= 0; --k) {
            Item item = byId.value(blocks[b].ids.at(k));
            item.group = blocks[b].group;
            stored.append(item);
        }
    }
    if (stored.size() != profile.items.size())
        return false;  // an id was lost: refuse rather than damage the profile
    profile.items = stored;
    return true;
}
