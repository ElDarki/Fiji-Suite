#pragma once

// MODEL layer: which streaming platform an ingest address belongs to (for its icon, and Twitch's VOD track).
// Qt Core only.

#include <QString>

namespace fiji::model {

bool isTwitchServer(const QString &server);

// "twitch", "youtube", "kick", "tiktok", "twitter", "trovo", "facebook" or "unknown".
QString platformOf(const QString &server);

} // namespace fiji::model
