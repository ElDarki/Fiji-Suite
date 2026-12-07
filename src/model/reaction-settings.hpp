#pragma once

// MODEL layer: the settings of one "Fiji Reactive Image" source. They say which audio source the avatar listens to,
// which picture (or .gif) shows for each voice state, and how it moves and glows with the voice. Plain data and the
// maths on it, Qt Core only. OBS stores the values with the source (they are saved with the scene collection and
// copied with the source); the source reads them into this struct and calls sanitize(), so a missing or silly value
// (an old or hand-edited scene file) never stops the plugin.
//
// Voice levels are in decibels, as OBS's own meters show them: 0 dB is full scale, quiet rooms sit around -60 dB.

#include <QString>

namespace fiji::model {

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
	double talkDb = -48;      // voice level that starts "talking" (above a typical microphone noise floor); -80..-1
	double loudDb = -30;      // voice level that starts "loud"
	double hysteresisDb = 3;  // how far below a threshold the level must fall to leave its state
	int holdMs = 250;         // how long it must stay below before leaving (stops flicker between words)
};

struct ReactionSettings {
	QString audioSource;      // the OBS audio source (by name) the avatar listens to
	bool useLoud = false;     // the third picture; off: loud voices stay on "talking"
	ReactionPose idle, talking, loud;
	ReactionBounce bounce;
	ReactionGlow glow;
	ReactionThresholds thresholds;

	// Clamps every value into its range ("loud" never sits below "talking", and so on).
	void sanitize();
};

// Maps a level in dB to 0..1 for the bounce and the glow: floorDb (the talking threshold) and below is 0, 0 dB is 1.
double levelFromDb(double db, double floorDb);
// Pixels the picture rises for this level (never negative).
double bounceHeight(double level, const ReactionBounce &bounce);
// 0..1 amount of glow for this level.
double glowAmount(double level, const ReactionGlow &glow);
// One step of the exponential smoothing toward `target` over dtMs (smoothing 0 jumps straight to it).
double easeToward(double current, double target, int dtMs, double smoothing);

} // namespace fiji::model
