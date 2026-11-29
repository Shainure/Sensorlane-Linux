// SPDX-License-Identifier: GPL-3.0-or-later
// The renderer draws a profile from the hub's values. Checked on fixtures: a bar's fill is at
// the right place and colour, and a value that is missing draws "--".
#include "renderer.h"
#include "sources.h"

#include <QTemporaryDir>
#include <QTest>
#include <QFile>

namespace {

// A hub whose only sensor is a fixed hwmon temperature of 50 °C (under a temporary sysfs).
struct FixedHub
{
    QTemporaryDir dir;
    SensorHub hub;

    FixedHub() : hub(makeRoots())
    {
        const QString chip = dir.path() + QStringLiteral("/sys/class/hwmon/hwmon0");
        QDir().mkpath(chip);
        write(chip + QStringLiteral("/name"), QStringLiteral("fixed"));
        write(chip + QStringLiteral("/temp1_input"), QStringLiteral("50000"));
        hub.discover();
        hub.setWanted({QStringLiteral("hwmon/fixed@hwmon0/temp1")});
        hub.poll(0);
    }

    static void write(const QString &path, const QString &text)
    {
        QFile f(path);
        f.open(QIODevice::WriteOnly);
        f.write(text.toUtf8());
    }

private:
    Sysfs makeRoots()
    {
        return Sysfs(dir.path() + QStringLiteral("/sys"), dir.path() + QStringLiteral("/proc"));
    }
};

}  // namespace

class RendererTests : public QObject
{
    Q_OBJECT

private slots:
    void barFillsItsShareOfTheRange();
    void missingValueDrawsDashes();
    void formatsTheBoundNumber();
    void stretchedPictureFillsTheCanvas();
};

void RendererTests::barFillsItsShareOfTheRange()
{
    FixedHub fixed;
    Profile p;
    p.width = 100;
    p.height = 10;
    p.background = QColor(Qt::black);
    Item bar;
    bar.id = QStringLiteral("bar");
    bar.kind = ItemKind::Bar;
    bar.rect = QRectF(0, 0, 100, 10);
    bar.binding = Binding{QStringLiteral("hwmon/fixed@hwmon0/temp1"), Stat::Now};
    bar.min = 0;
    bar.max = 100;                  // 50 is halfway
    bar.fill = QColor(Qt::green);
    bar.background = QColor(Qt::blue);
    p.items.append(bar);

    const QImage image = renderProfile(p, fixed.hub);
    QCOMPARE(image.width(), 100);
    // Left of the halfway point is the fill; right of it is the track.
    QCOMPARE(QColor(image.pixel(10, 5)).green() > 200, true);
    QCOMPARE(QColor(image.pixel(90, 5)).blue() > 200, true);
}

void RendererTests::missingValueDrawsDashes()
{
    FixedHub fixed;
    Item text;
    text.kind = ItemKind::Text;
    text.text = QStringLiteral("T {value}{unit}");
    text.unit = QStringLiteral("%");
    text.binding = Binding{QStringLiteral("cpu/total"), Stat::Now};  // not on this hub
    QCOMPARE(formatValue(text, fixed.hub), QStringLiteral("T --%"));
}

void RendererTests::formatsTheBoundNumber()
{
    FixedHub fixed;
    Item text;
    text.kind = ItemKind::Text;
    text.text = QStringLiteral("{value}{unit}");
    text.unit = QStringLiteral("°C");
    text.decimals = 1;
    text.binding = Binding{QStringLiteral("hwmon/fixed@hwmon0/temp1"), Stat::Now};
    QCOMPARE(formatValue(text, fixed.hub), QStringLiteral("50.0°C"));
    text.decimals = 0;
    QCOMPARE(formatValue(text, fixed.hub), QStringLiteral("50°C"));
}

void RendererTests::stretchedPictureFillsTheCanvas()
{
    QTemporaryDir dir;
    QImage picture(4, 4, QImage::Format_RGB32);
    picture.fill(QColor(Qt::red));
    const QString path = dir.path() + QStringLiteral("/red.png");
    QVERIFY(picture.save(path));

    FixedHub fixed;
    Profile p;
    p.width = 20;
    p.height = 10;
    p.background = QColor(Qt::black);
    p.backgroundImage = path;
    p.backgroundFit = QStringLiteral("stretch");
    const QImage image = renderProfile(p, fixed.hub);
    QCOMPARE(QColor(image.pixel(0, 0)).red(), 255);
    QCOMPARE(QColor(image.pixel(19, 9)).red(), 255);
}

int runRendererTests(int argc, char **argv)
{
    RendererTests tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "tst_renderer.moc"
