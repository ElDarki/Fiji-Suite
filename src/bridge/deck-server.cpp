#include "deck-server.hpp"

#include "../model/web-files.hpp"

#include <QHostAddress>
#include <QJsonDocument>
#include <QMetaObject>
#include <QNetworkInterface>
#include <QTcpSocket>

namespace fiji::bridge {

namespace {
const qsizetype maxHeader = 16 * 1024;
const qsizetype maxBody = 4 * 1024 * 1024;
} // namespace

DeckServer::DeckServer(Call call, WebFile webFile, QObject *parent)
	: QObject(parent),
	  call_(std::move(call)),
	  webFile_(std::move(webFile))
{
	connect(&server_, &QTcpServer::newConnection, this, [this] { accept(); });
}

DeckServer::~DeckServer()
{
	server_.close();
	for (auto socket : findChildren<QTcpSocket *>()) {
		socket->abort();
	}
}

bool DeckServer::listen(const Settings &settings)
{
	settings_ = settings;
	return server_.listen(settings.network ? QHostAddress::Any : QHostAddress::LocalHost, settings.port);
}

QString DeckServer::localAddress() const
{
	return server_.isListening() ? QStringLiteral("http://127.0.0.1:%1/%2/").arg(server_.serverPort()).arg(settings_.token)
				     : QString();
}

QString DeckServer::networkAddress() const
{
	if (!server_.isListening() || !settings_.network) {
		return {};
	}
	for (const auto &address : QNetworkInterface::allAddresses()) {
		if (address.protocol() == QAbstractSocket::IPv4Protocol && !address.isLoopback()) {
			return QStringLiteral("http://%1:%2/%3/").arg(address.toString()).arg(server_.serverPort()).arg(settings_.token);
		}
	}
	return {};
}

void DeckServer::accept()
{
	while (auto socket = server_.nextPendingConnection()) {
		socket->setParent(this);
		connect(socket, &QTcpSocket::readyRead, this, [this, socket] { read(socket); });
		connect(socket, &QTcpSocket::disconnected, this, [this, socket] {
			if (listeners_.removeAll(socket)) {
				listenerCount_ = int(listeners_.size());
			}
			socket->deleteLater();
		});
	}
}

void DeckServer::read(QTcpSocket *socket)
{
	// the request so far is kept on the socket until it is complete
	QByteArray buffer = socket->property("request").toByteArray() + socket->readAll();
	const qsizetype headerEnd = buffer.indexOf("\r\n\r\n");
	if (headerEnd < 0) {
		if (buffer.size() > maxHeader) {
			socket->abort();
			return;
		}
		socket->setProperty("request", buffer);
		return;
	}
	const QList<QByteArray> lines = buffer.left(headerEnd).split('\n');
	const QList<QByteArray> requestLine = lines.value(0).trimmed().split(' ');
	qsizetype length = 0;
	for (const auto &line : lines) {
		if (line.toLower().startsWith("content-length:")) {
			length = line.mid(15).trimmed().toLongLong();
		}
	}
	if (requestLine.size() < 2 || length < 0 || length > maxBody) {
		reply(socket, 400, "text/plain", "Bad request");
		return;
	}
	const QByteArray body = buffer.mid(headerEnd + 4);
	if (body.size() < length) {
		socket->setProperty("request", buffer);
		return;
	}
	socket->setProperty("request", QByteArray());
	handle(socket, requestLine.at(0), requestLine.at(1), body.left(length));
}

void DeckServer::reply(QTcpSocket *socket, int status, const QByteArray &type, const QByteArray &body)
{
	const char *reason = status == 200 ? "OK" : status == 400 ? "Bad Request" : status == 405 ? "Method Not Allowed" : "Not Found";
	QByteArray head = "HTTP/1.1 " + QByteArray::number(status) + " " + reason + "\r\nContent-Type: " + type +
			  "\r\nContent-Length: " + QByteArray::number(body.size()) +
			  "\r\nCache-Control: no-cache\r\nConnection: close\r\n\r\n";
	socket->write(head + body);
	socket->disconnectFromHost();
}

void DeckServer::handle(QTcpSocket *socket, const QByteArray &method, const QByteArray &rawPath, const QByteArray &body)
{
	const QString path = QString::fromUtf8(QByteArray::fromPercentEncoding(rawPath)).section('?', 0, 0);
	const QString prefix = QStringLiteral("/%1/").arg(settings_.token);
	if (!path.startsWith(prefix)) {
		reply(socket, 404, "text/plain", "Not found");
		return;
	}
	const QString rest = path.mid(prefix.length());

	if (rest == QStringLiteral("api")) {
		if (method != "POST") {
			reply(socket, 405, "text/plain", "Use POST");
			return;
		}
		QJsonParseError error{};
		const QJsonDocument message = QJsonDocument::fromJson(body, &error);
		if (error.error != QJsonParseError::NoError || !message.isObject()) {
			reply(socket, 400, "text/plain", "The body is not JSON");
			return;
		}
		const QJsonObject m = message.object();
		std::optional<QJsonObject> response;
		if (call_) {
			response = call_(m.value("request").toString(), m.value("data").toObject());
		}
		if (!response) {
			response = QJsonObject{{"error", "unknown request"}, {"success", false}};
		}
		reply(socket, 200, "application/json", QJsonDocument(*response).toJson(QJsonDocument::Compact));
		return;
	}

	if (rest == QStringLiteral("events")) {
		socket->write("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-cache\r\n"
			      "Connection: keep-alive\r\n\r\n: connected\n\n");
		listeners_.append(socket);
		listenerCount_ = int(listeners_.size());
		return;
	}

	const QString name = rest.isEmpty() ? QStringLiteral("board.html") : rest;
	const QByteArray content = model::isWebFileName(name) && webFile_ ? webFile_(name) : QByteArray();
	if (content.isEmpty()) {
		reply(socket, 404, "text/plain", "Not found");
	} else {
		reply(socket, 200, model::webContentType(name), content);
	}
}

void DeckServer::event(const QString &event, const QJsonObject &data)
{
	if (listenerCount_ <= 0) {
		return;
	}
	const QJsonObject message{{"event", event}, {"data", data}};
	// one line of JSON per event, as Server-Sent Events expects
	const QByteArray payload = "data: " + QJsonDocument(message).toJson(QJsonDocument::Compact) + "\n\n";
	QMetaObject::invokeMethod(
		this,
		[this, payload] {
			for (auto socket : listeners_) {
				socket->write(payload);
			}
		},
		Qt::QueuedConnection);
}

} // namespace fiji::bridge
