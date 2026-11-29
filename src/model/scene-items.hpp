#pragma once

// MODEL layer: the scene items of one scene, as the source list sees them. Items are opaque handles; everything
// about them is asked of a SceneItemsPort (implemented over libobs by obs::ObsSceneItems), which also forwards the
// items' changes as signals. QtCore only.

#include "transitions.hpp"

#include <QObject>
#include <QPair>
#include <QString>
#include <QVector>

namespace fiji::model {

using SceneItem = quintptr; // 0: none

struct SceneItemInfo {
	QString name;
	QString sourceType; // the source's type id ("scene", "group", "image_source", ...)
	QString sourceUuid;
	bool requiresCanvas = false; // a canvas-bound source (a scene): projected by the plugin, not OBS
	bool visible = false;
	bool locked = false;
	bool selected = false;
	bool group = false;
	bool collapsed = false;  // a group shown closed
	bool inSubScene = false; // inside a group, not directly in the shown scene
	int colorPreset = 0;     // OBS's item colour: 0 none, 1 custom (color), 2.. a preset
	QString color;
};

// A source type for the Add menu.
struct SourceType {
	QString id; // unversioned
	QString name;
	bool deprecated = false;
};

// An existing source of one type, offered in the Add menu; disabled when adding it would put a scene inside itself.
struct ExistingSource {
	QString uuid;
	QString name;
	bool enabled = true;
};

// Existing sources under a heading (the canvas they belong to; empty for global sources).
using ExistingSources = QVector<QPair<QString, QVector<ExistingSource>>>;

// What the item menu shows ticked or enabled.
struct ItemMenuState {
	int scaleFilter = 0;    // OBS's obs_scale_type
	int blendingMode = 0;   // OBS's blending type: 0 normal .. 6 darken
	int blendingMethod = 0; // 0 default, 1 sRGB off
	bool configurable = false;
	bool plainSource = false; // not a scene or group: its settings can be copied
	bool hasFilters = false;
	QString showTransition, hideTransition; // type ids; empty: none
	int showDuration = 0, hideDuration = 0;  // ms (OBS's transition duration when the item has none)
	bool showConfigurable = false, hideConfigurable = false;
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

	// ---- the menus (each change that OBS undoes is put on OBS's undo stack) -----------------------------------
	enum class Order { Up, Down, Top, Bottom };
	enum class Transform { Reset, Rotate90CW, Rotate90CCW, Rotate180, FlipH, FlipV, Fit, Stretch, Center, VCenter, HCenter };

	virtual QVector<SourceType> sourceTypes() = 0;
	virtual bool requiresCanvas(const QString &typeId) = 0; // its sources belong to a canvas (scenes do)
	virtual ExistingSources existingSources(const QString &typeId) = 0;
	virtual void addExisting(const QString &uuid) = 0;
	virtual void addNew(const QString &typeId) = 0; // a new source, named after its type; opens its properties
	virtual QVector<SceneItem> selectedItems() = 0; // in the shown scene, groups included
	virtual SceneItem topSelectedItem() = 0;       // the first selected item of the shown scene
	virtual void removeItems(const QVector<SceneItem> &items) = 0;
	virtual void setOrder(SceneItem item, Order order) = 0;
	virtual void editTransform(SceneItem item) = 0; // OBS's transform dialog
	// Reset acts on `item`; the others on the selected items of its scene.
	virtual void transform(SceneItem item, Transform transform) = 0;
	virtual ItemMenuState menuState(SceneItem item) = 0;
	virtual void setScaleFilter(SceneItem item, int filter) = 0;
	virtual void setBlendingMode(SceneItem item, int mode) = 0;
	virtual void setBlendingMethod(SceneItem item, int method) = 0;
	virtual QVector<TransitionType> transitionTypes() = 0;
	// `typeId` empty: none. A new transition opens its properties when it has any.
	virtual void setItemTransition(SceneItem item, bool show, const QString &typeId) = 0;
	virtual void setItemTransitionDuration(SceneItem item, bool show, int ms) = 0;
	virtual void openItemTransitionProperties(SceneItem item, bool show) = 0;
	virtual void screenshot(SceneItem item) = 0;
	virtual void openFilters(SceneItem item) = 0;
	virtual void setColor(SceneItem item, int preset, const QString &color) = 0;
	virtual void selectOnly(SceneItem item) = 0; // and deselects the rest, inside groups too
	virtual void openObsProjector(SceneItem item, int monitor) = 0; // OBS's own source projector

	// Copy and paste; the clipboard is shared by every source list.
	virtual bool canCopyItems() = 0; // OBS 32.2's frontend copy/paste is there
	virtual void copyItem(SceneItem item) = 0;
	virtual bool canPaste(bool duplicate) = 0;
	virtual void paste(bool duplicate) = 0;
	virtual void copyProperties(SceneItem item) = 0;
	virtual bool canPasteProperties(SceneItem item) = 0;
	virtual void pasteProperties(SceneItem item) = 0;
	virtual void copyTransform(SceneItem item) = 0;
	virtual bool hasCopiedTransform() = 0;
	virtual void pasteTransform(SceneItem item) = 0;
	virtual void copyFilters(SceneItem item) = 0;
	virtual bool hasCopiedFilters() = 0;
	virtual void pasteFilters(SceneItem item) = 0;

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
	// the followed scene (ObsSceneItems::followScene) changing
	void sceneChanged();
	void itemAdded(fiji::model::SceneItem item, bool select); // select: not while undoing
	void sceneReordered();
	void sceneRefreshed();
	void collectionCleared(); // the scene collection is being unloaded
	void exiting();
};

} // namespace fiji::model
