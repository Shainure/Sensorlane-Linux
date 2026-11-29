// SPDX-License-Identifier: GPL-3.0-or-later
// Home Assistant: the states answer, the service-call body, the config file, and buttons in profiles.
#include "homeassistant.h"
#include "profile.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

class HaTests : public QObject
{
    Q_OBJECT

private slots:
    void socketEventsUpdateStates();
    void parsesStates();
    void serviceBodyHasTheEntity();
    void buttonRoundTrips();
    void buttonNeedsEntityAndService();
};

void HaTests::socketEventsUpdateStates()
{
    QHash<QString, HaEntity> entities;
    // Full state: added.
    const QJsonObject added = QJsonDocument::fromJson(R"({"a":{"light.kitchen":{"s":"off","a":{"friendly_name":"Kitchen"}}}})").object();
    QCOMPARE(applyHaEvent(entities, added), QStringList{QStringLiteral("light.kitchen")});
    QCOMPARE(entities.value(QStringLiteral("light.kitchen")).state, QStringLiteral("off"));
    QCOMPARE(entities.value(QStringLiteral("light.kitchen")).name, QStringLiteral("Kitchen"));
    // Difference: the state changes, the name stays.
    const QJsonObject diff = QJsonDocument::fromJson(R"({"c":{"light.kitchen":{"+":{"s":"on"}}}})").object();
    applyHaEvent(entities, diff);
    QCOMPARE(entities.value(QStringLiteral("light.kitchen")).state, QStringLiteral("on"));
    QCOMPARE(entities.value(QStringLiteral("light.kitchen")).name, QStringLiteral("Kitchen"));
    // Removed.
    applyHaEvent(entities, QJsonDocument::fromJson(R"({"r":["light.kitchen"]})").object());
    QVERIFY(!entities.contains(QStringLiteral("light.kitchen")));
}

void HaTests::parsesStates()
{
    const QByteArray json = R"([
        {"entity_id":"light.kitchen","state":"on","attributes":{"friendly_name":"Kitchen light"}},
        {"entity_id":"sensor.temp","state":"21.5","attributes":{"unit_of_measurement":"°C"}},
        {"state":"no id"}
    ])";
    QString error;
    const QList<HaEntity> entities = parseHaStates(json, &error);
    QVERIFY(error.isEmpty());
    QCOMPARE(entities.size(), 2);  // the entry without an id is skipped
    QCOMPARE(entities.at(0).name, QStringLiteral("Kitchen light"));
    QCOMPARE(entities.at(0).state, QStringLiteral("on"));
    QCOMPARE(entities.at(1).name, QStringLiteral("sensor.temp"));  // no friendly name: the id
    QCOMPARE(entities.at(1).unit, QStringLiteral("°C"));
}

void HaTests::serviceBodyHasTheEntity()
{
    const QJsonObject body = QJsonDocument::fromJson(haServiceBody(QStringLiteral("light.kitchen"))).object();
    QCOMPARE(body.value(QLatin1String("entity_id")).toString(), QStringLiteral("light.kitchen"));
    QCOMPARE(QJsonDocument::fromJson(haServiceBody(QString())).object().isEmpty(), true);
}

void HaTests::buttonRoundTrips()
{
    QTemporaryDir dir;
    Profile p;
    Item b;
    b.id = QStringLiteral("kitchen");
    b.kind = ItemKind::Button;
    b.rect = QRectF(10, 10, 160, 48);
    b.text = QStringLiteral("Kitchen");
    b.haEntity = QStringLiteral("light.kitchen");
    b.haService = QStringLiteral("light.toggle");
    b.confirm = true;
    p.items.append(b);
    const QString path = dir.path() + QStringLiteral("/button.json");
    QString error;
    QVERIFY2(saveProfile(path, p, error), qPrintable(error));
    Profile back;
    QStringList errors;
    QVERIFY2(loadProfile(path, back, errors), qPrintable(errors.join(QLatin1String("; "))));
    const Item &got = back.items.first();
    QCOMPARE(got.kind, ItemKind::Button);
    QCOMPARE(got.haEntity, QStringLiteral("light.kitchen"));
    QCOMPARE(got.haService, QStringLiteral("light.toggle"));
    QCOMPARE(got.confirm, true);
    QCOMPARE(got.text, QStringLiteral("Kitchen"));
}

void HaTests::buttonNeedsEntityAndService()
{
    Profile p;
    Item b;
    b.id = QStringLiteral("bad");
    b.kind = ItemKind::Button;
    b.rect = QRectF(0, 0, 10, 10);
    b.haService = QStringLiteral("toggle");  // no domain
    p.items.append(b);
    const QStringList errors = validateProfile(p);
    QVERIFY(errors.join(QLatin1Char(' ')).contains(QStringLiteral("entity and a service")));
}

int runHaTests(int argc, char **argv)
{
    HaTests tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "tst_ha.moc"
