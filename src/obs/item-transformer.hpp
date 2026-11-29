#pragma once

// OBS adapter: the scene item the Transform dock edits. Reads its transform into a model::ItemTransform, applies
// the dock's edits, and runs the toolbar's actions (copy/paste, reset, rotate, flip, fit, stretch, centre) with
// OBS's undo. The app tells it which item is selected (obs::SceneSelection). UI thread; free of obs.h.

#include "../model/item-transform.hpp"

#include <QObject>
#include <functional>
#include <memory>

struct obs_source;
struct obs_scene_item;

namespace fiji::obs {

class ItemTransformer : public QObject {
	Q_OBJECT

public:
	explicit ItemTransformer(QObject *parent = nullptr);
	~ItemTransformer() override;

	std::function<void(obs_source *)> openProperties; // shows a transition's settings (the Properties dock)

	// From the selection.
	void setItem(obs_scene_item *item); // null: none
	void unsetItem(obs_scene_item *item);
	void itemTransformed(obs_scene_item *item);
	void itemLocked(obs_scene_item *item);

	bool hasItem() const;
	bool locked() const;
	QString title() const; // "Canvas → Scene → Source"
	model::ItemTransform read() const;
	QList<model::TransitionType> transitionTypes() const;

	void apply(const model::ItemTransform &controls); // position, size, rotation, alignment, bounds
	void applyCrop(int left, int right, int top, int bottom);
	// The controls after picking another alignment: the position moves so the item stays where it is.
	model::ItemTransform realigned(const model::ItemTransform &controls, int alignIndex) const;
	// The controls after picking another bounds type (sizes and position carried over, as OBS does).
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
	void itemChanged();      // another item, or none
	void transformChanged(); // the item moved (not by apply)
	void lockChanged(bool locked);
	void pasteAvailable(bool available);

private:
	struct Impl;
	std::unique_ptr<Impl> d;
};

} // namespace fiji::obs
