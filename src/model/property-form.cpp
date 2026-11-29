#include "property-form.hpp"

#include <QUrl>

namespace fiji::model {

static void collect(const QList<Field> &fields, QHash<QString, bool> &out)
{
	for (const auto &field : fields) {
		out.insert(field.name, field.visible);
		collect(field.children, out);
	}
}

QHash<QString, bool> visibilityOf(const QList<Field> &fields)
{
	QHash<QString, bool> out;
	collect(fields, out);
	return out;
}

QHash<QString, bool> visibilityChanges(const QHash<QString, bool> &before, const QHash<QString, bool> &after)
{
	QHash<QString, bool> changes;
	for (auto it = after.constBegin(); it != after.constEnd(); ++it) {
		if (before.value(it.key(), !it.value()) != it.value()) {
			changes.insert(it.key(), it.value());
		}
	}
	for (auto it = before.constBegin(); it != before.constEnd(); ++it) {
		if (!after.contains(it.key()) && it.value()) {
			changes.insert(it.key(), false);
		}
	}
	return changes;
}

bool isOpenableUrl(const QString &url)
{
	const QUrl parsed(url, QUrl::StrictMode);
	return parsed.isValid() && (parsed.scheme() == QStringLiteral("http") || parsed.scheme() == QStringLiteral("https"));
}

} // namespace fiji::model
