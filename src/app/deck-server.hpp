#pragma once

// APP layer: the one deck server, started and stopped with OBS and the settings, joined to OBS through
// obs/deck-server-settings (its settings, the web files, the request table).

#include <QJsonObject>
#include <QString>

namespace fiji::bridge {
class DeckServer;
}

namespace fiji::app {

class DeckServerHost {
public:
	static void start();      // (again) with the current settings; nothing when it is switched off
	static void stop();
	static void resetToken(); // a new token, then start
	static fiji::bridge::DeckServer *get(); // null when it is not running
	static bool hasListeners();             // any thread
	static void event(const QString &event, const QJsonObject &data); // any thread
};

} // namespace fiji::app
