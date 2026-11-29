#pragma once

// OBS adapter: model::SceneItemsPort over one scene of libobs (the scene a canvas or the Sources dock shows). It
// forwards each watched item's signals to the UI thread, logs and saves when an item is removed, and outlines the
// hovered item in the canvas preview. Free of obs.h.

#include "../model/scene-items.hpp"

#include <functional>
#include <memory>
#include <mutex>
#include <vector>

struct obs_scene;
struct obs_scene_item;
struct obs_weak_source;
struct obs_source;

namespace fiji::obs {

class ObsSceneItems : public model::SceneItemsPort {
	Q_OBJECT

public:
	// `scene` gives the shown scene; `selectMutex`/`hovered` are the preview's hovered items (may be null).
	ObsSceneItems(std::function<obs_scene *()> scene, std::mutex *selectMutex,
		      std::vector<obs_scene_item *> *hovered, QObject *parent = nullptr);
	~ObsSceneItems() override;

	// What the dock shows besides the scene (a canvas's program or transition): the Add menu also refuses sources
	// that contain it.
	void setShownSource(std::function<obs_weak_source *()> shown);
	// For a list that follows a scene of its own (the Sources dock): shows `scene` and forwards its item_add,
	// reorder and refresh signals. The constructor's scene function is then ignored.
	void followScene(obs_source *scene);

	static model::SceneItem handle(obs_scene_item *item) { return model::SceneItem(item); }
	static obs_scene_item *item(model::SceneItem handle) { return reinterpret_cast<obs_scene_item *>(handle); }

	QVector<model::SceneItem> items() override;
	QVector<model::SceneItem> groupItems(model::SceneItem group) override;
	model::SceneItemInfo info(model::SceneItem item) override;
	model::SceneItem groupOf(model::SceneItem item) override;
	bool inGroup(model::SceneItem item, model::SceneItem group) override;
	void setVisible(model::SceneItem item, bool visible) override;
	void setLocked(model::SceneItem item, bool locked) override;
	void setCollapsed(model::SceneItem group, bool collapsed) override;
	void select(model::SceneItem item, bool selected) override;
	RenameResult rename(model::SceneItem item, const QString &name) override;
	void openProperties(model::SceneItem item) override;
	QString newGroupName() override;
	model::SceneItem addGroup(const QString &name) override;
	model::SceneItem groupInto(const QVector<model::SceneItem> &items, const QString &name) override;
	void ungroup(model::SceneItem group) override;
	void applyOrder(const QVector<model::SceneItem> &items, model::SceneItem dropGroup, bool groupsMoved, int first,
			int last) override;
	QVector<model::SourceType> sourceTypes() override;
	bool requiresCanvas(const QString &typeId) override;
	model::ExistingSources existingSources(const QString &typeId) override;
	void addExisting(const QString &uuid) override;
	void addNew(const QString &typeId) override;
	QVector<model::SceneItem> selectedItems() override;
	model::SceneItem topSelectedItem() override;
	void removeItems(const QVector<model::SceneItem> &items) override;
	void setOrder(model::SceneItem item, Order order) override;
	void editTransform(model::SceneItem item) override;
	void transform(model::SceneItem item, Transform transform) override;
	model::ItemMenuState menuState(model::SceneItem item) override;
	void setScaleFilter(model::SceneItem item, int filter) override;
	void setBlendingMode(model::SceneItem item, int mode) override;
	void setBlendingMethod(model::SceneItem item, int method) override;
	QVector<model::TransitionType> transitionTypes() override;
	void setItemTransition(model::SceneItem item, bool show, const QString &typeId) override;
	void setItemTransitionDuration(model::SceneItem item, bool show, int ms) override;
	void openItemTransitionProperties(model::SceneItem item, bool show) override;
	void screenshot(model::SceneItem item) override;
	void openFilters(model::SceneItem item) override;
	void setColor(model::SceneItem item, int preset, const QString &color) override;
	void selectOnly(model::SceneItem item) override;
	void openObsProjector(model::SceneItem item, int monitor) override;
	bool canCopyItems() override;
	void copyItem(model::SceneItem item) override;
	bool canPaste(bool duplicate) override;
	void paste(bool duplicate) override;
	void copyProperties(model::SceneItem item) override;
	bool canPasteProperties(model::SceneItem item) override;
	void pasteProperties(model::SceneItem item) override;
	void copyTransform(model::SceneItem item) override;
	bool hasCopiedTransform() override;
	void pasteTransform(model::SceneItem item) override;
	void copyFilters(model::SceneItem item) override;
	bool hasCopiedFilters() override;
	void pasteFilters(model::SceneItem item) override;
	void hover(model::SceneItem item) override;
	void watch(model::SceneItem item) override;
	void unwatch(model::SceneItem item) override;

private:
	struct Impl;
	std::unique_ptr<Impl> d;
};

} // namespace fiji::obs
