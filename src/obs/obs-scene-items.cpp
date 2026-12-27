#include "obs-scene-items.hpp"
#include "canvas-editor.hpp"
#include "scene-undo.hpp"

#include <util/platform.h>

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <obs.hpp>

#include <QHash>
#include <QPointer>
#include <QMetaObject>

#include <map>
#include <string>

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
	std::function<obs_weak_source_t *()> shown;
	OBSWeakSource followed;
	std::vector<OBSSignal> followSignals;
	bool following = false;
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
	d->followSignals.clear();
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
	info.sourceUuid = QString::fromUtf8(obs_source_get_uuid(source));
	info.requiresCanvas = (obs_source_get_output_flags(source) & OBS_SOURCE_REQUIRES_CANVAS) != 0;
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

// The followed scene's own signals (OBS calls them on its threads).
static void followedItemAdded(void *data, calldata_t *cd)
{
	QPointer<ObsSceneItems> port(static_cast<ObsSceneItems *>(data));
	OBSSceneItem added = static_cast<obs_sceneitem_t *>(calldata_ptr(cd, "item"));
	const bool select = !undoingScene();
	QMetaObject::invokeMethod(
		port.data(),
		[port, added, select] {
			if (port)
				emit port->itemAdded(ObsSceneItems::handle(added), select);
		},
		Qt::QueuedConnection);
}

static void followedReordered(void *data, calldata_t *)
{
	QPointer<ObsSceneItems> port(static_cast<ObsSceneItems *>(data));
	QMetaObject::invokeMethod(
		port.data(),
		[port] {
			if (port)
				emit port->sceneReordered();
		},
		Qt::QueuedConnection);
}

static void followedRefreshed(void *data, calldata_t *)
{
	QPointer<ObsSceneItems> port(static_cast<ObsSceneItems *>(data));
	QMetaObject::invokeMethod(
		port.data(),
		[port] {
			if (port)
				emit port->sceneRefreshed();
		},
		Qt::QueuedConnection);
}

void ObsSceneItems::followScene(obs_source_t *scene)
{
	if (d->following && obs_weak_source_references_source(d->followed, scene)) {
		return;
	}
	d->following = true;
	d->followSignals.clear();
	d->followed = OBSGetWeakRef(scene);
	d->scene = [this]() -> obs_scene_t * {
		OBSSource s = OBSGetStrongRef(d->followed);
		return s ? obs_scene_from_source(s) : nullptr; // OBS keeps the scene alive while it exists
	};
	if (scene) {
		auto handler = obs_source_get_signal_handler(scene);
		d->followSignals.emplace_back(handler, "item_add", followedItemAdded, this);
		d->followSignals.emplace_back(handler, "reorder", followedReordered, this);
		d->followSignals.emplace_back(handler, "refresh", followedRefreshed, this);
	}
	emit sceneChanged();
}

// Selects `param` and deselects every other item, inside groups too.
static bool selectOnlyOne(obs_scene_t *, obs_sceneitem_t *each, void *param)
{
	if (obs_sceneitem_is_group(each)) {
		obs_sceneitem_group_enum_items(each, selectOnlyOne, param);
	}
	obs_sceneitem_select(each, each == static_cast<obs_sceneitem_t *>(param));
	return true;
}

void ObsSceneItems::selectOnly(SceneItem handle)
{
	obs_sceneitem_t *si = item(handle);
	obs_scene_t *scene = si ? obs_sceneitem_get_scene(si) : nullptr;
	if (scene) {
		obs_scene_enum_items(scene, selectOnlyOne, si);
	}
}

void ObsSceneItems::openObsProjector(SceneItem handle, int monitor)
{
	obs_source_t *source = handle ? obs_sceneitem_get_source(item(handle)) : nullptr;
	if (source) {
		obs_frontend_open_projector("Source", monitor, nullptr, obs_source_get_name(source));
	}
}

void ObsSceneItems::setShownSource(std::function<obs_weak_source *()> shown)
{
	d->shown = std::move(shown);
}

// ---- the menus ------------------------------------------------------------------------------------------------
static QString text(const char *key)
{
	return QString::fromUtf8(obs_frontend_get_locale_string(key));
}

static QString nameOf(obs_sceneitem_t *si)
{
	return QString::fromUtf8(obs_source_get_name(obs_sceneitem_get_source(si)));
}

static QString sceneNameOf(obs_scene_t *scene)
{
	return QString::fromUtf8(obs_source_get_name(obs_scene_get_source(scene)));
}

QVector<model::SourceType> ObsSceneItems::sourceTypes()
{
	QVector<model::SourceType> types;
	const char *unversioned_type;
	const char *type;
	size_t idx = 0;
	while (obs_enum_input_types2(idx++, &type, &unversioned_type)) {
		const char *name = obs_source_get_display_name(type);
		if (!name) {
			continue;
		}
		const uint32_t caps = obs_get_source_output_flags(type);
		if ((caps & OBS_SOURCE_CAP_DISABLED) != 0) {
			continue;
		}
		types.append({QString::fromUtf8(unversioned_type), QString::fromUtf8(name), (caps & OBS_SOURCE_DEPRECATED) != 0});
	}
	return types;
}

struct DescendantInfo {
	bool exists;
	obs_weak_source_t *target;
	obs_source_t *target2;
};

static void checkDescendant(obs_source_t *parent, obs_source_t *child, void *param)
{
	auto info = static_cast<DescendantInfo *>(param);
	if (parent == info->target2 || child == info->target2 || obs_weak_source_references_source(info->target, child) ||
	    obs_weak_source_references_source(info->target, parent)) {
		info->exists = true;
	}
}

struct ExistingCollector {
	QByteArray type;
	obs_weak_source_t *shown;
	obs_source_t *sceneSource;
	QVector<model::ExistingSource> list;
};

static bool collectExisting(void *param, obs_source_t *source)
{
	auto c = static_cast<ExistingCollector *>(param);
	if (strcmp(obs_source_get_unversioned_id(source), c->type.constData()) != 0) {
		return true;
	}
	DescendantInfo info = {false, c->shown, c->sceneSource};
	obs_source_enum_full_tree(source, checkDescendant, &info);
	c->list.append({QString::fromUtf8(obs_source_get_uuid(source)), QString::fromUtf8(obs_source_get_name(source)), !info.exists});
	return true;
}

bool ObsSceneItems::requiresCanvas(const QString &typeId)
{
	return obs_get_source_output_flags(typeId.toUtf8().constData()) & OBS_SOURCE_REQUIRES_CANVAS;
}

model::ExistingSources ObsSceneItems::existingSources(const QString &typeId)
{
	model::ExistingSources out;
	obs_scene_t *scene = d->scene ? d->scene() : nullptr;
	ExistingCollector collector{typeId.toUtf8(), d->shown ? d->shown() : nullptr,
				    scene ? obs_scene_get_source(scene) : nullptr, {}};
	if (obs_get_source_output_flags(collector.type.constData()) & OBS_SOURCE_REQUIRES_CANVAS) {
		struct Walk {
			ExistingCollector *collector;
			model::ExistingSources *out;
		} walk{&collector, &out};
		obs_enum_canvases(
			[](void *param, obs_canvas_t *canvas) {
				auto w = static_cast<Walk *>(param);
				const QString canvasName = QString::fromUtf8(obs_canvas_get_name(canvas));
				if (canvasName == QStringLiteral("Components")) {
					return true;
				}
				w->collector->list.clear();
				obs_canvas_enum_scenes(canvas, collectExisting, w->collector);
				if (!w->collector->list.isEmpty()) {
					w->out->append({canvasName, w->collector->list});
				}
				return true;
			},
			&walk);
	} else {
		if (typeId == QStringLiteral("scene")) {
			obs_enum_scenes(collectExisting, &collector);
		} else {
			obs_enum_sources(collectExisting, &collector);
		}
		out.append({QString(), collector.list});
	}
	return out;
}

// A scene of another canvas that libobs will not nest as a scene item is shown through a "Fiji Canvas" source that
// points at it (the source keeps that scene shown and drawn); its setting is "<canvas name>\x1f<scene name>".
static void addCanvasViewOf(obs_scene_t *scene, obs_source_t *shown)
{
	OBSCanvasAutoRelease canvas = obs_source_get_canvas(shown);
	if (!canvas || (obs_canvas_get_flags(canvas) & MAIN)) {
		blog(LOG_WARNING, "[Fiji Suite] Could not nest scene '%s'", obs_source_get_name(shown));
		return;
	}
	const std::string target = std::string(obs_canvas_get_name(canvas)) + '\x1f' + obs_source_get_name(shown);
	OBSDataAutoRelease settings = obs_data_create();
	obs_data_set_string(settings, "target", target.c_str());
	const std::string base = std::string(obs_canvas_get_name(canvas)) + " / " + obs_source_get_name(shown);
	std::string name = base;
	for (int n = 2; OBSSourceAutoRelease taken = obs_get_source_by_name(name.c_str()); ++n) {
		name = base + " " + std::to_string(n);
	}
	OBSSourceAutoRelease view = obs_source_create("fiji_canvas_view", name.c_str(), settings, nullptr);
	if (!view || !obs_scene_add(scene, view)) {
		blog(LOG_WARNING, "[Fiji Suite] Could not add scene '%s' of canvas '%s'", obs_source_get_name(shown),
		     obs_canvas_get_name(canvas));
	} else {
		blog(LOG_INFO, "[Fiji Suite] Scene '%s' of canvas '%s' added through a Fiji Canvas source",
		     obs_source_get_name(shown), obs_canvas_get_name(canvas));
	}
}

void ObsSceneItems::addExisting(const QString &uuid)
{
	obs_scene_t *scene = d->scene ? d->scene() : nullptr;
	OBSSourceAutoRelease source = obs_get_source_by_uuid(uuid.toUtf8().constData());
	if (scene && source) {
		if (!obs_scene_add(scene, source) && obs_source_is_scene(source)) {
			addCanvasViewOf(scene, source);
		}
	}
}

void ObsSceneItems::addNew(const QString &typeId)
{
	obs_scene_t *scene = d->scene ? d->scene() : nullptr;
	const QByteArray idUtf8 = typeId.toUtf8();
	const char *id = idUtf8.constData();
	if (!scene || !*id) {
		blog(LOG_WARNING, "[fiji-suite] Add source '%s': %s", id, scene ? "no source type" : "no scene is being edited");
		return;
	}
	const char *v_id = obs_get_latest_input_type_id(id);
	const QString placeHolderText = QString::fromUtf8(obs_source_get_display_name(v_id));
	QString name = placeHolderText;
	int i = 2;
	OBSSourceAutoRelease s = nullptr;
	obs_source_t *created_source = nullptr;
	if (obs_get_source_output_flags(id) & OBS_SOURCE_REQUIRES_CANVAS) {
		obs_canvas_t *canvas = obs_source_get_canvas(obs_scene_get_source(scene));
		if (canvas) {
			while ((s = obs_canvas_get_source_by_name(canvas, name.toUtf8().constData()))) {
				name = QString("%1 %2").arg(placeHolderText).arg(i++);
			}
			created_source = obs_scene_get_source(obs_canvas_scene_create(canvas, name.toUtf8().constData()));
			obs_canvas_release(canvas);
		}
	} else {
		while ((s = obs_get_source_by_name(name.toUtf8().constData()))) {
			name = QString("%1 %2").arg(placeHolderText).arg(i++);
		}
		created_source = obs_source_create(v_id, name.toUtf8().constData(), nullptr, nullptr);
	}
	if (!created_source) {
		blog(LOG_WARNING, "[fiji-suite] Add source '%s': OBS could not create the source '%s'", id,
		     name.toUtf8().constData());
		return;
	}
	if (!obs_scene_add(scene, created_source)) {
		blog(LOG_WARNING, "[fiji-suite] Add source '%s': OBS refused to add '%s' to scene '%s'", id,
		     name.toUtf8().constData(), obs_source_get_name(obs_scene_get_source(scene)));
		obs_source_release(created_source);
		return;
	}
	if (obs_source_configurable(created_source)) {
		obs_frontend_open_source_properties(created_source);
	}
	obs_source_release(created_source);
}

static bool collectSelected(obs_scene_t *, obs_sceneitem_t *si, void *param)
{
	auto &items = *static_cast<QVector<SceneItem> *>(param);
	if (obs_sceneitem_selected(si)) {
		items.append(ObsSceneItems::handle(si));
	} else if (obs_sceneitem_is_group(si)) {
		obs_sceneitem_group_enum_items(si, collectSelected, &items);
	}
	return true;
}

QVector<SceneItem> ObsSceneItems::selectedItems()
{
	QVector<SceneItem> list;
	if (obs_scene_t *scene = d->scene ? d->scene() : nullptr) {
		obs_scene_enum_items(scene, collectSelected, &list);
	}
	return list;
}

SceneItem ObsSceneItems::topSelectedItem()
{
	obs_scene_t *scene = d->scene ? d->scene() : nullptr;
	return scene ? handle(CanvasEditor::selectedItem(scene)) : 0;
}

void ObsSceneItems::removeItems(const QVector<SceneItem> &list)
{
	if (list.isEmpty()) {
		return;
	}
	obs_scene_t *scene = obs_sceneitem_get_scene(item(list.first()));
	std::vector<OBSSceneItem> refs;
	for (auto h : list) {
		refs.emplace_back(item(h));
	}
	const QString first = nameOf(refs.front());
	const std::string undo = backupScene(scene);
	for (auto &si : refs) {
		obs_sceneitem_remove(si);
	}
	const std::string redo = backupScene(scene);
	const QString name = refs.size() > 1 ? text("Undo.Sources.Multi").arg(QString::number(refs.size()))
					     : text("Undo.Delete").arg(first);
	addSceneUndo(name, undo, redo);
}

void ObsSceneItems::setOrder(SceneItem handle, Order order)
{
	obs_sceneitem_t *si = item(handle);
	obs_scene_t *scene = si ? obs_sceneitem_get_scene(si) : nullptr;
	if (!scene) {
		return;
	}
	static const struct {
		obs_order_movement movement;
		const char *undo;
	} orders[] = {{OBS_ORDER_MOVE_UP, "Undo.MoveUp"},
		      {OBS_ORDER_MOVE_DOWN, "Undo.MoveDown"},
		      {OBS_ORDER_MOVE_TOP, "Undo.MoveToTop"},
		      {OBS_ORDER_MOVE_BOTTOM, "Undo.MoveToBottom"}};
	const auto &o = orders[int(order)];
	const std::string undo = backupScene(scene);
	obs_sceneitem_set_order(si, o.movement);
	const std::string redo = backupScene(scene);
	addSceneUndo(text(o.undo).arg(nameOf(si), sceneNameOf(scene)), undo, redo);
}

void ObsSceneItems::editTransform(SceneItem handle)
{
	auto mainWindow = static_cast<QObject *>(obs_frontend_get_main_window());
	if (!mainWindow) {
		return;
	}
	QObject *transformDialog = mainWindow->findChild<QObject *>(QStringLiteral("OBSBasicTransform"));
	if (!transformDialog) {
		// make sure there is an item selected on the main canvas before starting the transform dialog
		obs_source_t *currentScene = obs_frontend_preview_program_mode_active() ? obs_frontend_get_current_preview_scene()
											: obs_frontend_get_current_scene();
		if (!CanvasEditor::selectedItem(obs_scene_from_source(currentScene))) {
			obs_scene_enum_items(
				obs_scene_from_source(currentScene),
				[](obs_scene_t *, obs_sceneitem_t *si, void *) {
					obs_sceneitem_select(si, true);
					return false;
				},
				nullptr);
		}
		obs_source_release(currentScene);
		QMetaObject::invokeMethod(mainWindow, "on_actionEditTransform_triggered");
		transformDialog = mainWindow->findChild<QObject *>(QStringLiteral("OBSBasicTransform"));
	}
	if (!transformDialog) {
		return;
	}
	QMetaObject::invokeMethod(transformDialog, obs_get_version() >= MAKE_SEMANTIC_VERSION(32, 1, 0) ? "setItemQt" : "SetItemQt",
				  Q_ARG(OBSSceneItem, OBSSceneItem(item(handle))));
}

void ObsSceneItems::transform(SceneItem handle, Transform transform)
{
	obs_sceneitem_t *si = item(handle);
	obs_scene_t *scene = si ? obs_sceneitem_get_scene(si) : nullptr;
	if (!scene) {
		return;
	}
	OBSDataAutoRelease before = obs_scene_save_transform_states(scene, false);
	const char *undoKey = nullptr;
	switch (transform) {
	case Transform::Reset: {
		obs_sceneitem_defer_update_begin(si);
		obs_sceneitem_set_alignment(si, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
		obs_sceneitem_set_bounds_type(si, OBS_BOUNDS_NONE);
		vec2 scale;
		scale.x = 1.0f;
		scale.y = 1.0f;
		obs_sceneitem_set_scale(si, &scale);
		vec2 pos;
		pos.x = 0.0f;
		pos.y = 0.0f;
		obs_sceneitem_set_pos(si, &pos);
		obs_sceneitem_crop crop = {0, 0, 0, 0};
		obs_sceneitem_set_crop(si, &crop);
		obs_sceneitem_set_rot(si, 0.0f);
		obs_sceneitem_defer_update_end(si);
		undoKey = "Undo.Transform.Reset";
		break;
	}
	case Transform::Rotate90CW:
		CanvasEditor::rotateSelected(scene, 90.0f);
		undoKey = "Undo.Transform.Rotate";
		break;
	case Transform::Rotate90CCW:
		CanvasEditor::rotateSelected(scene, -90.0f);
		undoKey = "Undo.Transform.Rotate";
		break;
	case Transform::Rotate180:
		CanvasEditor::rotateSelected(scene, 180.0f);
		undoKey = "Undo.Transform.Rotate";
		break;
	case Transform::FlipH:
		CanvasEditor::scaleSelected(scene, -1.0f, 1.0f);
		undoKey = "Undo.Transform.HFlip";
		break;
	case Transform::FlipV:
		CanvasEditor::scaleSelected(scene, 1.0f, -1.0f);
		undoKey = "Undo.Transform.VFlip";
		break;
	case Transform::Fit:
		CanvasEditor::fitSelected(scene, false);
		undoKey = "Undo.Transform.FitToScreen";
		break;
	case Transform::Stretch:
		CanvasEditor::fitSelected(scene, true);
		undoKey = "Undo.Transform.StretchToScreen";
		break;
	case Transform::Center:
		CanvasEditor::centerSelected(CanvasEditor::CenterType::Scene, scene);
		undoKey = "Undo.Transform.Center";
		break;
	case Transform::VCenter:
		CanvasEditor::centerSelected(CanvasEditor::CenterType::Vertical, scene);
		undoKey = "Undo.Transform.VCenter";
		break;
	case Transform::HCenter:
		CanvasEditor::centerSelected(CanvasEditor::CenterType::Horizontal, scene);
		undoKey = "Undo.Transform.HCenter";
		break;
	}
	OBSDataAutoRelease after = obs_scene_save_transform_states(scene, false);
	addTransformUndo(text(undoKey).arg(sceneNameOf(scene)), obs_data_get_json(before), obs_data_get_json(after));
}

model::ItemMenuState ObsSceneItems::menuState(SceneItem handle)
{
	model::ItemMenuState state;
	obs_sceneitem_t *si = item(handle);
	if (!si) {
		return state;
	}
	obs_source_t *source = obs_sceneitem_get_source(si);
	state.scaleFilter = int(obs_sceneitem_get_scale_filter(si));
	state.blendingMode = int(obs_sceneitem_get_blending_mode(si));
	state.blendingMethod = int(obs_sceneitem_get_blending_method(si));
	state.configurable = obs_source_configurable(source);
	state.plainSource = source && obs_source_get_type(source) != OBS_SOURCE_TYPE_SCENE;
	state.hasFilters = source && obs_source_filter_count(source) > 0;
	for (bool show : {true, false}) {
		obs_source_t *tr = obs_sceneitem_get_transition(si, show);
		const QString id = tr ? QString::fromUtf8(obs_source_get_id(tr)) : QString();
		int duration = int(obs_sceneitem_get_transition_duration(si, show));
		if (duration <= 0) {
			duration = obs_frontend_get_transition_duration();
		}
		const bool configurable = tr && obs_is_source_configurable(obs_source_get_id(tr));
		(show ? state.showTransition : state.hideTransition) = id;
		(show ? state.showDuration : state.hideDuration) = duration;
		(show ? state.showConfigurable : state.hideConfigurable) = configurable;
	}
	return state;
}

void ObsSceneItems::setScaleFilter(SceneItem handle, int filter)
{
	obs_sceneitem_set_scale_filter(item(handle), obs_scale_type(filter));
}

void ObsSceneItems::setBlendingMode(SceneItem handle, int mode)
{
	obs_sceneitem_t *si = item(handle);
	obs_scene_t *scene = si ? obs_sceneitem_get_scene(si) : nullptr;
	if (!scene) {
		return;
	}
	const std::string undo = backupScene(scene);
	obs_sceneitem_set_blending_mode(si, obs_blending_type(mode));
	const std::string redo = backupScene(scene);
	addSceneUndo(text("Undo.BlendingMode").arg(nameOf(si)), undo, redo);
}

void ObsSceneItems::setBlendingMethod(SceneItem handle, int method)
{
	obs_sceneitem_t *si = item(handle);
	obs_scene_t *scene = si ? obs_sceneitem_get_scene(si) : nullptr;
	if (!scene) {
		return;
	}
	const std::string undo = backupScene(scene);
	obs_sceneitem_set_blending_method(si, obs_blending_method(method));
	const std::string redo = backupScene(scene);
	addSceneUndo(text("Undo.BlendingMethod").arg(nameOf(si)), undo, redo);
}

QVector<model::TransitionType> ObsSceneItems::transitionTypes()
{
	QVector<model::TransitionType> types;
	size_t idx = 0;
	const char *id;
	while (obs_enum_transition_types(idx++, &id)) {
		types.append({QString::fromUtf8(id), QString::fromUtf8(obs_source_get_display_name(id))}); // id, display name
	}
	return types;
}

void ObsSceneItems::setItemTransition(SceneItem handle, bool show, const QString &typeId)
{
	obs_sceneitem_t *si = item(handle);
	if (typeId.isEmpty()) {
		obs_sceneitem_set_transition(si, show, nullptr);
		return;
	}
	const QByteArray id = typeId.toUtf8();
	obs_source_t *tr = obs_sceneitem_get_transition(si, show);
	if (!tr || strcmp(id.constData(), obs_source_get_id(tr)) != 0) {
		QString name = nameOf(si) + " " + text(show ? "ShowTransition" : "HideTransition");
		tr = obs_source_create_private(id.constData(), name.toUtf8().constData(), nullptr);
		obs_sceneitem_set_transition(si, show, tr);
		obs_source_release(tr);
		int dur = int(obs_sceneitem_get_transition_duration(si, show));
		if (dur <= 0) {
			dur = obs_frontend_get_transition_duration();
			obs_sceneitem_set_transition_duration(si, show, uint32_t(dur));
		}
	}
	if (obs_source_configurable(tr)) {
		obs_frontend_open_source_properties(tr);
	}
}

void ObsSceneItems::setItemTransitionDuration(SceneItem handle, bool show, int ms)
{
	obs_sceneitem_set_transition_duration(item(handle), show, uint32_t(ms));
}

void ObsSceneItems::openItemTransitionProperties(SceneItem handle, bool show)
{
	if (obs_source_t *tr = obs_sceneitem_get_transition(item(handle), show)) {
		obs_frontend_open_source_properties(tr);
	}
}

void ObsSceneItems::screenshot(SceneItem handle)
{
	obs_frontend_take_source_screenshot(obs_sceneitem_get_source(item(handle)));
}

void ObsSceneItems::openFilters(SceneItem handle)
{
	if (obs_source_t *source = handle ? obs_sceneitem_get_source(item(handle)) : nullptr) {
		obs_frontend_open_source_filters(source);
	}
}

void ObsSceneItems::setColor(SceneItem handle, int preset, const QString &color)
{
	OBSDataAutoRelease priv = obs_sceneitem_get_private_settings(item(handle));
	obs_data_set_int(priv, "color-preset", preset);
	obs_data_set_string(priv, "color", color.toUtf8().constData());
}

// ---- the clipboard, shared by every list: plain values, so nothing here outlives libobs -------------------------
namespace {
bool copyFunctionsLoaded = false;
void (*copySceneItem)(obs_sceneitem_t *item) = nullptr;
bool (*canPasteSceneItem)(bool duplicate) = nullptr;
void (*pasteSceneItem)(obs_scene_t *scene, bool duplicate) = nullptr;
std::string copiedPropertiesId;
std::string copiedProperties;
bool copiedTransformSet = false;
obs_transform_info copiedTransformInfo;
obs_sceneitem_crop copiedCrop;
std::string copiedFiltersUuid;

void loadCopyFunctions()
{
	if (copyFunctionsLoaded) {
		return;
	}
	copyFunctionsLoaded = true;
	if (obs_get_version() < MAKE_SEMANTIC_VERSION(32, 2, 0)) {
		return;
	}
#ifdef __APPLE__
	auto handle = os_dlopen("obs-frontend-api.dylib");
#else
	auto handle = os_dlopen("obs-frontend-api");
#endif
	copySceneItem = (void (*)(obs_sceneitem_t *))os_dlsym(handle, "obs_frontend_copy_sceneitem");
	canPasteSceneItem = (bool (*)(bool))os_dlsym(handle, "obs_frontend_can_paste_sceneitem");
	pasteSceneItem = (void (*)(obs_scene_t *, bool))os_dlsym(handle, "obs_frontend_paste_sceneitem");
	os_dlclose(handle);
}

std::string sourceSettingsJson(obs_source_t *source, obs_data_t *settings)
{
	OBSDataAutoRelease data = obs_data_create();
	obs_data_set_string(data, "uuid", obs_source_get_uuid(source));
	obs_data_set_obj(data, "settings", settings);
	return obs_data_get_json(data);
}

void applySourceSettings(const char *json)
{
	OBSDataAutoRelease data = obs_data_create_from_json(json);
	OBSSourceAutoRelease source = obs_get_source_by_uuid(obs_data_get_string(data, "uuid"));
	if (!source) {
		return;
	}
	OBSDataAutoRelease settings = obs_data_get_obj(data, "settings");
	obs_source_reset_settings(source, settings);
	obs_source_update_properties(source);
}
} // namespace

bool ObsSceneItems::canCopyItems()
{
	loadCopyFunctions();
	return copySceneItem != nullptr;
}

void ObsSceneItems::copyItem(SceneItem handle)
{
	loadCopyFunctions();
	if (copySceneItem && handle) {
		copySceneItem(item(handle));
	}
}

bool ObsSceneItems::canPaste(bool duplicate)
{
	loadCopyFunctions();
	return canPasteSceneItem && pasteSceneItem && canPasteSceneItem(duplicate);
}

void ObsSceneItems::paste(bool duplicate)
{
	loadCopyFunctions();
	obs_scene_t *scene = d->scene ? d->scene() : nullptr;
	if (pasteSceneItem && scene) {
		pasteSceneItem(scene, duplicate);
	}
}

void ObsSceneItems::copyProperties(SceneItem handle)
{
	obs_source_t *source = obs_sceneitem_get_source(item(handle));
	OBSDataAutoRelease settings = obs_source_get_settings(source);
	copiedPropertiesId = obs_source_get_id(source);
	copiedProperties = obs_data_get_json(settings);
}

bool ObsSceneItems::canPasteProperties(SceneItem handle)
{
	obs_source_t *source = handle ? obs_sceneitem_get_source(item(handle)) : nullptr;
	// settings only make sense on a source of the same type; scenes and groups keep their items in theirs
	return source && obs_source_get_type(source) != OBS_SOURCE_TYPE_SCENE && !copiedProperties.empty() &&
	       copiedPropertiesId == obs_source_get_id(source);
}

void ObsSceneItems::pasteProperties(SceneItem handle)
{
	obs_source_t *source = obs_sceneitem_get_source(item(handle));
	OBSDataAutoRelease oldSettings = obs_source_get_settings(source);
	OBSDataAutoRelease newSettings = obs_data_create_from_json(copiedProperties.c_str());
	const std::string undo = sourceSettingsJson(source, oldSettings);
	const std::string redo = sourceSettingsJson(source, newSettings);
	applySourceSettings(redo.c_str());
	const QString name = QString::fromUtf8(obs_module_text("PasteProperties")) + " '" +
			     QString::fromUtf8(obs_source_get_name(source)) + "'";
	obs_frontend_add_undo_redo_action(name.toUtf8().constData(), applySourceSettings, applySourceSettings, undo.c_str(),
					  redo.c_str(), false);
}

void ObsSceneItems::copyTransform(SceneItem handle)
{
	obs_sceneitem_get_info2(item(handle), &copiedTransformInfo);
	obs_sceneitem_get_crop(item(handle), &copiedCrop);
	copiedTransformSet = true;
}

bool ObsSceneItems::hasCopiedTransform()
{
	return copiedTransformSet;
}

void ObsSceneItems::pasteTransform(SceneItem handle)
{
	obs_sceneitem_t *si = item(handle);
	obs_scene_t *itemScene = obs_sceneitem_get_scene(si);
	const std::string undo = backupScene(itemScene);
	obs_sceneitem_defer_update_begin(si);
	obs_sceneitem_set_info2(si, &copiedTransformInfo);
	obs_sceneitem_set_crop(si, &copiedCrop);
	obs_sceneitem_defer_update_end(si);
	const std::string redo = backupScene(itemScene);
	addSceneUndo(QString::fromUtf8(obs_module_text("PasteTransform")) + " '" + nameOf(si) + "'", undo, redo);
}

void ObsSceneItems::copyFilters(SceneItem handle)
{
	copiedFiltersUuid = obs_source_get_uuid(obs_sceneitem_get_source(item(handle)));
}

bool ObsSceneItems::hasCopiedFilters()
{
	return !copiedFiltersUuid.empty();
}

void ObsSceneItems::pasteFilters(SceneItem handle)
{
	obs_source_t *source = obs_sceneitem_get_source(item(handle));
	OBSSourceAutoRelease from = obs_get_source_by_uuid(copiedFiltersUuid.c_str());
	if (from && from != source) {
		obs_source_copy_filters(source, from);
	}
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
