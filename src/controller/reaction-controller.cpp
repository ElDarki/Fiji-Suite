#include "reaction-controller.hpp"

#include "../model/reaction-profile.hpp"

#include <QJsonArray>

namespace fiji::controller {

namespace {

const char *kNotWritten = "could not write the reactions file; the change lasts until OBS closes";

CommandResult failure(const QString &code, const QString &message)
{
	CommandResult result;
	result.ok = false;
	result.code = code;
	result.message = message;
	return result;
}

} // namespace

ReactionController::ReactionController(model::ReactionProfiles &profiles, QObject *parent)
	: QObject(parent), profiles_(profiles)
{
}

QStringList ReactionController::actions() const
{
	return {QStringLiteral("reaction.list"), QStringLiteral("reaction.save"), QStringLiteral("reaction.delete"),
		QStringLiteral("reaction.preview")};
}

CommandResult ReactionController::handle(const Command &command)
{
	CommandResult result;
	if (command.action == QLatin1String("reaction.list")) {
		QJsonArray array;
		for (const auto &profile : profiles_.profiles()) {
			array.append(profile.toJson());
		}
		result.result.insert(QStringLiteral("profiles"), array);
		return result;
	}
	if (command.action == QLatin1String("reaction.save")) {
		const auto object = command.payload.value(QStringLiteral("profile")).toObject();
		if (object.isEmpty()) {
			return failure(QStringLiteral("BAD_REQUEST"), QStringLiteral("profile is missing"));
		}
		const auto saved = profiles_.save(model::ReactionProfile::fromJson(object));
		result.result.insert(QStringLiteral("profile"), saved.toJson());
		if (!profiles_.lastSaveOk()) {
			result.ok = false;
			result.code = QStringLiteral("OBS_ERROR");
			result.message = QString::fromLatin1(kNotWritten);
		}
		return result;
	}
	if (command.action == QLatin1String("reaction.delete")) {
		const auto id = command.payload.value(QStringLiteral("id")).toString();
		if (!profiles_.remove(id)) {
			return failure(QStringLiteral("NOT_FOUND"), QStringLiteral("no such reaction profile"));
		}
		emit previewChanged(id, -1);
		if (!profiles_.lastSaveOk()) {
			result.ok = false;
			result.code = QStringLiteral("OBS_ERROR");
			result.message = QString::fromLatin1(kNotWritten);
		}
		return result;
	}
	if (command.action == QLatin1String("reaction.preview")) {
		const auto id = command.payload.value(QStringLiteral("id")).toString();
		const auto name = command.payload.value(QStringLiteral("state")).toString();
		int state = -1;
		if (name == QLatin1String("idle")) {
			state = 0;
		} else if (name == QLatin1String("talking")) {
			state = 1;
		} else if (name == QLatin1String("loud")) {
			state = 2;
		} else if (!name.isEmpty()) {
			return failure(QStringLiteral("BAD_REQUEST"), QStringLiteral("unknown state"));
		}
		if (!profiles_.find(id)) {
			return failure(QStringLiteral("NOT_FOUND"), QStringLiteral("no such reaction profile"));
		}
		emit previewChanged(id, state);
		return result;
	}
	return failure(QStringLiteral("UNKNOWN_ACTION"), command.action);
}

} // namespace fiji::controller
