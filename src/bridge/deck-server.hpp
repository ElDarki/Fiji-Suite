#pragma once

// BRIDGE layer: the deck server, the deck pages' way in. Serves the deck web interface (data/web) from inside OBS,
// so decks open in a dock, a browser or a phone on the same network with no bot and no internet.
//
//   GET  /<token>/            board.html
//   GET  /<token>/<file>      a file from data/web
//   POST /<token>/api         {"request": "...", "data": {...}} -> the request's response
//   GET  /<token>/events      Server-Sent Events: one JSON {"event", "data"} per plugin event
//
// Without the token every path answers 404. It listens on this computer only unless the local network is allowed.
// HTTP and JSON only: the requests and the files come from the hooks the app sets.

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>
#include <QTcpServer>
#include <atomic>
#include <functional>
#include <optional>

class QTcpSocket;

namespace fiji::bridge {

class DeckServer : public QObject {
	Q_OBJECT

public:
	struct Settings {
		quint16 port = 28190;
		bool network = false; // listen on the local network too
		QString token;
	};
	// A request by name with its data -> its response, or nothing for an unknown request (UI thread).
	using Call = std::function<std::optional<QJsonObject>(const QString &request, const QJsonObject &data)>;
	// A data/web file by plain name -> its content (empty when there is none).
	using WebFile = std::function<QByteArray(const QString &name)>;

	DeckServer(Call call, WebFile webFile, QObject *parent = nullptr);
	~DeckServer() override;

	bool listen(const Settings &settings); // false: errorString() says why
	QString errorString() const { return server_.errorString(); }

	QString localAddress() const;   // http://127.0.0.1:<port>/<token>/ ; empty when not listening
	QString networkAddress() const; // the same with this computer's network address, when allowed
	bool hasListeners() const { return listenerCount_ > 0; } // any thread
	void event(const QString &event, const QJsonObject &data); // to every open page; any thread

private:
	void accept();
	void read(QTcpSocket *socket);
	void handle(QTcpSocket *socket, const QByteArray &method, const QByteArray &path, const QByteArray &body);
	static void reply(QTcpSocket *socket, int status, const QByteArray &type, const QByteArray &body);

	Call call_;
	WebFile webFile_;
	QTcpServer server_;
	Settings settings_;
	QList<QTcpSocket *> listeners_; // pages with an open event stream
	std::atomic<int> listenerCount_{0};
};

} // namespace fiji::bridge
