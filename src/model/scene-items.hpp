#pragma once

// MODEL layer: the scene items of one scene, as the source list sees them. Items are opaque handles; everything
// about them is asked of a SceneItemsPort (implemented over libobs by obs::ObsSceneItems), which also forwards the
// items' changes as signals. QtCore only.

#include <QObject>
#include <QString>
#include <QVector>

namespace fiji::model {

using SceneItem = quintptr; // 0: none

struct SceneItemInfo {
	QString name;
	QString sourceType; // the source's type id ("scene", "group", "image_source", ...)
	bool visible = false;
	bool locked = false;
	bool selected = false;
	bool group = false;
	bool collapsed = false;  // a group shown closed
	bool inSubScene = false; // inside a group, not directly in the shown scene
	int colorPreset = 0;     // OBS's item colour: 0 none, 1 custom (color), 2.. a preset
	QString color;
};

class SceneItemsPort : public QObject {
	Q_OBJECT

public:
	enum class RenameResult { Renamed, Empty, Same, Exists };

	using QObject::QObject;

	// The shown scene's items, top first; an open group's items follow it.
	virtual QVector<SceneItem> items() = 0;
	// An open group's items, top first.
	virtual QVector<SceneItem> groupItems(SceneItem group) = 0;
	virtual SceneItemInfo info(SceneItem item) = 0;
	// The group holding `item` in the shown scene, or 0.
	virtual SceneItem groupOf(SceneItem item) = 0;
	// Whether `item` sits in `group`'s own scene (it is one of the group's items).
	virtual bool inGroup(SceneItem item, SceneItem group) = 0;

	virtual void setVisible(SceneItem item, bool visible) = 0;
	virtual void setLocked(SceneItem item, bool locked) = 0;
	virtual void setCollapsed(SceneItem group, bool collapsed) = 0;
	virtual void select(SceneItem item, bool selected) = 0;
	virtual RenameResult rename(SceneItem item, const QString &name) = 0;
	virtual void openProperties(SceneItem item) = 0;

	virtual QString newGroupName() = 0;
	virtual SceneItem addGroup(const QString &name) = 0;
	// Puts `items` (bottom first) into a new group; returns it, or 0.
	virtual SceneItem groupInto(const QVector<SceneItem> &items, const QString &name) = 0;
	virtual void ungroup(SceneItem group) = 0;
	// Makes the scene follow the list's order after a drag. Items first..last move into `dropGroup` unless groups
	// were dragged.
	virtual void applyOrder(const QVector<SceneItem> &items, SceneItem dropGroup, bool groupsMoved, int first,
				int last) = 0;

	// The item under the mouse, which the preview outlines; 0 for none.
	virtual void hover(SceneItem item) = 0;
	// Starts / stops forwarding one item's changes (its row widget lives that long).
	virtual void watch(SceneItem item) = 0;
	virtual void unwatch(SceneItem item) = 0;

signals:
	void visibleChanged(fiji::model::SceneItem item, bool visible);
	void lockedChanged(fiji::model::SceneItem item, bool locked);
	void selectedChanged(fiji::model::SceneItem item, bool selected);
	void renamed(fiji::model::SceneItem item, const QString &name);
	void removed(fiji::model::SceneItem item);       // taken out of its scene
	void gone(fiji::model::SceneItem item);          // its scene went away: forget it
	void sourceRemoved(fiji::model::SceneItem item); // its source was deleted: the list needs a refresh
	void groupReordered();
	void collectionCleared(); // the scene collection is being unloaded
	void exiting();
};

} // namespace fiji::model
