#include "deck-server.hpp"

#include "../bridge/deck-server.hpp"
#include "../model/web-files.hpp"
#include "../obs/deck-server-settings.hpp"

#include <obs-module.h>

#include <atomic>

namespace fiji::app {

namespace {
bridge::DeckServer *instance = nullptr;
std::atomic<bridge::DeckServer *> live{nullptr}; // read from any thread
} // namespace

bridge::DeckServer *DeckServerHost::get()
{
	return instance;
}

void DeckServerHost::start()
{
	stop();
	const auto config = obs::loadDeckServerConfig();
	if (!config.enabled) {
		return;
	}
	instance = new bridge::DeckServer(obs::callRequest, obs::webFile);
	if (!instance->listen({config.port, config.network, config.token})) {
		blog(LOG_WARNING, "[Fiji Suite] The deck server could not listen on port %d: %s", int(config.port),
		     instance->errorString().toUtf8().constData());
		stop();
		return;
	}
	live = instance;
	blog(LOG_INFO, "[Fiji Suite] Deck server listening on port %d (%s)", int(config.port),
	     config.network ? "local network" : "this computer only");
}

void DeckServerHost::stop()
{
	live = nullptr;
	delete instance;
	instance = nullptr;
}

void DeckServerHost::resetToken()
{
	obs::clearDeckServerToken();
	start();
}

bool DeckServerHost::hasListeners()
{
	auto server = live.load();
	return server && server->hasListeners();
}

void DeckServerHost::event(const QString &event, const QJsonObject &data)
{
	if (auto server = live.load()) {
		server->event(event, data);
	}
}

} // namespace fiji::app
