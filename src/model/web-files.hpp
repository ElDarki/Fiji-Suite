#pragma once

// MODEL layer: the deck pages' files (data/web) as the deck server and the bot serve them: which names may be asked
// for and what content type each has. Qt Core only.

#include <QByteArray>
#include <QString>

namespace fiji::model {

// Plain names only (letters, digits, dot, dash, underscore, not starting with a dot), so nothing outside data/web
// can be reached.
bool isWebFileName(const QString &name);
QByteArray webContentType(const QString &name);

} // namespace fiji::model
