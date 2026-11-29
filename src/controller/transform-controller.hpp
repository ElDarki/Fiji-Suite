#pragma once

// CONTROLLER layer: what the Transform dock does with the selected scene item, passed to obs::ItemTransformer.

#include "../model/item-transform.hpp"

#include <QObject>

namespace fiji::obs {
class ItemTransformer;
}

namespace fiji::controller {

class TransformController : public QObject {
	Q_OBJECT

public:
	explicit TransformController(obs::ItemTransformer &item, QObject *parent = nullptr);

	bool hasItem() const;
	bool locked() const;
	QString title() const;
	model::ItemTransform read() const;
	QList<model::TransitionType> transitionTypes() const;

	void apply(const model::ItemTransform &controls);
	void applyCrop(int left, int right, int top, int bottom);
	model::ItemTransform realigned(const model::ItemTransform &controls, int alignIndex) const;
	model::ItemTransform rebounded(const model::ItemTransform &controls, model::Bounds bounds) const;
	void setTransition(bool show, const QString &typeId);
	void setTransitionDuration(bool show, int ms);
	void openTransitionProperties(bool show);

	void copy();
	bool canPaste() const;
	void paste();
	void reset();
	void rotate(float degrees);
	void flip(bool horizontal);
	void fitToScreen(bool stretch);
	void center(bool horizontally, bool vertically);

signals:
	void itemChanged();
	void transformChanged();
	void lockChanged(bool locked);
	void pasteAvailable(bool available);

private:
	obs::ItemTransformer &item_;
};

} // namespace fiji::controller
