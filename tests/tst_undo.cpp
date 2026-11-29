// SPDX-License-Identifier: GPL-3.0-or-later
// The editor's document: every change is one undo step, drags are one step, and typing or
// nudging merges into one step.
#include "editor_document.h"

#include <QTest>
#include <QUndoStack>

namespace {

Profile withItems(int n)
{
    Profile p;
    for (int i = 0; i < n; ++i) {
        Item item;
        item.id = QStringLiteral("item%1").arg(i);
        item.rect = QRectF(i * 10, 0, 10, 10);
        p.items.append(item);
    }
    return p;
}

}  // namespace

class UndoTests : public QObject
{
    Q_OBJECT

private slots:
    void applyUndoRedo();
    void dragIsOneStep();
    void unchangedDragIsNoStep();
    void mergedChangesAreOneStep();
    void cleanStateFollowsSave();
};

void UndoTests::applyUndoRedo()
{
    Document doc(withItems(1));
    Profile next = doc.profile();
    next.items.append(next.items.first());
    doc.apply(next, QStringLiteral("Add"));
    QCOMPARE(doc.profile().items.size(), 2);
    doc.undoStack()->undo();
    QCOMPARE(doc.profile().items.size(), 1);
    doc.undoStack()->redo();
    QCOMPARE(doc.profile().items.size(), 2);
}

void UndoTests::dragIsOneStep()
{
    Document doc(withItems(1));
    doc.beginEdit();
    for (int step = 1; step <= 5; ++step) {
        Profile p = doc.profile();
        p.items[0].rect.translate(step, 0);
        doc.preview(p);
    }
    doc.endEdit(QStringLiteral("Move"));
    QCOMPARE(doc.undoStack()->count(), 1);
    QCOMPARE(doc.profile().items.first().rect.x(), 15.0);
    doc.undoStack()->undo();
    QCOMPARE(doc.profile().items.first().rect.x(), 0.0);
}

void UndoTests::unchangedDragIsNoStep()
{
    Document doc(withItems(1));
    doc.beginEdit();
    doc.endEdit(QStringLiteral("Move"));
    QCOMPARE(doc.undoStack()->count(), 0);
}

void UndoTests::mergedChangesAreOneStep()
{
    Document doc(withItems(1));
    for (int i = 1; i <= 3; ++i) {
        Profile p = doc.profile();
        p.items[0].rect.translate(1, 0);
        doc.apply(p, QStringLiteral("Nudge"), QStringLiteral("nudge"));
    }
    QCOMPARE(doc.undoStack()->count(), 1);
    QCOMPARE(doc.profile().items.first().rect.x(), 3.0);
    doc.undoStack()->undo();
    QCOMPARE(doc.profile().items.first().rect.x(), 0.0);
    doc.undoStack()->redo();
    QCOMPARE(doc.profile().items.first().rect.x(), 3.0);
}

void UndoTests::cleanStateFollowsSave()
{
    Document doc(withItems(1));
    QVERIFY(!doc.isDirty());
    Profile p = doc.profile();
    p.items[0].visible = false;
    doc.apply(p, QStringLiteral("Hide"));
    QVERIFY(doc.isDirty());
    doc.markSaved();
    QVERIFY(!doc.isDirty());
    doc.undoStack()->undo();
    QVERIFY(doc.isDirty());
}

int runUndoTests(int argc, char **argv)
{
    UndoTests tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "tst_undo.moc"
