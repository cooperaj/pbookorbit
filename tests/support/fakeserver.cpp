#include "fakeserver.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJSValue>
#include <QJsonObject>
#include <QTcpSocket>
#include <QUrl>
#include <QUrlQuery>
#include <algorithm>
#include <utility>

FakeServer::FakeServer(QObject *parent, quint16 port, const QString &publicHost)
    : QObject(parent), m_publicHost(publicHost)
{
    if (!m_server.listen(listenAddress(), port))
        qFatal("FakeServer: can't listen: %s", qPrintable(m_server.errorString()));
    m_port = m_server.serverPort();
    connect(&m_server, &QTcpServer::newConnection, this, [this] {
        while (QTcpSocket *socket = m_server.nextPendingConnection()) {
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] { readRequest(socket); });
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        }
    });
}

QString FakeServer::url() const
{
    return QString("http://%1:%2").arg(m_publicHost.isEmpty() ? "127.0.0.1" : m_publicHost).arg(m_port);
}

QHostAddress FakeServer::listenAddress() const
{
    return m_publicHost.isEmpty() ? QHostAddress::LocalHost : QHostAddress::Any;
}

void FakeServer::setReachable(bool reachable)
{
    if (reachable == m_server.isListening())
        return;
    if (!reachable)
        m_server.close();
    else if (!m_server.listen(listenAddress(), m_port))
        qFatal("FakeServer: can't listen again: %s", qPrintable(m_server.errorString()));
    emit reachableChanged();
}

// A JavaScript object arrives wrapped, and QJsonValue only reads plain maps and lists
static QVariant plain(const QVariant &value)
{
    return value.metaType() == QMetaType::fromType<QJSValue>() ? value.value<QJSValue>().toVariant() : value;
}

void FakeServer::respond(const QString &method, const QString &path, int status, const QString &fixture,
                         const QVariant &match)
{
    // {server} in a fixture is this server, for addresses it gives out, such as downloads
    const QByteArray body = fixture.isEmpty() ? QByteArray() : fixtureBytes(fixture).replace("{server}", url().toUtf8());
    m_responses[method + ' ' + path].append({status, body, QJsonValue::fromVariant(plain(match))});
}

void FakeServer::respondJson(const QString &method, const QString &path, int status, const QVariant &body,
                             const QVariant &match)
{
    m_responses[method + ' ' + path].append({status, QJsonDocument::fromVariant(plain(body)).toJson(),
                                             QJsonValue::fromVariant(plain(match))});
}

void FakeServer::respondFile(const QString &path, const QString &fixture, const QString &fileName)
{
    respondBytes(path, fixtureBytes(fixture), fileName);
}

void FakeServer::respondBytes(const QString &path, const QByteArray &bytes, const QString &fileName)
{
    Response response{200, bytes, {}};
    response.headers = "Content-Type: application/octet-stream\r\nContent-Disposition: attachment; filename*=UTF-8''"
                       + QUrl::toPercentEncoding(fileName) + "\r\n";
    m_responses["GET " + path].append(response);
}

void FakeServer::respondFrom(const QString &routes)
{
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(fixtureBytes(routes), &error);
    if (!doc.isArray())
        qFatal("FakeServer: %s isn't a list of routes: %s", qPrintable(routes), qPrintable(error.errorString()));

    for (const QJsonValue &value : doc.array()) {
        const QJsonObject route = value.toObject();
        const QString path = route.value("path").toString();
        const QString fixture = route.value("fixture").toString();
        if (route.contains("fileName"))
            respondFile(path, fixture, route.value("fileName").toString());
        else
            respond(route.value("method").toString(), path, route.value("status").toInt(200), fixture,
                    route.value("match").toVariant());
    }
}

QByteArray FakeServer::fixtureBytes(const QString &fixture)
{
    QFile file(QStringLiteral(FIXTURES_DIR "/") + fixture);
    if (!file.open(QIODevice::ReadOnly))
        qFatal("FakeServer: no fixture %s", qPrintable(file.fileName()));
    return file.readAll();
}

// Whether body has everything in match: each of its fields, and each of its array items
// somewhere in the body's array
bool FakeServer::matches(const QJsonValue &body, const QJsonValue &match)
{
    if (match.isObject()) {
        const QJsonObject wanted = match.toObject();
        const QJsonObject have = body.toObject();
        for (auto it = wanted.begin(); it != wanted.end(); ++it) {
            if (!have.contains(it.key()) || !matches(have.value(it.key()), it.value()))
                return false;
        }
        return body.isObject();
    }
    if (match.isArray()) {
        const QJsonArray have = body.toArray();
        for (const QJsonValue &wanted : match.toArray()) {
            if (std::none_of(have.begin(), have.end(), [&](const QJsonValue &v) { return matches(v, wanted); }))
                return false;
        }
        return body.isArray();
    }
    return body == match;
}

void FakeServer::hold(const QString &method, const QString &path)
{
    m_held.insert(method + ' ' + path);
}

void FakeServer::release(const QString &method, const QString &path)
{
    const QString key = method + ' ' + path;
    m_held.remove(key);
    const QList<Waiting> waiting = std::exchange(m_waiting, {});
    for (const Waiting &request : waiting) {
        if (request.key != key)
            m_waiting.append(request);
        else if (request.socket)
            answer(request.socket, request.key, request.body);
    }
}

QVariantList FakeServer::requestsTo(const QString &method, const QString &path) const
{
    QVariantList sent;
    for (const QVariant &request : m_requests) {
        const QVariantMap fields = request.toMap();
        if (fields.value("method") == method && fields.value("path") == path)
            sent.append(request);
    }
    return sent;
}

void FakeServer::reset()
{
    m_responses.clear();
    m_held.clear();
    m_waiting.clear();
    m_requests.clear();
    emit requestsChanged();
    setReachable(true);
}

// Waits for the whole request (headers, then Content-Length bytes of body) before answering.
// Each connection gets one reply and is closed.
void FakeServer::readRequest(QTcpSocket *socket)
{
    const QByteArray data = socket->peek(socket->bytesAvailable());
    const int headerEnd = data.indexOf("\r\n\r\n");
    if (headerEnd < 0)
        return;
    const QList<QByteArray> lines = data.left(headerEnd).split('\n');
    int length = 0;
    for (const QByteArray &line : lines) {
        if (line.toLower().startsWith("content-length:"))
            length = line.mid(15).trimmed().toInt();
    }
    if (data.size() < headerEnd + 4 + length)
        return;
    socket->read(headerEnd + 4 + length);

    const QList<QByteArray> requestLine = lines.first().trimmed().split(' ');
    const QString method = QString::fromLatin1(requestLine.value(0));
    const QString target = QString::fromLatin1(requestLine.value(1));
    const QString path = target.section('?', 0, 0);
    QVariantMap query;
    for (const auto &[name, value] : QUrlQuery(target.section('?', 1)).queryItems(QUrl::FullyDecoded))
        query.insert(name, value);
    const QByteArray body = data.mid(headerEnd + 4, length);
    const QJsonDocument json = QJsonDocument::fromJson(body);
    m_requests.append(QVariantMap{
        {"method", method},
        {"path", path},
        {"query", query},
        {"body", json.toVariant()},
    });
    emit requestsChanged();

    const QJsonValue bodyValue = json.isObject() ? QJsonValue(json.object())
                               : json.isArray() ? QJsonValue(json.array()) : QJsonValue();
    const QString key = method + ' ' + path;
    if (m_held.contains(key))
        m_waiting.append({socket, key, bodyValue});
    else
        answer(socket, key, bodyValue);
}

void FakeServer::answer(QTcpSocket *socket, const QString &key, const QJsonValue &bodyValue)
{
    Response response{404, R"({"statusCode":404,"message":"Not found"})", {}};
    const QList<Response> candidates = m_responses.value(key);
    const auto matched = std::find_if(candidates.rbegin(), candidates.rend(), [&](const Response &r) {
        return !r.match.isUndefined() && !r.match.isNull() && matches(bodyValue, r.match);
    });
    const auto general = std::find_if(candidates.rbegin(), candidates.rend(), [](const Response &r) {
        return r.match.isUndefined() || r.match.isNull();
    });
    if (matched != candidates.rend())
        response = *matched;
    else if (general != candidates.rend())
        response = *general;
    socket->write(QString("HTTP/1.1 %1 Fake\r\n").arg(response.status).toLatin1() + response.headers
                  + QString("Content-Length: %1\r\nConnection: close\r\n\r\n").arg(response.body.size()).toLatin1());
    socket->write(response.body);
    socket->disconnectFromHost();
}
