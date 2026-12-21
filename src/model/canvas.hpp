#pragma once

// MODEL layer: what a canvas dock shows of its canvas, as plain values (the engine is obs::CanvasScenes, reached
// through controller::CanvasController). QtCore only.

#include <QByteArray>
#include <QString>

namespace fiji::model {

struct CanvasScene {
	QString name;
	QString uuid;
	bool active = false; // the scene the canvas showed when it was last saved
};

struct SceneOverride {
	QString transition; // a transition of the canvas; empty: none
	int duration = 300; // ms
	bool showInMultiview = true;
};

// A main canvas scene that can link to one of this canvas's scenes.
struct LinkCandidate {
	QString name;
	QString uuid;
	bool linked = false; // links to the scene asked about
};

struct SavedProjector {
	QString sourceUuid; // empty: the canvas itself
	int monitor = -1;   // -1: a window
	QByteArray geometry;
	bool alwaysOnTop = false;
	bool alwaysOnTopOverridden = false;
};

struct TransitionChoice {
	QString id; // a type id, or the name of one of OBS's transitions
	QString name;
	bool enabled = true;
};

// Whether a canvas may give up its video (suspend): not while an output or a view is reading it.
enum class SuspendVerdict { Ok, Busy };
inline SuspendVerdict suspendVerdict(bool hasVideo, bool videoActive)
{
	return (hasVideo && videoActive) ? SuspendVerdict::Busy : SuspendVerdict::Ok;
}

} // namespace fiji::model
