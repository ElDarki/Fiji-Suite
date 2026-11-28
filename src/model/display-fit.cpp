#include "display-fit.hpp"

namespace fiji::model {

void scaleAndCenter(int baseCX, int baseCY, int windowCX, int windowCY, int &x, int &y, float &scale)
{
	int newCX, newCY;
	const double windowAspect = double(windowCX) / double(windowCY);
	const double baseAspect = double(baseCX) / double(baseCY);

	if (windowAspect > baseAspect) {
		scale = float(windowCY) / float(baseCY);
		newCX = int(double(windowCY) * baseAspect);
		newCY = windowCY;
	} else {
		scale = float(windowCX) / float(baseCX);
		newCX = windowCX;
		newCY = int(float(windowCX) / baseAspect);
	}

	x = windowCX / 2 - newCX / 2;
	y = windowCY / 2 - newCY / 2;
}

void centerAtScale(int baseCX, int baseCY, int windowCX, int windowCY, int &x, int &y, float scale)
{
	x = (int)((float(windowCX) - float(baseCX) * scale) / 2.0f);
	y = (int)((float(windowCY) - float(baseCY) * scale) / 2.0f);
}

} // namespace fiji::model
