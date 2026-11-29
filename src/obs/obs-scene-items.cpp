#include "obs-scene-items.hpp"

#include <obs-frontend-api.h>
#include <obs.hpp>

#include <QHash>
#include <QPointer>
#include <QMetaObject>

#include <map>

namespace fiji::obs {

using model::SceneItem;

namespace {

bool enumItem(obs_scene_t *, obs_sceneitem_t *item, void *ptr)
{
	auto &items = *static_cast<QVector<SceneItem> *>(ptr);
	obs_source_t *src = obs_sceneitem_get_source(item);
	if (obs_source_removed(src)) {
		return true;
	}
	if (obs_sceneitem_is_group(item)) {
		OBSDataAutoRelease data = obs_sceneitem_get_private_settings(item);
		if (!obs_data_get_bool(data, "collapsed")) {
			obs_scene_enum_items(obs_sceneitem_group_get_scene(item), enumItem, &items);
		}
	}
	items.insert(0, ObsSceneItems::handle(item));
	return true;
}

} // namespace

// One watched item: a reference that keeps it alive, and its signal connections (as OBS's source list makes them).
struct Watch {
	ObsSceneItems *port = nullptr;
	OBSSceneItem item;
	std::vector<OBSSignal> connections;
};

struct ObsSceneItems::Impl {
	std::function<obs_scene_t *()> scene;
	std::mutex *selectMutex = nullptr;
	std::vector<obs_sceneitem_t *> *hovered = nullptr;
	std::map<SceneItem, std::unique_ptr<Watch>> watches;
};

static void frontendEvent(enum obs_frontend_event event, void *data)
{
	auto port = static_cast<ObsSceneItems *>(data);
	if (event == OBS_FRONTEND_EVENT_EXIT || event == OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN) {
		emit port->exiting();
	} else if (event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP) {
		emit port->collectionCleared();
	}
}

ObsSceneItems::ObsSceneItems(std::function<obs_scene *()> scene, std::mutex *selectMutex,
			     std::vector<obs_scene_item *> *hovered, QObject *parent)
	: SceneItemsPort(parent),
	  d(std::make_unique<Impl>())
{
	d->scene = std::move(scene);
	d->selectMutex = selectMutex;
	d->hovered = hovered;
	obs_frontend_add_event_callback(frontendEvent, this);
}

ObsSceneItems::~ObsSceneItems()
{
	obs_frontend_remove_event_callback(frontendEvent, this);
	d->watches.clear();
}

QVector<SceneItem> ObsSceneItems::items()
{
	QVector<SceneItem> list;
	if (obs_scene_t *scene = d->scene ? d->scene() : nullptr) {
		obs_scene_enum_items(scene, enumItem, &list);
	}
	return list;
}

QVector<SceneItem> ObsSceneItems::groupItems(SceneItem group)
{
	QVector<SceneItem> list;
	if (group) {
		obs_scene_enum_items(obs_sceneitem_group_get_scene(item(group)), enumItem, &list);
	}
	return list;
}

model::SceneItemInfo ObsSceneItems::info(SceneItem handle)
{
	model::SceneItemInfo info;
	obs_sceneitem_t *si = item(handle);
	if (!si) {
		return info;
	}
	obs_source_t *source = obs_sceneitem_get_source(si);
	info.name = QString::fromUtf8(obs_source_get_name(source));
	info.sourceType = QString::fromUtf8(obs_source_get_id(source));
	info.visible = obs_sceneitem_visible(si);
	info.locked = obs_sceneitem_locked(si);
	info.selected = obs_sceneitem_selected(si);
	info.group = obs_sceneitem_is_group(si);
	OBSDataAutoRelease priv = obs_sceneitem_get_private_settings(si);
	info.collapsed = info.group && obs_data_get_bool(priv, "collapsed");
	info.colorPreset = int(obs_data_get_int(priv, "color-preset"));
	info.color = QString::fromUtf8(obs_data_get_string(priv, "color"));
	info.inSubScene = obs_sceneitem_get_scene(si) != (d->scene ? d->scene() : nullptr);
	return info;
}

SceneItem ObsSceneItems::groupOf(SceneItem handle)
{
	obs_scene_t *scene = d->scene ? d->scene() : nullptr;
	return handle && scene ? ObsSceneItems::handle(obs_sceneitem_get_group(scene, item(handle))) : 0;
}

bool ObsSceneItems::inGroup(SceneItem handle, SceneItem group)
{
	return handle && group && obs_sceneitem_get_scene(item(handle)) == obs_sceneitem_group_get_scene(item(group));
}

void ObsSceneItems::setVisible(SceneItem handle, bool visible)
{
	obs_sceneitem_set_visible(item(handle), visible);
}

void ObsSceneItems::setLocked(SceneItem handle, bool locked)
{
	obs_sceneitem_set_locked(item(handle), locked);
}

void ObsSceneItems::setCollapsed(SceneItem group, bool collapsed)
{
	OBSDataAutoRelease priv = obs_sceneitem_get_private_settings(item(group));
	obs_data_set_bool(priv, "collapsed", collapsed);
}

void ObsSceneItems::select(SceneItem handle, bool selected)
{
	obs_sceneitem_select(item(handle), selected);
}

model::SceneItemsPort::RenameResult ObsSceneItems::rename(SceneItem handle, const QString &name)
{
	const std::string newName = name.toUtf8().constData();
	if (newName.empty()) {
		return RenameResult::Empty;
	}
	obs_source_t *source = obs_sceneitem_get_source(item(handle));
	if (newName == obs_source_get_name(source)) {
		return RenameResult::Same;
	}
	obs_canvas_t *canvas = (obs_source_get_output_flags(source) & OBS_SOURCE_REQUIRES_CANVAS) ? obs_source_get_canvas(source)
												  : nullptr;
	OBSSourceAutoRelease existing = canvas ? obs_canvas_get_source_by_name(canvas, newName.c_str())
					       : obs_get_source_by_name(newName.c_str());
	obs_canvas_release(canvas);
	if (existing) {
		return RenameResult::Exists;
	}
	obs_source_set_name(source, newName.c_str());
	return RenameResult::Renamed;
}

void ObsSceneItems::openProperties(SceneItem handle)
{
	if (obs_source_t *source = handle ? obs_sceneitem_get_source(item(handle)) : nullptr) {
		obs_frontend_open_source_properties(source);
	}
}

QString ObsSceneItems::newGroupName()
{
	QString name = QString::fromUtf8(obs_frontend_get_locale_string("Group"));
	int i = 2;
	for (;;) {
		OBSSourceAutoRelease group = obs_get_source_by_name(name.toUtf8().constData());
		if (!group) {
			break;
		}
		name = QString::fromUtf8(obs_frontend_get_locale_string("Basic.Main.Group")).arg(QString::number(i++));
	}
	return name;
}

SceneItem ObsSceneItems::addGroup(const QString &name)
{
	obs_scene_t *scene = d->scene ? d->scene() : nullptr;
	return scene ? handle(obs_scene_add_group(scene, name.toUtf8().constData())) : 0;
}

SceneItem ObsSceneItems::groupInto(const QVector<SceneItem> &list, const QString &name)
{
	obs_scene_t *scene = d->scene ? d->scene() : nullptr;
	if (!scene || list.isEmpty()) {
		return 0;
	}
	QVector<obs_sceneitem_t *> order;
	for (auto h : list) {
		order << item(h);
	}
	obs_sceneitem_t *group = obs_scene_insert_group(scene, name.toUtf8().constData(), order.data(), order.size());
	if (!group) {
		return 0;
	}
	for (obs_sceneitem_t *si : order) {
		obs_sceneitem_select(si, false);
	}
	return handle(group);
}

void ObsSceneItems::ungroup(SceneItem group)
{
	obs_sceneitem_group_ungroup(item(group));
}

void ObsSceneItems::applyOrder(const QVector<SceneItem> &list, SceneItem dropGroupHandle, bool hasGroups, int firstIdx,
			       int lastIdx)
{
	obs_scene_t *scene = d->scene ? d->scene() : nullptr;
	if (!scene) {
		return;
	}
	obs_sceneitem_t *dropGroup = item(dropGroupHandle);
	QVector<struct obs_sceneitem_order_info> orderList;
	obs_sceneitem_t *lastGroup = nullptr;
	int insertCollapsedIdx = 0;

	auto insertCollapsed = [&](obs_sceneitem_t *si) {
		struct obs_sceneitem_order_info info;
		info.group = lastGroup;
		info.item = si;
		orderList.insert(insertCollapsedIdx++, info);
	};
	using insertCollapsed_t = decltype(insertCollapsed);
	auto preInsertCollapsed = [](obs_scene_t *, obs_sceneitem_t *si, void *param) {
		(*static_cast<insertCollapsed_t *>(param))(si);
		return true;
	};
	auto insertLastGroup = [&]() {
		OBSDataAutoRelease private_settings = obs_sceneitem_get_private_settings(lastGroup);
		if (obs_data_get_bool(private_settings, "collapsed")) {
			insertCollapsedIdx = 0;
			obs_sceneitem_group_enum_items(lastGroup, preInsertCollapsed, &insertCollapsed);
		}
		struct obs_sceneitem_order_info info;
		info.group = nullptr;
		info.item = lastGroup;
		orderList.insert(0, info);
	};
	auto updateScene = [&]() {
		struct obs_sceneitem_order_info info;
		for (int i = 0; i < list.size(); i++) {
			obs_sceneitem_t *si = item(list[i]);
			obs_sceneitem_t *group;
			if (obs_sceneitem_is_group(si)) {
				if (lastGroup) {
					insertLastGroup();
				}
				lastGroup = si;
				continue;
			}
			if (!hasGroups && i >= firstIdx && i <= lastIdx) {
				group = dropGroup;
			} else {
				group = obs_sceneitem_get_group(scene, si);
			}
			if (lastGroup && lastGroup != group) {
				insertLastGroup();
			}
			lastGroup = group;
			info.group = group;
			info.item = si;
			orderList.insert(0, info);
		}
		if (lastGroup) {
			insertLastGroup();
		}
		obs_scene_reorder_items2(scene, orderList.data(), orderList.size());
	};
	using updateScene_t = decltype(updateScene);
	auto preUpdateScene = [](void *data, obs_scene_t *) { (*static_cast<updateScene_t *>(data))(); };
	obs_scene_atomic_update(scene, preUpdateScene, &updateScene);
}

void ObsSceneItems::hover(SceneItem handle)
{
	if (!d->selectMutex || !d->hovered) {
		return;
	}
	std::lock_guard<std::mutex> lock(*d->selectMutex);
	d->hovered->clear();
	if (handle) {
		d->hovered->push_back(item(handle));
	}
}

// ---- watching items (OBS calls these on its own threads; the port's signals go out on the UI thread) ----------
static void post(Watch *w, std::function<void(ObsSceneItems *, SceneItem)> emitIt)
{
	QPointer<ObsSceneItems> port(w->port);
	const SceneItem h = ObsSceneItems::handle(w->item);
	QMetaObject::invokeMethod(
		w->port,
		[port, h, emitIt] {
			if (port) {
				emitIt(port.data(), h);
			}
		},
		Qt::QueuedConnection);
}

static bool isMine(Watch *w, calldata_t *cd)
{
	return static_cast<obs_sceneitem_t *>(calldata_ptr(cd, "item")) == w->item.Get();
}

static void onSceneRemoved(void *data, calldata_t *)
{
	post(static_cast<Watch *>(data), [](ObsSceneItems *p, SceneItem h) { emit p->gone(h); });
}

static void onItemRemoved(void *data, calldata_t *cd)
{
	auto w = static_cast<Watch *>(data);
	if (!isMine(w, cd)) {
		return;
	}
	obs_scene_t *scene = static_cast<obs_scene_t *>(calldata_ptr(cd, "scene"));
	obs_source_t *sceneSource = obs_scene_get_source(scene);
	obs_source_t *itemSource = obs_sceneitem_get_source(w->item);
	blog(LOG_INFO, "User Removed source '%s' (%s) from scene '%s'", obs_source_get_name(itemSource),
	     obs_source_get_id(itemSource), sceneSource ? obs_source_get_name(sceneSource) : "");
	post(w, [](ObsSceneItems *p, SceneItem h) {
		emit p->removed(h);
		obs_frontend_save();
	});
}

static void onItemVisible(void *data, calldata_t *cd)
{
	auto w = static_cast<Watch *>(data);
	if (isMine(w, cd)) {
		const bool visible = calldata_bool(cd, "visible");
		post(w, [visible](ObsSceneItems *p, SceneItem h) { emit p->visibleChanged(h, visible); });
	}
}

static void onItemLocked(void *data, calldata_t *cd)
{
	auto w = static_cast<Watch *>(data);
	if (isMine(w, cd)) {
		const bool locked = calldata_bool(cd, "locked");
		post(w, [locked](ObsSceneItems *p, SceneItem h) { emit p->lockedChanged(h, locked); });
	}
}

static void onItemSelect(void *data, calldata_t *cd)
{
	auto w = static_cast<Watch *>(data);
	if (isMine(w, cd)) {
		post(w, [](ObsSceneItems *p, SceneItem h) { emit p->selectedChanged(h, true); });
	}
}

static void onItemDeselect(void *data, calldata_t *cd)
{
	auto w = static_cast<Watch *>(data);
	if (isMine(w, cd)) {
		post(w, [](ObsSceneItems *p, SceneItem h) { emit p->selectedChanged(h, false); });
	}
}

static void onGroupReordered(void *data, calldata_t *)
{
	post(static_cast<Watch *>(data), [](ObsSceneItems *p, SceneItem) { emit p->groupReordered(); });
}

static void onSourceRenamed(void *data, calldata_t *cd)
{
	const QString name = QString::fromUtf8(calldata_string(cd, "new_name"));
	post(static_cast<Watch *>(data), [name](ObsSceneItems *p, SceneItem h) { emit p->renamed(h, name); });
}

static void onSourceRemoved(void *data, calldata_t *)
{
	post(static_cast<Watch *>(data), [](ObsSceneItems *p, SceneItem h) { emit p->sourceRemoved(h); });
}

void ObsSceneItems::watch(SceneItem handle)
{
	if (!handle) {
		return;
	}
	auto w = std::make_unique<Watch>();
	w->port = this;
	w->item = item(handle);
	obs_scene_t *scene = obs_sceneitem_get_scene(w->item);
	signal_handler_t *signal = obs_source_get_signal_handler(obs_scene_get_source(scene));
	w->connections.emplace_back(signal, "remove", onSceneRemoved, w.get());
	w->connections.emplace_back(signal, "item_remove", onItemRemoved, w.get());
	w->connections.emplace_back(signal, "item_visible", onItemVisible, w.get());
	w->connections.emplace_back(signal, "item_locked", onItemLocked, w.get());
	w->connections.emplace_back(signal, "item_select", onItemSelect, w.get());
	w->connections.emplace_back(signal, "item_deselect", onItemDeselect, w.get());
	obs_source_t *source = obs_sceneitem_get_source(w->item);
	if (obs_sceneitem_is_group(w->item)) {
		w->connections.emplace_back(obs_source_get_signal_handler(source), "reorder", onGroupReordered, w.get());
	}
	signal = obs_source_get_signal_handler(source);
	w->connections.emplace_back(signal, "rename", onSourceRenamed, w.get());
	w->connections.emplace_back(signal, "remove", onSourceRemoved, w.get());
	d->watches[handle] = std::move(w);
}

void ObsSceneItems::unwatch(SceneItem handle)
{
	d->watches.erase(handle);
}

} // namespace fiji::obs
