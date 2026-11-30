// SPDX-License-Identifier: GPL-3.0-or-later
// The editor's rules: hit-testing, handles and resizing, and new item ids.
#include "profile_edit.h"

#include <QTest>

class EditTests : public QObject
{
    Q_OBJECT

private slots:
    void topmostItemIsHit();
    void fitTextWidthFollowsTheText();
    void hiddenItemsAreNotHit();
    void handlesAndMove();
    void resizeKeepsTheOppositeEdge();
    void resizeStopsAtMinimumSize();
    void uniqueIds();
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

#include "tst_edit.moc"
