// SPDX-License-Identifier: GPL-3.0-or-later
// The editor's rules: hit-testing, handles and resizing, and new item ids.
#include "profile_edit.h"
#include "align.h"
#include "layers.h"
#include "profile.h"

#include <initializer_list>
#include <utility>

#include <QTest>

class EditTests : public QObject
{
    Q_OBJECT

private slots:
    void topmostItemIsHit();
    void fitTextWidthFollowsTheText();
    void layerMovesKeepGroupsTogether();
    void gridSnapsMovesAndResizes();
    void gridArrowKeysAlignThenStep();
    void hiddenItemsAreNotHit();
    void handlesAndMove();
    void resizeKeepsTheOppositeEdge();
    void resizeStopsAtMinimumSize();
    void uniqueIds();
    void alignAndDistribute();
    void fitToValueFollowsTheShownText();
};

void EditTests::topmostItemIsHit()
{
    Profile p;
    Item back;
    back.id = QStringLiteral("back");
    back.rect = QRectF(0, 0, 100, 100);
    Item front;
    front.id = QStringLiteral("front");
    front.rect = QRectF(50, 50, 100, 100);
    p.items = {back, front};
    QCOMPARE(itemAt(p, QPointF(60, 60)), 1);  // both contain it: the later (front) one wins
    QCOMPARE(itemAt(p, QPointF(10, 10)), 0);
    QCOMPARE(itemAt(p, QPointF(500, 500)), -1);
}

void EditTests::hiddenItemsAreNotHit()
{
    Profile p;
    Item a;
    a.rect = QRectF(0, 0, 10, 10);
    a.visible = false;
    p.items = {a};
    QCOMPARE(itemAt(p, QPointF(5, 5)), -1);
}

void EditTests::handlesAndMove()
{
    const QRectF r(100, 100, 200, 100);
    QCOMPARE(handleAt(r, QPointF(100, 100), 5), Handle::TopLeft);
    QCOMPARE(handleAt(r, QPointF(300, 200), 5), Handle::BottomRight);
    QCOMPARE(handleAt(r, QPointF(200, 150), 5), Handle::Move);
    QCOMPARE(handleAt(r, QPointF(50, 50), 5), Handle::None);
    QCOMPARE(resizedRect(r, Handle::Move, QPointF(10, -5), 2), QRectF(110, 95, 200, 100));
}

void EditTests::resizeKeepsTheOppositeEdge()
{
    const QRectF r(100, 100, 200, 100);
    // Dragging the right edge changes only the width.
    QCOMPARE(resizedRect(r, Handle::Right, QPointF(30, 999), 2), QRectF(100, 100, 230, 100));
    // Dragging the top-left corner moves the top-left, and the bottom-right stays.
    QCOMPARE(resizedRect(r, Handle::TopLeft, QPointF(-20, -10), 2), QRectF(80, 90, 220, 110));
}

void EditTests::resizeStopsAtMinimumSize()
{
    const QRectF r(100, 100, 200, 100);
    const QRectF shrunk = resizedRect(r, Handle::BottomRight, QPointF(-500, -500), 10);
    QCOMPARE(shrunk.width(), 10.0);
    QCOMPARE(shrunk.height(), 10.0);
    QCOMPARE(shrunk.topLeft(), r.topLeft());
    // Dragging the left edge past the right one stops at the minimum, on the right edge's side.
    const QRectF left = resizedRect(r, Handle::Left, QPointF(500, 0), 10);
    QCOMPARE(left.right(), r.right());
    QCOMPARE(left.width(), 10.0);
}

void EditTests::fitToValueFollowsTheShownText()
{
    Item item;
    item.fontFamily = QStringLiteral("Noto Sans");
    item.fontSize = 20;
    const double two = fitValueWidth(item, QStringLiteral("2%"));
    const double hundred = fitValueWidth(item, QStringLiteral("100%"));
    QVERIFY(two < hundred);                    // a short value gets a narrower box
    QVERIFY(two < fitTextWidth(item, QStringLiteral("%")));  // and is narrower than the three-digit fit
    QVERIFY(fitValueWidth(item, QString()) < two);
}

void EditTests::alignAndDistribute()
{
    const QRectF target(100, 50, 200, 80);  // the reference: centre (200, 90)
    const QRectF r(0, 0, 40, 30);           // sizes are kept by every alignment
    QCOMPARE(alignRect(r, AlignEdge::Left, target), QRectF(100, 0, 40, 30));
    QCOMPARE(alignRect(r, AlignEdge::Right, target), QRectF(260, 0, 40, 30));
    QCOMPARE(alignRect(r, AlignEdge::HCenter, target), QRectF(180, 0, 40, 30));
    QCOMPARE(alignRect(r, AlignEdge::Top, target), QRectF(0, 50, 40, 30));
    QCOMPARE(alignRect(r, AlignEdge::Bottom, target), QRectF(0, 100, 40, 30));
    QCOMPARE(alignRect(r, AlignEdge::VCenter, target), QRectF(0, 75, 40, 30));
    // An odd width centred on an even one rounds to whole pixels.
    QCOMPARE(alignRect(QRectF(0, 0, 41, 31), AlignEdge::HCenter, target).left(), 180.0);

    // Distribute: the outer two stay, the middle one moves so both gaps are equal.
    const QList<QPair<QString, QRectF>> row = {
        {QStringLiteral("a"), QRectF(0, 0, 20, 10)},
        {QStringLiteral("b"), QRectF(30, 0, 40, 10)},   // gaps: 10 before, 60 after (uneven)
        {QStringLiteral("c"), QRectF(140, 0, 20, 10)},
    };
    const QHash<QString, QRectF> even = distributeRects(row, true);
    QCOMPARE(even.value(QStringLiteral("a")).left(), 0.0);
    QCOMPARE(even.value(QStringLiteral("c")).left(), 140.0);
    // Total width 80 of 160: 80 spread over two gaps is 40 each: b starts at 20 + 40 = 60.
    QCOMPARE(even.value(QStringLiteral("b")).left(), 60.0);
    QCOMPARE(even.value(QStringLiteral("b")).width(), 40.0);
    // Fewer than three items are left alone.
    QCOMPARE(distributeRects({row[0], row[1]}, true).value(QStringLiteral("b")).left(), 30.0);
}

void EditTests::uniqueIds()
{
    Profile p;
    Item a;
    a.id = QStringLiteral("text");
    p.items = {a};
    QCOMPARE(uniqueItemId(p, QStringLiteral("text")), QStringLiteral("text-2"));
    QCOMPARE(uniqueItemId(p, QStringLiteral("bar")), QStringLiteral("bar"));
    Item b;
    b.id = QStringLiteral("text-2");
    p.items.append(b);
    QCOMPARE(uniqueItemId(p, QStringLiteral("text")), QStringLiteral("text-3"));
}

int runEditTests(int argc, char **argv)
{
    EditTests tc;
    return QTest::qExec(&tc, argc, argv);
}

void EditTests::fitTextWidthFollowsTheText()
{
    Item shortText = newItem(ItemKind::Text, QString(), QPointF(0, 0));
    shortText.text = QStringLiteral("{value}{unit}");
    shortText.fontSize = 24;
    Item longText = shortText;
    longText.text = QStringLiteral("Average CPU temperature {value}{unit}");
    const double narrow = fitTextWidth(shortText, QStringLiteral("\u00b0C"));
    const double wide = fitTextWidth(longText, QStringLiteral("\u00b0C"));
    QVERIFY(narrow > 0);
    QVERIFY(wide > narrow * 2);
    // A bigger font needs more room for the same text.
    Item big = shortText;
    big.fontSize = 48;
    QVERIFY(fitTextWidth(big, QStringLiteral("\u00b0C")) > narrow);
}

// Items as ids and groups, for the stacking tests: "a" is at the back, the list shows the last first.
static Profile stacked(std::initializer_list<std::pair<const char *, const char *>> items)
{
    Profile p;
    for (const auto &[id, group] : items) {
        Item it;
        it.id = QString::fromLatin1(id);
        it.group = QString::fromLatin1(group);
        p.items.append(it);
    }
    return p;
}

static QStringList order(const Profile &p)  // front to back, as the list shows
{
    QStringList ids;
    for (int i = p.items.size() - 1; i >= 0; --i)
        ids << p.items.at(i).id;
    return ids;
}

void EditTests::layerMovesKeepGroupsTogether()
{
    // Front to back: d (group G), c (G), b, a.
    Profile p = stacked({{"a", ""}, {"b", ""}, {"c", "G"}, {"d", "G"}});
    QCOMPARE(order(p), QStringList({"d", "c", "b", "a"}));

    // An item goes above another: it is placed there, and it leaves its group.
    Profile q = p;
    QVERIFY(moveLayer(q, QStringLiteral("d"), false, QStringLiteral("a"), false, DropPos::Above));
    QCOMPARE(order(q), QStringList({"c", "b", "d", "a"}));
    QCOMPARE(q.items.first().id, QStringLiteral("a"));  // the back item is stored first

    // An item dropped on a group joins it, at the end of the group.
    Profile r = p;
    QVERIFY(moveLayer(r, QStringLiteral("a"), false, QStringLiteral("G"), true, DropPos::On));
    QCOMPARE(r.items.last().group, QStringLiteral("G"));
    QCOMPARE(order(r), QStringList({"d", "c", "a", "b"}));  // joins at the end of the group

    // A whole group moves as a block, above an item.
    Profile s = p;
    QVERIFY(moveLayer(s, QStringLiteral("G"), true, QStringLiteral("a"), false, DropPos::Below));
    QCOMPARE(order(s), QStringList({"b", "a", "d", "c"}));

    // A group cannot be put inside a group, and nothing changes.
    Profile t = p;
    QVERIFY(!moveLayer(t, QStringLiteral("G"), true, QStringLiteral("G"), true, DropPos::On));
    QCOMPARE(order(t), QStringList({"d", "c", "b", "a"}));

    // Dropped on empty space: the end of the list.
    Profile u = p;
    QVERIFY(moveLayer(u, QStringLiteral("d"), false, QString(), false, DropPos::End));
    QCOMPARE(order(u).last(), QStringLiteral("d"));
    QCOMPARE(u.items.first().group, QString());
}

void EditTests::gridSnapsMovesAndResizes()
{
    Grid g;
    g.step = 10;
    // A move places the top-left on the nearest line and keeps the size.
    QRectF moved = snapRect(QRectF(23, 38, 40, 20), Handle::Move, g, 2);
    QCOMPARE(moved, QRectF(20, 40, 40, 20));
    // An edge resize snaps only the dragged edge; the opposite edge stays where it is.
    QRectF right = snapRect(QRectF(20, 40, 33, 20), Handle::Right, g, 2);
    QCOMPARE(right.left(), 20.0);
    QCOMPARE(right.right(), 50.0);  // the edge was at 53: nearest line is 50
    QCOMPARE(right.top(), 40.0);
    // The minimum size holds even when the snapped edge would cross the other one.
    QRectF tiny = snapRect(QRectF(20, 40, 30, 20), Handle::Left, g, 12);
    QVERIFY(tiny.width() >= 12);
    // Step 1 is no grid at all.
    Grid none;
    QCOMPARE(snapRect(QRectF(23.0, 38.0, 40, 20), Handle::Move, none, 2), QRectF(23, 38, 40, 20));
}

void EditTests::gridArrowKeysAlignThenStep()
{
    Grid g;
    g.step = 10;
    g.offsetX = 3;
    g.offsetY = 4;
    // Off the grid, the first press in a direction goes to the next line in that direction.
    QCOMPARE(gridStepped(QRectF(20, 30, 40, 20), 1, 0, 1, g).left(), 23.0);     // lines at 3, 13, 23 ...
    QCOMPARE(gridStepped(QRectF(20, 30, 40, 20), -1, 0, 1, g).left(), 13.0);    // back to the line below
    // On the grid, a press moves one line; Shift (ten lines) moves ten.
    QCOMPARE(gridStepped(QRectF(23, 34, 40, 20), 1, 0, 1, g).left(), 33.0);
    QCOMPARE(gridStepped(QRectF(23, 34, 40, 20), 1, 0, 10, g).left(), 123.0);
    // Vertical uses its own offset, and the size never changes.
    QRectF down = gridStepped(QRectF(23, 34, 40, 20), 0, 1, 1, g);
    QCOMPARE(down.top(), 44.0);
    QCOMPARE(down.size(), QSizeF(40, 20));
    // Step 1: plain pixels.
    Grid none;
    QCOMPARE(gridStepped(QRectF(5, 5, 10, 10), -1, 0, 10, none).left(), -5.0);
}

#include "tst_edit.moc"
