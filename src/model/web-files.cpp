#include "web-files.hpp"

#include <QRegularExpression>

namespace fiji::model {

bool isWebFileName(const QString &name)
{
	static const QRegularExpression plain(QStringLiteral("^[A-Za-z0-9_-][A-Za-z0-9._-]*$"));
	return plain.match(name).hasMatch();
}

QByteArray webContentType(const QString &name)
{
	if (name.endsWith(QStringLiteral(".html"))) {
		return "text/html; charset=utf-8";
	} else if (name.endsWith(QStringLiteral(".js"))) {
		return "text/javascript; charset=utf-8";
	} else if (name.endsWith(QStringLiteral(".css"))) {
		return "text/css; charset=utf-8";
	} else if (name.endsWith(QStringLiteral(".json"))) {
		return "application/json";
	} else if (name.endsWith(QStringLiteral(".svg"))) {
		return "image/svg+xml";
	} else if (name.endsWith(QStringLiteral(".png"))) {
		return "image/png";
	} else if (name.endsWith(QStringLiteral(".webp"))) {
		return "image/webp";
	} else if (name.endsWith(QStringLiteral(".woff2"))) {
		return "font/woff2";
	}
	return "application/octet-stream";
}

} // namespace fiji::model
