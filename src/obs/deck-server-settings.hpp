#pragma once

// OBS adapter for the deck server: its settings in OBS's user config ([FijiSuite] DeckServer, DeckPort,
// DeckNetwork, DeckToken), the deck pages' files (data/web) and running a request by name the way obs-websocket does
// (fiji_call_request, through OBS data). Free of obs.h.

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <optional>

namespace fiji::obs {

struct DeckServerConfig {
	bool enabled = true;
	quint16 port = 28190;
	bool network = false;
	QString token; // made (and saved) when missing or too short
};

DeckServerConfig loadDeckServerConfig();
void clearDeckServerToken();           // old addresses stop working; a new token is made at the next start
QByteArray webFile(const QString &name); // data/web/<name>, empty when missing
// A plugin request (the obs-websocket vendor requests) with JSON in and out; nothing for an unknown request.
std::optional<QJsonObject> callRequest(const QString &request, const QJsonObject &data);

} // namespace fiji::obs
