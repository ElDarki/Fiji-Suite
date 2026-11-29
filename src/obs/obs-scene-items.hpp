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

namespace fiji::obs {

class ObsSceneItems : public model::SceneItemsPort {
	Q_OBJECT

public:
	// `scene` gives the shown scene; `selectMutex`/`hovered` are the preview's hovered items (may be null).
	ObsSceneItems(std::function<obs_scene *()> scene, std::mutex *selectMutex,
		      std::vector<obs_scene_item *> *hovered, QObject *parent = nullptr);
	~ObsSceneItems() override;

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
	void hover(model::SceneItem item) override;
	void watch(model::SceneItem item) override;
	void unwatch(model::SceneItem item) override;

private:
	struct Impl;
	std::unique_ptr<Impl> d;
};

} // namespace fiji::obs
