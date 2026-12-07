#pragma once

// CONTROLLER layer: the reaction profiles at work. Local actions only (the bot's contract does not know them):
//   reaction.list {} -> {profiles}; reaction.save {profile} -> {profile}; reaction.delete {id};
//   reaction.preview {id, state: "idle" | "talking" | "loud" | "" } pins the avatar to a state so it can be edited
//   without talking ("" hands it back to the voice).
// What the sources must hear (profiles changed, a preview pinned) comes out as signals; the composition applies them.
// Lives on the UI thread.

#include "command-dispatcher.hpp"

#include <QObject>

namespace fiji::model {
class ReactionProfiles;
}

namespace fiji::controller {

class ReactionController final : public QObject, public CommandHandler {
	Q_OBJECT

public:
	explicit ReactionController(model::ReactionProfiles &profiles, QObject *parent = nullptr);

	QStringList actions() const override;
	CommandResult handle(const Command &command) override;

signals:
	// state: 0 idle, 1 talking, 2 loud, -1 back to the voice
	void previewChanged(const QString &id, int state);

private:
	model::ReactionProfiles &profiles_;
};

} // namespace fiji::controller
