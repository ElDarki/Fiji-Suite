#include "transform-controller.hpp"

#include "../obs/item-transformer.hpp"

namespace fiji::controller {

TransformController::TransformController(obs::ItemTransformer &item, QObject *parent) : QObject(parent), item_(item)
{
	connect(&item_, &obs::ItemTransformer::itemChanged, this, &TransformController::itemChanged);
	connect(&item_, &obs::ItemTransformer::transformChanged, this, &TransformController::transformChanged);
	connect(&item_, &obs::ItemTransformer::lockChanged, this, &TransformController::lockChanged);
	connect(&item_, &obs::ItemTransformer::pasteAvailable, this, &TransformController::pasteAvailable);
}

bool TransformController::hasItem() const
{
	return item_.hasItem();
}

bool TransformController::locked() const
{
	return item_.locked();
}

QString TransformController::title() const
{
	return item_.title();
}

model::ItemTransform TransformController::read() const
{
	return item_.read();
}

QList<model::TransitionType> TransformController::transitionTypes() const
{
	return item_.transitionTypes();
}

void TransformController::apply(const model::ItemTransform &controls)
{
	item_.apply(controls);
}

void TransformController::applyCrop(int left, int right, int top, int bottom)
{
	item_.applyCrop(left, right, top, bottom);
}

model::ItemTransform TransformController::realigned(const model::ItemTransform &controls, int alignIndex) const
{
	return item_.realigned(controls, alignIndex);
}

model::ItemTransform TransformController::rebounded(const model::ItemTransform &controls, model::Bounds bounds) const
{
	return item_.rebounded(controls, bounds);
}

void TransformController::setTransition(bool show, const QString &typeId)
{
	item_.setTransition(show, typeId);
}

void TransformController::setTransitionDuration(bool show, int ms)
{
	item_.setTransitionDuration(show, ms);
}

void TransformController::openTransitionProperties(bool show)
{
	item_.openTransitionProperties(show);
}

void TransformController::copy()
{
	item_.copy();
}

bool TransformController::canPaste() const
{
	return item_.canPaste();
}

void TransformController::paste()
{
	item_.paste();
}

void TransformController::reset()
{
	item_.reset();
}

void TransformController::rotate(float degrees)
{
	item_.rotate(degrees);
}

void TransformController::flip(bool horizontal)
{
	item_.flip(horizontal);
}

void TransformController::fitToScreen(bool stretch)
{
	item_.fitToScreen(stretch);
}

void TransformController::center(bool horizontally, bool vertically)
{
	item_.center(horizontally, vertically);
}

} // namespace fiji::controller
