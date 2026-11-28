#include "deck-server-settings.hpp"

#include "../model/web-files.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <obs.hpp>
#include <util/config-file.h>

#include <QFile>
#include <QJsonDocument>
#include <QUuid>

// The plugin's request table (src/utils/obs-websocket.cpp until it moves).
bool fiji_call_request(const char *name, obs_data_t *request, obs_data_t *response);

namespace fiji::obs {

DeckServerConfig loadDeckServerConfig()
{
	DeckServerConfig settings;
	auto config = obs_frontend_get_user_config();
	if (!config) {
		settings.enabled = false;
		return settings;
	}
	config_set_default_bool(config, "FijiSuite", "DeckServer", true);
	config_set_default_int(config, "FijiSuite", "DeckPort", settings.port);
	config_set_default_bool(config, "FijiSuite", "DeckNetwork", false);
	settings.enabled = config_get_bool(config, "FijiSuite", "DeckServer");
	settings.network = config_get_bool(config, "FijiSuite", "DeckNetwork");
	settings.port = quint16(config_get_int(config, "FijiSuite", "DeckPort"));
	const char *saved = config_get_string(config, "FijiSuite", "DeckToken");
	settings.token = QString::fromUtf8(saved ? saved : "");
	if (settings.enabled && settings.token.length() < 16) {
		settings.token = QUuid::createUuid().toString(QUuid::Id128);
		config_set_string(config, "FijiSuite", "DeckToken", settings.token.toUtf8().constData());
		config_save_safe(config, "tmp", "bak");
	}
	return settings;
}

void clearDeckServerToken()
{
	if (auto config = obs_frontend_get_user_config()) {
		config_set_string(config, "FijiSuite", "DeckToken", "");
		config_save_safe(config, "tmp", "bak");
	}
}

QByteArray webFile(const QString &name)
{
	char *path = obs_module_file(QStringLiteral("web/%1").arg(name).toUtf8().constData());
	if (!path) {
		return {};
	}
	QFile file(QString::fromUtf8(path));
	bfree(path);
	return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

std::optional<QJsonObject> callRequest(const QString &request, const QJsonObject &data)
{
	OBSDataAutoRelease in = obs_data_create_from_json(QJsonDocument(data).toJson(QJsonDocument::Compact).constData());
	if (!in) {
		in = obs_data_create();
	}
	OBSDataAutoRelease out = obs_data_create();
	if (!fiji_call_request(request.toUtf8().constData(), in, out)) {
		return std::nullopt;
	}
	return QJsonDocument::fromJson(QByteArray(obs_data_get_json(out))).object();
}

} // namespace fiji::obs

// The get_web_file request: the bot shows the same interface by asking the plugin for its files.
void vendor_request_get_web_file(obs_data_t *request, obs_data_t *response, void *)
{
	const QString name = QString::fromUtf8(obs_data_get_string(request, "name"));
	const QByteArray content = fiji::model::isWebFileName(name) ? fiji::obs::webFile(name) : QByteArray();
	if (content.isEmpty()) {
		obs_data_set_string(response, "error", "'name' not found");
		obs_data_set_bool(response, "success", false);
		return;
	}
	obs_data_set_string(response, "content", content.constData());
	obs_data_set_string(response, "type", fiji::model::webContentType(name).constData());
	obs_data_set_bool(response, "success", true);
}
