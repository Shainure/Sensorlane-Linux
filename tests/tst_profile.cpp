// SPDX-License-Identifier: GPL-3.0-or-later
// Profile JSON: a round trip keeps everything, and the validator says what is wrong.
#include "profile.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

namespace {

void writeText(const QString &path, const QString &text)
{
    QFile f(path);
    f.open(QIODevice::WriteOnly);
    f.write(text.toUtf8());
}

}  // namespace

class ProfileTests : public QObject
{
    Q_OBJECT

private slots:
    void roundTripKeepsItems();
    void validatorFindsProblems();
    void rejectsWrongFormat();
    void rejectsBadColour();
    void keysAreOnlyVisibleItems();
};

void ProfileTests::roundTripKeepsItems()
{
    QTemporaryDir dir;
    Profile p;
    p.name = QStringLiteral("Round trip");
    p.width = 320;
    p.height = 120;
    p.background = QColor(QStringLiteral("#102030"));
    p.backgroundImage = QStringLiteral("/tmp/picture.png");
    p.backgroundFit = QStringLiteral("contain");
    Item bar;
    bar.id = QStringLiteral("cpu_bar");
    bar.kind = ItemKind::Bar;
    bar.rect = QRectF(10, 20, 200, 16);
    bar.binding = Binding{QStringLiteral("cpu/total"), Stat::Avg};
    bar.min = 0;
    bar.max = 100;
    bar.unit = QStringLiteral("%");
    bar.fill = QColor(QStringLiteral("#40c080"));
    bar.border = QColor(QStringLiteral("#ffffff"));
    bar.borderWidth = 1;
    p.items.append(bar);
    Item text;
    text.id = QStringLiteral("label");
    text.kind = ItemKind::Text;
    text.rect = QRectF(10, 60, 300, 40);
    text.text = QStringLiteral("CPU {value}{unit}");
    text.fontSize = 28;
    text.bold = true;
    text.align = QStringLiteral("center");
    text.binding = Binding{QStringLiteral("cpu/total"), Stat::Now};
    text.visible = false;
    p.items.append(text);

    const QString path = dir.path() + QStringLiteral("/p.json");
    QString error;
    QVERIFY2(saveProfile(path, p, error), qPrintable(error));

    Profile back;
    QStringList errors;
    QVERIFY2(loadProfile(path, back, errors), qPrintable(errors.join(QLatin1String("; "))));
    QCOMPARE(back.name, p.name);
    QCOMPARE(back.width, 320);
    QCOMPARE(back.backgroundImage, QStringLiteral("/tmp/picture.png"));
    QCOMPARE(back.backgroundFit, QStringLiteral("contain"));
    QCOMPARE(back.background, p.background);
    QCOMPARE(back.items.size(), 2);
    const Item &b = back.items.at(0);
    QCOMPARE(b.kind, ItemKind::Bar);
    QCOMPARE(b.binding.key, QStringLiteral("cpu/total"));
    QCOMPARE(b.binding.stat, Stat::Avg);
    QCOMPARE(b.fill, p.items.at(0).fill);
    QCOMPARE(b.border, p.items.at(0).border);
    QCOMPARE(back.items.at(1).visible, false);
    QCOMPARE(back.items.at(1).text, QStringLiteral("CPU {value}{unit}"));
    QCOMPARE(back.items.at(1).align, QStringLiteral("center"));
}

void ProfileTests::validatorFindsProblems()
{
    Profile p;
    Item a;
    a.id = QStringLiteral("dup");
    a.kind = ItemKind::Rect;
    a.rect = QRectF(0, 0, 10, 10);
    Item b = a;
    Item bar;
    bar.id = QStringLiteral("bar one");  // a space is not allowed
    bar.kind = ItemKind::Bar;
    bar.rect = QRectF(0, 0, 10, 10);     // no binding, and max == min below
    bar.min = 5;
    bar.max = 5;
    p.items = {a, b, bar};
    const QStringList errors = validateProfile(p);
    QVERIFY(errors.size() >= 4);
    QVERIFY(errors.join(QLatin1Char('\n')).contains(QStringLiteral("used twice")));
    QVERIFY(errors.join(QLatin1Char('\n')).contains(QStringLiteral("letters, digits")));
    QVERIFY(errors.join(QLatin1Char('\n')).contains(QStringLiteral("needs a sensor binding")));
    QVERIFY(errors.join(QLatin1Char('\n')).contains(QStringLiteral("max must be greater")));
}

void ProfileTests::rejectsWrongFormat()
{
    QTemporaryDir dir;
    const QString path = dir.path() + QStringLiteral("/bad.json");
    writeText(path, QStringLiteral("{\"format\": \"infopanel.document/1\", \"items\": []}"));
    Profile p;
    QStringList errors;
    QVERIFY(!loadProfile(path, p, errors));
    QVERIFY(errors.join(QLatin1Char(' ')).contains(QStringLiteral("sensorlane.profile/1")));
}

void ProfileTests::rejectsBadColour()
{
    QTemporaryDir dir;
    const QString path = dir.path() + QStringLiteral("/colour.json");
    writeText(path, QStringLiteral("{\"format\": \"sensorlane.profile/1\", \"items\": ["
                                   "{\"id\": \"r\", \"kind\": \"rect\", \"x\": 0, \"y\": 0, \"w\": 5, \"h\": 5, \"fill\": \"nope\"}]}"));
    Profile p;
    QStringList errors;
    QVERIFY(!loadProfile(path, p, errors));
    QVERIFY(errors.join(QLatin1Char(' ')).contains(QStringLiteral("colour")));
}

void ProfileTests::keysAreOnlyVisibleItems()
{
    Profile p;
    Item shown;
    shown.id = QStringLiteral("a");
    shown.kind = ItemKind::Text;
    shown.binding = Binding{QStringLiteral("uptime/seconds"), Stat::Now};
    Item hidden = shown;
    hidden.id = QStringLiteral("b");
    hidden.visible = false;
    hidden.binding.key = QStringLiteral("cpu/total");
    p.items = {shown, hidden};
    QCOMPARE(p.keys(), QSet<QString>{QStringLiteral("uptime/seconds")});
}

int runProfileTests(int argc, char **argv)
{
    ProfileTests tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "tst_profile.moc"
