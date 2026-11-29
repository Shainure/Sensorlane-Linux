// SPDX-License-Identifier: GPL-3.0-or-later
#include "homeassistant.h"

#include "secret_store.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QStandardPaths>
#include <QUrl>

#include <QJsonDocument>
#include <algorithm>
#include <cmath>
#include <utility>

QString haConfigPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/sensorlane/homeassistant.json");
}

bool saveHaConnection(const QString &url, const QString &token, QString *error)
{
    QString address = url.trimmed();
    while (address.endsWith(QLatin1Char('/')))
        address.chop(1);
    const QUrl parsed(address);
    if (!(address.startsWith(QLatin1String("http://")) || address.startsWith(QLatin1String("https://"))) || !parsed.isValid()
        || parsed.host().isEmpty()) {
        if (error)
            *error = QStringLiteral("The address must look like https://your-home-assistant:8123");
        return false;
    }
    if (!token.trimmed().isEmpty()) {
        QString walletError;
        if (!writeHaToken(token.trimmed(), &walletError)) {
            if (error)
                *error = QStringLiteral("The token was not saved: %1").arg(walletError);
            return false;
        }
    }
    // The address (and the other settings) go in the file. The token is not in the file.
    QJsonObject o;
    QFile in(haConfigPath());
    if (in.open(QIODevice::ReadOnly))
        o = QJsonDocument::fromJson(in.readAll()).object();
    o.remove(QLatin1String("token"));
    o.insert(QStringLiteral("url"), address);
    QDir().mkpath(QFileInfo(haConfigPath()).absolutePath());
    QFile out(haConfigPath());
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = QStringLiteral("cannot write %1").arg(haConfigPath());
        return false;
    }
    out.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
    out.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    return true;
}

HaConfig loadHaConfig(QString *error)
{
    HaConfig config;
    QFile file(haConfigPath());
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("no %1").arg(haConfigPath());
        return config;
    }
    QJsonParseError parse;
    const QJsonObject o = QJsonDocument::fromJson(file.readAll(), &parse).object();
    if (o.isEmpty()) {
        if (error)
            *error = QStringLiteral("%1 is not a JSON object: %2").arg(haConfigPath(), parse.errorString());
        return config;
    }
    config.url = o.value(QLatin1String("url")).toString().trimmed();
    while (config.url.endsWith(QLatin1Char('/')))
        config.url.chop(1);
    // The token is in KWallet. A token still in the file (from before) is moved there, once, and taken out of the file.
    const QString fileToken = o.value(QLatin1String("token")).toString().trimmed();
    QString walletError;
    config.token = readHaToken(&walletError);
    if (config.token.isEmpty() && !fileToken.isEmpty()) {
        QString moveError;
        if (writeHaToken(fileToken, &moveError)) {
            config.token = fileToken;
            QJsonObject without = o;
            without.remove(QLatin1String("token"));
            QFile out(haConfigPath());
            if (out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                out.write(QJsonDocument(without).toJson(QJsonDocument::Indented));
                out.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
            }
        } else {
            qWarning("Home Assistant token: %s (the token stays in the config file for now)", qPrintable(moveError));
            config.token = fileToken;
        }
    } else if (config.token.isEmpty() && error) {
        *error = walletError;
    }
    config.interval = qBound(1, o.value(QLatin1String("interval")).toInt(5), 3600);
    return config;
}

QByteArray haServiceBody(const QString &entityId)
{
    QJsonObject body;
    if (!entityId.isEmpty())
        body.insert(QStringLiteral("entity_id"), entityId);
    return QJsonDocument(body).toJson(QJsonDocument::Compact);
}

QList<HaEntity> parseHaStates(const QByteArray &json, QString *error)
{
    QList<HaEntity> entities;
    QJsonParseError parse;
    const QJsonArray array = QJsonDocument::fromJson(json, &parse).array();
    if (array.isEmpty() && parse.error != QJsonParseError::NoError) {
        if (error)
            *error = parse.errorString();
        return entities;
    }
    for (const QJsonValue &value : array) {
        const QJsonObject o = value.toObject();
        HaEntity e;
        e.id = o.value(QLatin1String("entity_id")).toString();
        if (e.id.isEmpty())
            continue;
        e.state = o.value(QLatin1String("state")).toString();
        const QJsonObject attributes = o.value(QLatin1String("attributes")).toObject();
        e.name = attributes.value(QLatin1String("friendly_name")).toString(e.id);
        e.unit = attributes.value(QLatin1String("unit_of_measurement")).toString();
        entities.append(e);
    }
    return entities;
}

// ---- HaClient ----

HaClient::HaClient(QObject *parent) : QObject(parent)
{
}

QNetworkRequest HaClient::request(const QString &path) const
{
    QNetworkRequest r(QUrl(m_config.url + path));
    r.setRawHeader("Authorization", ("Bearer " + m_config.token).toUtf8());
    r.setRawHeader("Content-Type", "application/json");
    r.setTransferTimeout(10000);
    return r;
}

void HaClient::fetchStates()
{
    if (!m_config.isValid())
        return;
    QNetworkReply *reply = m_net.get(request(QStringLiteral("/api/states")));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            emit requestFailed(reply->errorString());
            return;
        }
        QString error;
        const QList<HaEntity> entities = parseHaStates(reply->readAll(), &error);
        if (!error.isEmpty())
            emit requestFailed(error);
        else
            emit statesReady(entities);
    });
}

void HaClient::callService(const QString &service, const QString &entityId)
{
    const int dot = service.indexOf(QLatin1Char('.'));
    if (!m_config.isValid() || dot <= 0 || dot == service.size() - 1) {
        emit serviceDone(service, entityId, false, QStringLiteral("the service must be domain.service"));
        return;
    }
    const QString path = QStringLiteral("/api/services/%1/%2").arg(service.left(dot), service.mid(dot + 1));
    QNetworkReply *reply = m_net.post(request(path), haServiceBody(entityId));
    connect(reply, &QNetworkReply::finished, this, [this, reply, service, entityId] {
        reply->deleteLater();
        const bool ok = reply->error() == QNetworkReply::NoError;
        emit serviceDone(service, entityId, ok, ok ? QString() : reply->errorString());
    });
}

// ---- events and the socket ----

namespace {
void setFromAttributes(HaEntity &e, const QJsonObject &attributes)
{
    if (attributes.contains(QLatin1String("friendly_name")))
        e.name = attributes.value(QLatin1String("friendly_name")).toString(e.id);
    if (attributes.contains(QLatin1String("unit_of_measurement")))
        e.unit = attributes.value(QLatin1String("unit_of_measurement")).toString();
}
}  // namespace

QStringList applyHaEvent(QHash<QString, HaEntity> &entities, const QJsonObject &event)
{
    QStringList changed;
    // Added or changed in full.
    const QJsonObject added = event.value(QLatin1String("a")).toObject();
    for (auto it = added.constBegin(); it != added.constEnd(); ++it) {
        const QJsonObject o = it.value().toObject();
        HaEntity e;
        e.id = it.key();
        e = entities.value(e.id, e);
        e.state = o.value(QLatin1String("s")).toString();
        e.name = e.name.isEmpty() ? e.id : e.name;
        setFromAttributes(e, o.value(QLatin1String("a")).toObject());
        entities.insert(e.id, e);
        changed << e.id;
    }
    // Changed by the difference.
    const QJsonObject diff = event.value(QLatin1String("c")).toObject();
    for (auto it = diff.constBegin(); it != diff.constEnd(); ++it) {
        auto found = entities.find(it.key());
        if (found == entities.end())
            continue;
        const QJsonObject plus = it.value().toObject().value(QLatin1String("+")).toObject();
        if (plus.contains(QLatin1String("s")))
            found->state = plus.value(QLatin1String("s")).toString();
        setFromAttributes(*found, plus.value(QLatin1String("a")).toObject());
        changed << it.key();
    }
    // Removed.
    for (const QJsonValue &v : event.value(QLatin1String("r")).toArray()) {
        if (entities.remove(v.toString()) > 0)
            changed << v.toString();
    }
    return changed;
}

HaSocket::HaSocket(QObject *parent) : QObject(parent)
{
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, [this] {
        if (m_running)
            m_socket.open(QUrl(m_socket.requestUrl()));
    });
    connect(&m_socket, &QWebSocket::connected, this, [this] { emit statusChanged(QStringLiteral("connected")); });
    connect(&m_socket, &QWebSocket::textMessageReceived, this, &HaSocket::onText);
    connect(&m_socket, &QWebSocket::disconnected, this, [this] {
        m_subscribed = false;
        if (m_running) {
            emit statusChanged(QStringLiteral("disconnected, retrying"));
            scheduleReconnect();
        }
    });
    connect(&m_socket, &QWebSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        emit statusChanged(m_socket.errorString());
    });
}

void HaSocket::start(const HaConfig &config)
{
    m_config = config;
    m_running = config.isValid();
    if (!m_running)
        return;
    QUrl url(m_config.url);
    url.setScheme(url.scheme() == QLatin1String("https") ? QStringLiteral("wss") : QStringLiteral("ws"));
    url.setPath(QStringLiteral("/api/websocket"));
    m_socket.open(url);
}

void HaSocket::stop()
{
    m_running = false;
    m_retry.stop();
    m_socket.close();
}

void HaSocket::scheduleReconnect()
{
    m_retry.start(m_backoffMs);
    m_backoffMs = std::min(m_backoffMs * 2, 60000);  // up to a minute between tries
}

void HaSocket::onText(const QString &text)
{
    const QJsonObject msg = QJsonDocument::fromJson(text.toUtf8()).object();
    const QString type = msg.value(QLatin1String("type")).toString();
    if (type == QLatin1String("auth_required")) {
        const QJsonObject auth{{QStringLiteral("type"), QStringLiteral("auth")},
                               {QStringLiteral("access_token"), m_config.token}};
        m_socket.sendTextMessage(QString::fromUtf8(QJsonDocument(auth).toJson(QJsonDocument::Compact)));
    } else if (type == QLatin1String("auth_ok")) {
        m_backoffMs = 1000;
        m_subscriptionId = m_nextId++;
        const QJsonObject sub{{QStringLiteral("id"), m_subscriptionId},
                              {QStringLiteral("type"), QStringLiteral("subscribe_entities")}};
        m_socket.sendTextMessage(QString::fromUtf8(QJsonDocument(sub).toJson(QJsonDocument::Compact)));
        emit statusChanged(QStringLiteral("subscribed"));
    } else if (type == QLatin1String("auth_invalid")) {
        m_running = false;  // a wrong token: do not keep trying
        emit statusChanged(QStringLiteral("Home Assistant refused the token"));
        m_socket.close();
    } else if (type == QLatin1String("result") && msg.value(QLatin1String("id")).toInt() == m_subscriptionId) {
        m_subscribed = msg.value(QLatin1String("success")).toBool();
        if (!m_subscribed)
            emit statusChanged(QStringLiteral("subscription refused"));
    } else if (type == QLatin1String("event") && msg.value(QLatin1String("id")).toInt() == m_subscriptionId) {
        const QStringList updated = applyHaEvent(m_entities, msg.value(QLatin1String("event")).toObject());
        if (!updated.isEmpty())
            emit this->changed();
    }
}

// ---- HaSource ----

HaSource::HaSource(QObject *parent) : QObject(parent)
{
    m_client.setConfig(loadHaConfig());
    m_config = m_client.config();
    connect(&m_client, &HaClient::requestFailed, this, [](const QString &message) {
        qWarning("Home Assistant: %s", qPrintable(message));
    });
    m_socket.start(m_client.config());
}

void HaSource::discover(QList<SensorInfo> &out)
{
    for (const HaEntity &e : std::as_const(m_socket.entities())) {
        SensorInfo info;
        info.key = QStringLiteral("ha/%1").arg(e.id);
        info.name = e.name;
        info.group = QStringLiteral("Home Assistant");
        info.unit = e.unit;
        bool numeric = false;
        e.state.toDouble(&numeric);
        info.isText = !numeric;
        out.append(info);
    }
}

void HaSource::reconnect()
{
    m_config = loadHaConfig();
    m_client.setConfig(m_config);
    m_socket.stop();
    if (!m_paused)
        m_socket.start(m_config);
}

void HaSource::setPaused(bool paused)
{
    // Paused: the socket is closed, so no state arrives and nothing is read from Home Assistant.
    if (paused == m_paused)
        return;
    m_paused = paused;
    if (paused)
        m_socket.stop();
    else
        m_socket.start(m_config);
}

void HaSource::setChangeHandler(std::function<void()> onChange)
{
    // The socket reports every change as it happens; the handler runs on the GUI thread.
    connect(&m_socket, &HaSocket::changed, this, [onChange] { onChange(); });
}

void HaSource::read(const QSet<QString> &wanted, double, QHash<QString, Reading> &out)
{
    const auto &entities = m_socket.entities();
    for (const QString &key : wanted) {
        if (!key.startsWith(QLatin1String("ha/")))
            continue;
        const auto it = entities.constFind(key.mid(3));
        if (it == entities.constEnd() || it->state == QLatin1String("unavailable") || it->state == QLatin1String("unknown")) {
            out.insert(key, Reading::fail(ReadStatus::Unavailable));
            continue;
        }
        bool ok = false;
        const double number = it->state.toDouble(&ok);
        out.insert(key, ok ? Reading::num(number) : Reading::str(it->state));
    }
}
