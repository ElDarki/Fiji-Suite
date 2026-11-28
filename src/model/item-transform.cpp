#include "item-transform.hpp"

namespace fiji::model {

namespace {
const unsigned kAlignments[] = {AlignTop | AlignLeft,    AlignTop,    AlignTop | AlignRight,
				AlignLeft,               AlignCenter, AlignRight,
				AlignBottom | AlignLeft, AlignBottom, AlignBottom | AlignRight};
} // namespace

unsigned alignmentAt(int index)
{
	return index >= 0 && index < 9 ? kAlignments[index] : AlignTop | AlignLeft;
}

int indexOfAlignment(unsigned alignment)
{
	for (int i = 0; i < 9; i++) {
		if (kAlignments[i] == alignment) {
			return i;
		}
	}
	return 0;
}

Ratio alignmentRatio(unsigned alignment)
{
	Ratio ratio;
	if (alignment & AlignRight) {
		ratio.x = 1.0;
	}
	if (alignment & AlignLeft) {
		ratio.x = 0.0;
	}
	if (alignment & AlignBottom) {
		ratio.y = 1.0;
	}
	if (alignment & AlignTop) {
		ratio.y = 0.0;
	}
	return ratio;
}

QStringList boundsLocaleKeys()
{
	return {"Basic.TransformWindow.BoundsType.None",         "Basic.TransformWindow.BoundsType.Stretch",
		"Basic.TransformWindow.BoundsType.ScaleInner",   "Basic.TransformWindow.BoundsType.ScaleOuter",
		"Basic.TransformWindow.BoundsType.ScaleToWidth", "Basic.TransformWindow.BoundsType.ScaleToHeight",
		"Basic.TransformWindow.BoundsType.MaxOnly"};
}

BoundsControls boundsControls(Bounds type)
{
	BoundsControls c;
	const bool bounded = type != Bounds::None;
	c.alignment = bounded && type != Bounds::Stretch;
	c.size = bounded;
	c.cropToBounds = type == Bounds::ScaleOuter || type == Bounds::ScaleToWidth || type == Bounds::ScaleToHeight;
	return c;
}

} // namespace fiji::model
