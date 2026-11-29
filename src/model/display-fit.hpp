#pragma once

// MODEL layer: fitting a canvas into a preview (as OBS does): the largest scale that fits, centred.
// Plain arithmetic, no Qt.

namespace fiji::model {

// The scale that fits baseCX x baseCY inside windowCX x windowCY, and the top-left corner that centres it.
void scaleAndCenter(int baseCX, int baseCY, int windowCX, int windowCY, int &x, int &y, float &scale);
// The top-left corner that centres baseCX x baseCY at a given scale.
void centerAtScale(int baseCX, int baseCY, int windowCX, int windowCY, int &x, int &y, float scale);

} // namespace fiji::model
