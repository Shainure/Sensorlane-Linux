// SPDX-License-Identifier: GPL-3.0-or-later
// Home Assistant: the connection (read from a file the user writes), the entity states, and the
// service calls that quick-action buttons make. Plain HTTP with a bearer token; the token is never
// put on a command line.
#pragma once

#include "sensor.h"

#include <QHash>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QTimer>
#include <QWebSocket>

// ~/.config/sensorlane/homeassistant.json: {"url": "http://host:8123", "token": "...", "interval": 5}
struct HaConfig
{
    QString url;
    QString token;
    int interval = 5;  // seconds between state reads
    bool isValid() const { return !url.isEmpty() && !token.isEmpty(); }
};

QString haConfigPath();
HaConfig loadHaConfig(QString *error = nullptr);

// Saves the address to the config file, and the token to KWallet (an empty token keeps the stored one).
// The address must start with http:// or https://. False with the reason in `error`.
bool saveHaConnection(const QString &url, const QString &token, QString *error = nullptr);

struct HaEntity
{
    QString id;        // light.kitchen
    QString state;     // on, 21.5, unavailable ...
    QString name;      // the friendly name, or the id
    QString unit;      // unit_of_measurement, if any
};

// Builds the JSON body of a service call for one entity (or none).
QByteArray haServiceBody(const QString &entityId);

// Reads a /api/states answer into entities.
QList<HaEntity> parseHaStates(const QByteArray &json, QString *error = nullptr);

// The HTTP side. Requests run asynchronously; the answers come back as signals.
class HaClient : public QObject
{
    Q_OBJECT

public:
    explicit HaClient(QObject *parent = nullptr);
    void setConfig(const HaConfig &config) { m_config = config; }
    const HaConfig &config() const { return m_config; }

    void fetchStates();
    // domain.service, e.g. light.toggle, on the entity.
    void callService(const QString &service, const QString &entityId);

signals:
    void statesReady(const QList<HaEntity> &entities);
    void requestFailed(const QString &message);
    void serviceDone(const QString &service, const QString &entityId, bool ok, const QString &message);

private:
    QNetworkRequest request(const QString &path) const;

    QNetworkAccessManager m_net;
    HaConfig m_config;
};

// Applies a subscribe_entities event to the entities: "a" added or changed in full, "c" changed by
// the difference ("+" new values, "-" removed attributes), "r" removed. Returns the ids that changed.
QStringList applyHaEvent(QHash<QString, HaEntity> &entities, const QJsonObject &event);

// The live state of every entity, over Home Assistant's WebSocket: the same subscription the
// InfoPanel Home Assistant plugin uses (subscribe_entities). Changes arrive as they happen.
class HaSocket : public QObject
{
    Q_OBJECT

public:
    explicit HaSocket(QObject *parent = nullptr);
    void start(const HaConfig &config);
    void stop();
    const QHash<QString, HaEntity> &entities() const { return m_entities; }
    bool isSubscribed() const { return m_subscribed; }

signals:
    void changed();                     // some entity changed
    void statusChanged(const QString &text);

private:
    void onText(const QString &text);
    void scheduleReconnect();

    QWebSocket m_socket;
    QTimer m_retry;
    HaConfig m_config;
    QHash<QString, HaEntity> m_entities;
    int m_nextId = 1;
    int m_subscriptionId = 0;
    int m_backoffMs = 1000;
    bool m_subscribed = false;
    bool m_running = false;
};

// The Home Assistant entities as sensors. Keys: ha/<entity id>. Numbers when the state is a number,
// text otherwise. The states come from the HaSocket; read() gives the current ones.
class HaSource : public QObject, public SensorSource
{
    Q_OBJECT

public:
    explicit HaSource(QObject *parent = nullptr);
    HaClient &client() { return m_client; }

    void discover(QList<SensorInfo> &out) override;
    void read(const QSet<QString> &wanted, double nowSec, QHash<QString, Reading> &out) override;
    void setChangeHandler(std::function<void()> onChange) override;
    void setPaused(bool paused) override;

    // Reads the config again and reconnects (after the address or the token changed).
    void reconnect();

private:
    HaClient m_client;
    HaSocket m_socket;
    HaConfig m_config;
    bool m_paused = false;
};
