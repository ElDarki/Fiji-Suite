#pragma once

// MODEL layer: reaction profiles for the "Fiji Reactive Image" source. A profile says which audio source the avatar
// listens to, which picture (or .gif) shows for each voice state, and how it moves and glows with the level. Local-first
// through LocalStore, Qt Core only. Only controllers call the mutators; each one saves before emitting profilesChanged.
//
// Stored under the key "reactions" (reactions.json in the plugin's config folder):
//   {"version": 1, "profiles": [{"id", "name", "audio_source", "use_loud",
//     "idle" | "talking" | "loud": {"image", "x", "y", "scale", "loop"},
//     "bounce": {"enabled", "strength", "max_height", "smoothing"},
//     "glow": {"enabled", "strength", "color"},
//     "thresholds": {"talk", "loud", "hysteresis", "hold_ms"}}]}
// Levels are 0..1 (see levelFromDb). A missing or bad field falls back to its default, so an old or hand-edited file
// never stops the plugin.

#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>

namespace fiji::model {

class LocalStore;

struct ReactionPose {
	QString image;       // a picture or an animated .gif; empty: nothing is drawn for this state
	double x = 0;        // offset in pixels from the source's centre
	double y = 0;
	double scale = 1.0;
	bool loop = true;    // a .gif loops while the state lasts; false: plays once and stops on its last frame
};

struct ReactionBounce {
	bool enabled = true;
	double strength = 1.0;    // 0..2 multiplier on the level
	double maxHeight = 40;    // pixels the picture rises at full level
	double smoothing = 0.5;   // 0 (follows every change) .. 1 (slow and soft)
};

struct ReactionGlow {
	bool enabled = false;
	double strength = 1.0;    // 0..2 multiplier on the level
	QString color = QStringLiteral("#ffffff");
};

struct ReactionThresholds {
	double talk = 0.2;        // level that starts "talking" (about -48 dB: above a typical mic noise floor)
	double loud = 0.5;        // level that starts "loud"
	double hysteresis = 0.02; // how far below a threshold the level must fall to leave its state
	int holdMs = 250;         // how long it must stay below before leaving (stops flicker between words)
};

struct ReactionProfile {
	QString id;
	QString name;
	QString audioSource;      // the OBS audio source (by name) the avatar listens to
	bool useLoud = false;     // the third picture; off: loud voices stay on "talking"
	ReactionPose idle, talking, loud;
	ReactionBounce bounce;
	ReactionGlow glow;
	ReactionThresholds thresholds;

	QJsonObject toJson() const;
	static ReactionProfile fromJson(const QJsonObject &object);
};

// Maps a volmeter reading in dB (-inf..0) to a 0..1 level: -60 dB or less is 0, 0 dB is 1.
double levelFromDb(double db);
// Pixels the picture rises for this level (never negative).
double bounceHeight(double level, const ReactionBounce &bounce);
// 0..1 amount of glow for this level.
double glowAmount(double level, const ReactionGlow &glow);
// One step of the exponential smoothing toward `target` over dtMs (smoothing 0 jumps straight to it).
double easeToward(double current, double target, int dtMs, double smoothing);

class ReactionProfiles : public QObject {
	Q_OBJECT

public:
	static constexpr const char *kStoreKey = "reactions";

	explicit ReactionProfiles(LocalStore &store, QObject *parent = nullptr);

	void load();
	QList<ReactionProfile> profiles() const { return profiles_; }
	bool find(const QString &id, ReactionProfile *out = nullptr) const;
	// False when the last save or remove could not be written to disk (the change still holds until OBS closes).
	bool lastSaveOk() const { return saveOk_; }

	// Adds the profile, or replaces the one with the same id. Fills in a missing id and name. Returns it as stored.
	ReactionProfile save(ReactionProfile profile);
	bool remove(const QString &id);

signals:
	void profilesChanged();

private:
	bool persist();

	LocalStore &store_;
	QList<ReactionProfile> profiles_;
	bool saveOk_ = true;
};

} // namespace fiji::model
