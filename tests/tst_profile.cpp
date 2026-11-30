// SPDX-License-Identifier: GPL-3.0-or-later
// Profile JSON: a round trip keeps everything, and the validator says what is wrong.
#include "defaults.h"
#include "profile.h"

#include <QDir>
#include <QFileInfo>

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

#define QCOMPARE_(a, b, what) \
    do { if (!((a) == (b))) lost << (what); } while (false)

class ProfileTests : public QObject
{
    Q_OBJECT

private slots:
    void everyPropertySurvivesSaveAndLoad();
    void bundleKeepsItsPicture();
    void defaultsUseProfileThenComputerThenBuiltIn();
    void applyDefaultsChangesOnlyWhatDiffers();
    void roundTripKeepsItems();
    void validatorFindsProblems();
    void rejectsWrongFormat();
    void rejectsBadColor();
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
    p.backgroundOpacity = 0.4;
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
    QCOMPARE(back.backgroundOpacity, 0.4);
    // The picture opacity is kept even with no picture chosen yet.
    Profile noPicture;
    noPicture.backgroundOpacity = 0.3;
    const QString noPictureFile = dir.path() + QStringLiteral("/no-picture.json");
    QString noPictureError;
    QVERIFY(saveProfile(noPictureFile, noPicture, noPictureError));
    Profile noPictureBack;
    QVERIFY2(loadProfile(noPictureFile, noPictureBack, errors), qPrintable(errors.join(QLatin1String("; "))));
    QCOMPARE(noPictureBack.backgroundOpacity, 0.3);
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

void ProfileTests::rejectsBadColor()
{
    QTemporaryDir dir;
    const QString path = dir.path() + QStringLiteral("/color.json");
    writeText(path, QStringLiteral("{\"format\": \"sensorlane.profile/1\", \"items\": ["
                                   "{\"id\": \"r\", \"kind\": \"rect\", \"x\": 0, \"y\": 0, \"w\": 5, \"h\": 5, \"fill\": \"nope\"}]}"));
    Profile p;
    QStringList errors;
    QVERIFY(!loadProfile(path, p, errors));
    QVERIFY(errors.join(QLatin1Char(' ')).contains(QStringLiteral("color")));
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

// Each kind's properties, set away from their defaults, must come back unchanged after save and load.
// A property missing here would be lost on save: the editor would show it, then it would vanish.
void ProfileTests::everyPropertySurvivesSaveAndLoad()
{
    Profile p;
    const ItemKind kinds[] = {ItemKind::Text, ItemKind::Rect, ItemKind::Bar, ItemKind::Gauge, ItemKind::Graph, ItemKind::Button, ItemKind::Image};
    for (ItemKind kind : kinds) {
        Item it;
        it.id = QStringLiteral("item-%1").arg(itemKindToString(kind));
        it.name = QStringLiteral("Name");
        it.group = QStringLiteral("Printer");
        it.kind = kind;
        it.rect = QRectF(11, 22, 333, 44);
        it.visible = false;
        it.binding.key = QStringLiteral("cpu/total");
        it.binding.stat = Stat::Avg;
        it.text = QStringLiteral("{value} x");
        it.fontFamily = QStringLiteral("Noto Sans");
        it.fontSize = 17;
        it.bold = true;
        it.align = QStringLiteral("center");
        it.min = 5;
        it.max = 250;
        it.decimals = 3;
        it.unit = QStringLiteral("\u00b0");
        it.showUnit = false;
        it.color = QColor(1, 2, 3, 200);
        it.fill = QColor(4, 5, 6, 201);
        it.background = QColor(7, 8, 9, 202);
        it.border = QColor(10, 11, 12, 203);
        it.borderWidth = 2;
        it.radius = 5;
        it.startAngle = 100;
        it.sweep = 200;
        it.thickness = 9;
        it.vertical = true;
        it.area = true;
        it.haEntity = QStringLiteral("light.kitchen");
        it.haService = QStringLiteral("light.toggle");
        it.confirm = true;
        it.image = QStringLiteral("/pictures/badge.png");
        it.imageFit = QStringLiteral("stretch");
        it.opacity = 0.25;
        it.shadowOffset = QPointF(3, 4);
        it.shadowColor = QColor(13, 14, 15, 204);
        p.items.append(it);
    }
    const QString path = QDir(QTemporaryDir().path()).filePath(QStringLiteral("roundtrip.json"));
    QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
    QString error;
    QVERIFY(saveProfile(path, p, error));
    Profile back;
    QStringList errors;
    QVERIFY(loadProfile(path, back, errors));
    QCOMPARE(back.items.size(), p.items.size());
    QStringList lost;
    for (int i = 0; i < p.items.size(); ++i) {
        const Item &a = p.items.at(i);
        const Item &b = back.items.at(i);
        const QString where = itemKindToString(a.kind);
        // What each kind draws and the editor sets for it. A property outside this list is not used by that kind.
        QCOMPARE_(a.id, b.id, where + " id");
        QCOMPARE_(a.name, b.name, where + " name");
        QCOMPARE_(a.rect, b.rect, where + " rect");
        QCOMPARE_(a.visible, b.visible, where + " visible");
        QCOMPARE_(a.group, b.group, where + " group");
        QCOMPARE_(a.binding.key, b.binding.key, where + " binding key");
        QCOMPARE_(static_cast<int>(a.binding.stat), static_cast<int>(b.binding.stat), where + " stat");
        QCOMPARE_(a.shadowOffset, b.shadowOffset, where + " shadow offset");
        QCOMPARE_(a.shadowColor, b.shadowColor, where + " shadow color");
        switch (a.kind) {
        case ItemKind::Text:
            QCOMPARE_(a.text, b.text, where + " text");
            QCOMPARE_(a.fontFamily, b.fontFamily, where + " font family");
            QCOMPARE_(a.fontSize, b.fontSize, where + " font size");
            QCOMPARE_(a.bold, b.bold, where + " bold");
            QCOMPARE_(a.align, b.align, where + " align");
            QCOMPARE_(a.color, b.color, where + " color");
            QCOMPARE_(a.decimals, b.decimals, where + " decimals");
            QCOMPARE_(a.unit, b.unit, where + " unit");
            QCOMPARE_(a.showUnit, b.showUnit, where + " show unit");
            break;
        case ItemKind::Rect:
            QCOMPARE_(a.fill, b.fill, where + " fill");
            QCOMPARE_(a.border, b.border, where + " border");
            QCOMPARE_(a.borderWidth, b.borderWidth, where + " border width");
            QCOMPARE_(a.radius, b.radius, where + " radius");
            break;
        case ItemKind::Bar:
            QCOMPARE_(a.min, b.min, where + " min");
            QCOMPARE_(a.max, b.max, where + " max");
            QCOMPARE_(a.decimals, b.decimals, where + " decimals");
            QCOMPARE_(a.unit, b.unit, where + " unit");
            QCOMPARE_(a.showUnit, b.showUnit, where + " show unit");
            QCOMPARE_(a.fill, b.fill, where + " fill");
            QCOMPARE_(a.background, b.background, where + " background");
            QCOMPARE_(a.border, b.border, where + " border");
            QCOMPARE_(a.borderWidth, b.borderWidth, where + " border width");
            QCOMPARE_(a.vertical, b.vertical, where + " vertical");
            break;
        case ItemKind::Gauge:
            QCOMPARE_(a.min, b.min, where + " min");
            QCOMPARE_(a.max, b.max, where + " max");
            QCOMPARE_(a.decimals, b.decimals, where + " decimals");
            QCOMPARE_(a.unit, b.unit, where + " unit");
            QCOMPARE_(a.showUnit, b.showUnit, where + " show unit");
            QCOMPARE_(a.fill, b.fill, where + " fill");
            QCOMPARE_(a.background, b.background, where + " background");
            QCOMPARE_(a.startAngle, b.startAngle, where + " start angle");
            QCOMPARE_(a.sweep, b.sweep, where + " sweep");
            QCOMPARE_(a.thickness, b.thickness, where + " thickness");
            break;
        case ItemKind::Graph:
            QCOMPARE_(a.min, b.min, where + " min");
            QCOMPARE_(a.max, b.max, where + " max");
            QCOMPARE_(a.decimals, b.decimals, where + " decimals");
            QCOMPARE_(a.unit, b.unit, where + " unit");
            QCOMPARE_(a.showUnit, b.showUnit, where + " show unit");
            QCOMPARE_(a.fill, b.fill, where + " fill");
            QCOMPARE_(a.background, b.background, where + " background");
            QCOMPARE_(a.area, b.area, where + " area");
            break;
        case ItemKind::Button:
            QCOMPARE_(a.text, b.text, where + " label");
            QCOMPARE_(a.fontFamily, b.fontFamily, where + " font family");
            QCOMPARE_(a.fontSize, b.fontSize, where + " font size");
            QCOMPARE_(a.bold, b.bold, where + " bold");
            QCOMPARE_(a.fill, b.fill, where + " fill");
            QCOMPARE_(a.border, b.border, where + " border");
            QCOMPARE_(a.borderWidth, b.borderWidth, where + " border width");
            QCOMPARE_(a.radius, b.radius, where + " radius");
            QCOMPARE_(a.haEntity, b.haEntity, where + " entity");
            QCOMPARE_(a.haService, b.haService, where + " service");
            QCOMPARE_(a.confirm, b.confirm, where + " confirm");
            break;
        case ItemKind::Image:
            QCOMPARE_(a.image, b.image, where + " picture");
            QCOMPARE_(a.imageFit, b.imageFit, where + " picture fit");
            QCOMPARE_(a.opacity, b.opacity, where + " opacity");
            break;
        }
    }
    QVERIFY2(lost.isEmpty(), qPrintable("lost on save: " + lost.join(QLatin1String(", "))));
}

// A bundle (.slp) holds the profile and its picture: it loads from anywhere, and the picture comes back unchanged.
void ProfileTests::bundleKeepsItsPicture()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QByteArray bytes = QByteArray("\x89PNG fake picture bytes \x00\x01\x02", 32);
    const QString picture = dir.path() + QStringLiteral("/Panel M.png");
    QFile source(picture);
    QVERIFY(source.open(QIODevice::WriteOnly));
    source.write(bytes);
    source.close();

    Profile p;
    p.name = QStringLiteral("Bundled");
    p.backgroundImage = picture;
    const QString bundle = dir.path() + QStringLiteral("/panel.slp");
    QString error;
    QVERIFY2(saveProfile(bundle, p, error), qPrintable(error));

    // The picture is inside the zip under assets/; the profile refers to it relatively.
    Profile back;
    QStringList errors;
    QVERIFY2(loadProfile(bundle, back, errors), qPrintable(errors.join(QLatin1String("; "))));
    QCOMPARE(back.name, QStringLiteral("Bundled"));
    QVERIFY(back.backgroundImage.endsWith(QLatin1String("/assets/Panel M.png")));
    QFile extracted(back.backgroundImage);
    QVERIFY2(extracted.open(QIODevice::ReadOnly), qPrintable(back.backgroundImage));
    QCOMPARE(extracted.readAll(), bytes);

    // An image item's picture is kept too. A different file with the same name gets its own copy.
    QDir().mkpath(dir.path() + QStringLiteral("/other"));
    const QByteArray otherBytes = QByteArray("second picture", 14);
    const QString otherPicture = dir.path() + QStringLiteral("/other/Panel M.png");
    QFile other(otherPicture);
    QVERIFY(other.open(QIODevice::WriteOnly));
    other.write(otherBytes);
    other.close();
    Profile withItem = p;
    Item badge;
    badge.id = QStringLiteral("badge");
    badge.kind = ItemKind::Image;
    badge.rect = QRectF(0, 0, 50, 50);
    badge.image = otherPicture;
    withItem.items.append(badge);
    const QString bundleWithItem = dir.path() + QStringLiteral("/with-item.slp");
    QVERIFY2(saveProfile(bundleWithItem, withItem, error), qPrintable(error));
    Profile backWithItem;
    QVERIFY2(loadProfile(bundleWithItem, backWithItem, errors), qPrintable(errors.join(QLatin1String("; "))));
    QVERIFY(backWithItem.items.first().image.endsWith(QLatin1String("/assets/Panel M-2.png")));
    QFile badgeFile(backWithItem.items.first().image);
    QVERIFY2(badgeFile.open(QIODevice::ReadOnly), qPrintable(backWithItem.items.first().image));
    QCOMPARE(badgeFile.readAll(), otherBytes);
    QVERIFY(backWithItem.backgroundImage.endsWith(QLatin1String("/assets/Panel M.png")));

    // A bundle with no picture also loads.
    Profile plain;
    plain.name = QStringLiteral("No picture");
    QVERIFY(saveProfile(dir.path() + QStringLiteral("/plain.slp"), plain, error));
    Profile again;
    QVERIFY(loadProfile(dir.path() + QStringLiteral("/plain.slp"), again, errors));
    QCOMPARE(again.name, QStringLiteral("No picture"));
    QVERIFY(again.backgroundImage.isEmpty());
}

// Each property on its own: the profile's value wins, then the computer's, then the built-in one.
void ProfileTests::defaultsUseProfileThenComputerThenBuiltIn()
{
    Defaults profile;
    profile.values.insert(defaultKey(ItemKind::Text, "decimals"), 2);       // the profile sets decimals
    Defaults computer;
    computer.values.insert(defaultKey(ItemKind::Text, "decimals"), 1);      // the computer too: the profile wins
    computer.values.insert(defaultKey(ItemKind::Text, "shadowX"), 5.0);    // the computer sets an offset only
    const Defaults e = effectiveDefaults(profile, computer);
    QCOMPARE(e.values.value(defaultKey(ItemKind::Text, "decimals")).toInt(), 2);
    QCOMPARE(e.values.value(defaultKey(ItemKind::Text, "shadowX")).toDouble(), 5.0);
    QCOMPARE(e.values.value(defaultKey(ItemKind::Text, "shadowY")).toDouble(), builtinDefaults().values.value(defaultKey(ItemKind::Text, "shadowY")).toDouble());
    QCOMPARE(e.values.value(defaultKey(ItemKind::Text, "shadow")).toBool(), true);  // neither sets it: built in

    // Saved and read back: the profile keeps its own values, and nothing else.
    Profile p;
    p.defaults = profile;
    const QString path = QTemporaryDir().path() + QStringLiteral("/defaults.json");
    QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(profileToJson(p));
    f.close();
    Profile back;
    QStringList errors;
    QVERIFY2(loadProfile(path, back, errors), qPrintable(errors.join(QLatin1String("; "))));
    QCOMPARE(back.defaults.values.value(defaultKey(ItemKind::Text, "decimals")).toInt(), 2);
    QVERIFY(!back.defaults.values.contains(defaultKey(ItemKind::Text, "shadowX")));
    QVERIFY(Defaults().isEmpty());
}

// Apply to current panel writes only what a profile or this computer sets; the second time there is nothing left.
void ProfileTests::applyDefaultsChangesOnlyWhatDiffers()
{
    Profile p;
    Item text;
    text.id = QStringLiteral("t");
    text.kind = ItemKind::Text;
    text.binding.key = QStringLiteral("cpu/total");
    p.items.append(text);
    QCOMPARE(applyDefaultsToItems(p, Defaults(), Defaults()), 0);   // nothing set: nothing touched

    Defaults profile;
    profile.values.insert(defaultKey(ItemKind::Text, "shadowX"), 4.0);
    QCOMPARE(applyDefaultsToItems(p, profile, Defaults()), 1);
    QCOMPARE(p.items.first().shadowOffset.x(), 4.0);
    QCOMPARE(applyDefaultsToItems(p, profile, Defaults()), 0);
}

#include "tst_profile.moc"
