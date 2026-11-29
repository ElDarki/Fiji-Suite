#include "stream-platforms.hpp"

namespace fiji::model {

bool isTwitchServer(const QString &server)
{
	return server.contains(QStringLiteral("ingest.global-contribute.live-video.net")) ||
	       server.contains(QStringLiteral(".contribute.live-video.net")) || server.contains(QStringLiteral(".twitch.tv"));
}

QString platformOf(const QString &server)
{
	if (isTwitchServer(server)) {
		return QStringLiteral("twitch");
	}
	if (server.contains(QStringLiteral(".youtube.com"))) {
		return QStringLiteral("youtube");
	}
	if (server.contains(QStringLiteral("fa723fc1b171.global-contribute.live-video.net"))) {
		return QStringLiteral("kick");
	}
	if (server.contains(QStringLiteral(".tiktokcdn"))) {
		return QStringLiteral("tiktok");
	}
	if (server.contains(QStringLiteral(".pscp.tv"))) {
		return QStringLiteral("twitter");
	}
	if (server.contains(QStringLiteral("livepush.trovo.live"))) {
		return QStringLiteral("trovo");
	}
	if (server.contains(QStringLiteral(".facebook.com")) || server.contains(QStringLiteral(".fbcdn.net"))) {
		return QStringLiteral("facebook");
	}
	return QStringLiteral("unknown");
}

} // namespace fiji::model
