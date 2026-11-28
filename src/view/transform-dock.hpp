#pragma once

// VIEW layer: the Transform dock. Position, size, rotation, alignment, bounds, crop and the show/hide transitions
// of the selected scene item, and a toolbar of quick actions, all through the controller.

#include "../model/item-transform.hpp"
#include "widgets/alignment-selector.hpp"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFrame>
#include <QLabel>
#include <QSpinBox>

namespace fiji::controller {
class TransformController;
}

namespace fiji::view {

class TransformDock : public QFrame {
	Q_OBJECT

public:
	explicit TransformDock(controller::TransformController &controller, QWidget *parent = nullptr);

private:
	void onItemChanged();
	void refreshControls();
	void onAlignChanged(int index);
	void onBoundsType(int index);
	void onControlChanged();
	void onCropChanged();
	model::ItemTransform controls() const;
	void showPositionAndSize(const model::ItemTransform &t);

	controller::TransformController &controller_;
	bool ignoreItemChange = false;

	QWidget *transformWidget;
	QLabel *sourceLabel;
	QDoubleSpinBox *positionX;
	QDoubleSpinBox *positionY;
	QDoubleSpinBox *sizeX;
	QDoubleSpinBox *sizeY;
	QDoubleSpinBox *rotation;
	AlignmentSelector *positionAlignment;
	QComboBox *boundsType;
	AlignmentSelector *boundsAlignment;
	QDoubleSpinBox *boundsWidth;
	QDoubleSpinBox *boundsHeight;
	QCheckBox *cropToBounds;
	QSpinBox *cropLeft;
	QSpinBox *cropRight;
	QSpinBox *cropTop;
	QSpinBox *cropBottom;
	QComboBox *showTransition;
	QSpinBox *showTransitionDuration;
	QComboBox *hideTransition;
	QSpinBox *hideTransitionDuration;
	QAction *pasteAction = nullptr;
};

} // namespace fiji::view
