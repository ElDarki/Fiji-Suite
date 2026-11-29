#pragma once

// MODEL layer: a scene item's transform as the Transform dock edits it (position, size, rotation, alignment,
// bounds, crop, show/hide transitions), and the rules of its controls. Plain data; Qt Core only.

#include "transitions.hpp" // TransitionType

#include <QList>
#include <QString>
#include <QStringList>

namespace fiji::model {

// OBS's alignment bits (obs-defs.h).
constexpr unsigned AlignCenter = 0, AlignLeft = 1, AlignRight = 2, AlignTop = 4, AlignBottom = 8;

// The nine alignment buttons, row by row from the top left, and back.
unsigned alignmentAt(int index);
int indexOfAlignment(unsigned alignment); // 0 when it is none of the nine
// Where an alignment sits within a box: 0 (left/top), 0.5 (centre), 1 (right/bottom).
struct Ratio {
	double x = 0.5, y = 0.5;
};
Ratio alignmentRatio(unsigned alignment);

// OBS's bounds types (obs_bounds_type), in its order; the dock lists them in this order too.
enum class Bounds { None = 0, Stretch, ScaleInner, ScaleOuter, ScaleToWidth, ScaleToHeight, MaxOnly };
QStringList boundsLocaleKeys(); // OBS's labels for them, in the same order
struct BoundsControls {
	bool alignment = false, size = false, cropToBounds = false;
};
BoundsControls boundsControls(Bounds type);

struct ItemTransform {
	double posX = 0, posY = 0, rotation = 0;
	double width = 0, height = 0; // the scaled size
	bool sizeKnown = true;        // the source has a size (else size cannot be set)
	int alignIndex = 0;
	Bounds bounds = Bounds::None;
	int boundsAlignIndex = 4;
	double boundsWidth = 0, boundsHeight = 0;
	bool cropToBounds = false;
	int cropLeft = 0, cropRight = 0, cropTop = 0, cropBottom = 0;
	QString showTransition, hideTransition; // transition type ids, empty: none
	int showDuration = 300, hideDuration = 300;
};

} // namespace fiji::model
