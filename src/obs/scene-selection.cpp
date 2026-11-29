#include "scene-selection.hpp"

#include <obs.hpp>

#include <QMetaObject>

namespace fiji::obs {

namespace {
const char *const kGroupSignals[] = {"item_select", "item_deselect", "item_transform", "item_locked"};
} // namespace

SceneSelection::SceneSelection(QObject *parent) : QObject(parent)
{
	signal_handler_connect(obs_get_signal_handler(), "canvas_create", canvas_create, this);
	OBSCanvasAutoRelease main = obs_get_main_canvas();
	if (main) {
		signal_handler_connect(obs_canvas_get_signal_handler(main), "channel_change", canvas_channel_change, this);
	}
}

SceneSelection::~SceneSelection()
{
	sourceShown = nullptr; // the docks may be gone already
	show(nullptr);
	signal_handler_disconnect(obs_get_signal_handler(), "canvas_create", canvas_create, this);
}

obs_source_t *SceneSelection::current() const
{
	return current_ ? obs_weak_source_get_source(current_) : nullptr;
}

// The shown source, and its removal.
void SceneSelection::show(obs_source_t *source)
{
	if (current_) {
		if (source && obs_weak_source_references_source(current_, source)) {
			return;
		}
		if (OBSSourceAutoRelease previous = obs_weak_source_get_source(current_)) {
			auto sh = obs_source_get_signal_handler(previous);
			signal_handler_disconnect(sh, "remove", source_remove, this);
			signal_handler_disconnect(sh, "destroy", source_remove, this);
		}
		obs_weak_source_release(current_);
		current_ = nullptr;
	}
	if (source) {
		current_ = obs_source_get_weak_source(source);
		auto sh = obs_source_get_signal_handler(source);
		signal_handler_connect(sh, "remove", source_remove, this);
		signal_handler_connect(sh, "destroy", source_remove, this);
	}
	if (sourceShown) {
		sourceShown(source);
	}
}

void SceneSelection::watchGroup(obs_source_t *group)
{
	auto gsh = obs_source_get_signal_handler(group);
	signal_handler_disconnect(gsh, "item_select", scene_item_select, this);
	signal_handler_disconnect(gsh, "item_deselect", scene_item_deselect, this);
	signal_handler_disconnect(gsh, "item_transform", scene_item_transform, this);
	signal_handler_disconnect(gsh, "item_locked", scene_item_locked, this);
	signal_handler_connect(gsh, "item_select", scene_item_select, this);
	signal_handler_connect(gsh, "item_deselect", scene_item_deselect, this);
	signal_handler_connect(gsh, "item_transform", scene_item_transform, this);
	signal_handler_connect(gsh, "item_locked", scene_item_locked, this);
}

void SceneSelection::sceneChanged(obs_source_t *scene)
{
	if (!scene || obs_source_removed(scene)) {
		return;
	}
	auto ssh = obs_source_get_signal_handler(scene);
	signal_handler_disconnect(ssh, "item_select", scene_item_select, this);
	signal_handler_disconnect(ssh, "item_deselect", scene_item_deselect, this);
	signal_handler_disconnect(ssh, "item_remove", scene_item_remove, this);
	signal_handler_disconnect(ssh, "item_add", scene_item_add, this);
	signal_handler_disconnect(ssh, "item_transform", scene_item_transform, this);
	signal_handler_disconnect(ssh, "item_locked", scene_item_locked, this);
	signal_handler_connect(ssh, "item_select", scene_item_select, this);
	signal_handler_connect(ssh, "item_deselect", scene_item_deselect, this);
	signal_handler_connect(ssh, "item_remove", scene_item_remove, this);
	signal_handler_connect(ssh, "item_add", scene_item_add, this);
	signal_handler_connect(ssh, "item_transform", scene_item_transform, this);
	signal_handler_connect(ssh, "item_locked", scene_item_locked, this);
	show(scene);
	if (filtersShown) {
		filtersShown(scene);
	}
	obs_scene_enum_items(
		obs_scene_from_source(scene),
		[](obs_scene_t *, obs_sceneitem_t *item, void *param) {
			auto self = static_cast<SceneSelection *>(param);
			if (obs_sceneitem_is_group(item)) {
				self->watchGroup(obs_sceneitem_get_source(item));
				return true;
			}
			if (!obs_sceneitem_selected(item)) {
				return true;
			}
			self->show(obs_sceneitem_get_source(item));
			if (self->itemSelected) {
				self->itemSelected(item);
			}
			return true;
		},
		this);
}

void SceneSelection::transitionChanged(obs_source_t *transition)
{
	if (!transition || obs_source_removed(transition)) {
		return;
	}
	if (OBSSourceAutoRelease active = obs_transition_get_active_source(transition)) {
		if (obs_source_get_type(active) == OBS_SOURCE_TYPE_SCENE) {
			sceneChanged(active);
		} else if (obs_source_get_type(active) == OBS_SOURCE_TYPE_TRANSITION) {
			OBSSource next = active.Get();
			QMetaObject::invokeMethod(this, [this, next] { transitionChanged(next); }, Qt::QueuedConnection);
		}
	}
	auto tsh = obs_source_get_signal_handler(transition);
	signal_handler_disconnect(tsh, "transition_start", transition_start, this);
	signal_handler_disconnect(tsh, "transition_stop", transition_start, this);
	signal_handler_connect(tsh, "transition_start", transition_start, this);
	signal_handler_connect(tsh, "transition_stop", transition_start, this);
}

// ---- OBS's signals (any thread); everything happens on the UI thread ------------------------------------------
void SceneSelection::canvas_create(void *data, calldata_t *cd)
{
	auto canvas = static_cast<obs_canvas_t *>(calldata_ptr(cd, "canvas"));
	signal_handler_connect(obs_canvas_get_signal_handler(canvas), "channel_change", canvas_channel_change, data);
}

void SceneSelection::canvas_channel_change(void *data, calldata_t *cd)
{
	auto self = static_cast<SceneSelection *>(data);
	if (calldata_int(cd, "channel") != 0) {
		return;
	}
	OBSSource source = static_cast<obs_source_t *>(calldata_ptr(cd, "source"));
	QMetaObject::invokeMethod(
		self,
		[self, source] {
			if (!source) {
				return; // nothing on program: the selection stays as it is
			}
			const auto type = obs_source_get_type(source);
			if (type == OBS_SOURCE_TYPE_SCENE) {
				self->sceneChanged(source);
			} else if (type == OBS_SOURCE_TYPE_TRANSITION) {
				self->transitionChanged(source);
			}
		},
		Qt::QueuedConnection);
}

void SceneSelection::transition_start(void *data, calldata_t *cd)
{
	auto self = static_cast<SceneSelection *>(data);
	auto transition = static_cast<obs_source_t *>(calldata_ptr(cd, "source"));
	OBSSourceAutoRelease active = obs_transition_get_active_source(transition);
	if (active && obs_source_get_type(active) == OBS_SOURCE_TYPE_SCENE) {
		OBSSource scene = active.Get();
		QMetaObject::invokeMethod(self, [self, scene] { self->sceneChanged(scene); }, Qt::QueuedConnection);
	}
}

void SceneSelection::scene_item_select(void *data, calldata_t *cd)
{
	auto self = static_cast<SceneSelection *>(data);
	OBSSceneItem item = static_cast<obs_sceneitem_t *>(calldata_ptr(cd, "item"));
	QMetaObject::invokeMethod(
		self,
		[self, item] {
			obs_source_t *source = obs_sceneitem_get_source(item);
			self->show(source);
			if (self->filtersShown) {
				self->filtersShown(source);
			}
			if (self->itemSelected) {
				self->itemSelected(item);
			}
		},
		Qt::QueuedConnection);
}

void SceneSelection::scene_item_deselect(void *data, calldata_t *cd)
{
	auto self = static_cast<SceneSelection *>(data);
	if (self->exiting_) {
		return;
	}
	OBSSceneItem item = static_cast<obs_sceneitem_t *>(calldata_ptr(cd, "item"));
	QMetaObject::invokeMethod(
		self,
		[self, item] {
			obs_source_t *source = obs_sceneitem_get_source(item);
			if (self->current_ && obs_weak_source_references_source(self->current_, source)) {
				self->show(nullptr);
				if (self->filtersDeselected) {
					self->filtersDeselected(source);
				}
			}
			if (self->itemDeselected) {
				self->itemDeselected(item);
			}
		},
		Qt::QueuedConnection);
}

void SceneSelection::scene_item_remove(void *data, calldata_t *cd)
{
	auto self = static_cast<SceneSelection *>(data);
	if (self->exiting_) {
		return;
	}
	OBSSceneItem item = static_cast<obs_sceneitem_t *>(calldata_ptr(cd, "item"));
	QMetaObject::invokeMethod(
		self,
		[self, item] {
			if (self->itemDeselected) {
				self->itemDeselected(item);
			}
		},
		Qt::QueuedConnection);
}

void SceneSelection::scene_item_add(void *data, calldata_t *cd)
{
	auto item = static_cast<obs_sceneitem_t *>(calldata_ptr(cd, "item"));
	if (obs_sceneitem_is_group(item)) {
		static_cast<SceneSelection *>(data)->watchGroup(obs_sceneitem_get_source(item));
	}
}

void SceneSelection::scene_item_transform(void *data, calldata_t *cd)
{
	auto self = static_cast<SceneSelection *>(data);
	OBSSceneItem item = static_cast<obs_sceneitem_t *>(calldata_ptr(cd, "item"));
	QMetaObject::invokeMethod(
		self,
		[self, item] {
			if (self->itemTransformed) {
				self->itemTransformed(item);
			}
		},
		Qt::QueuedConnection);
}

void SceneSelection::scene_item_locked(void *data, calldata_t *cd)
{
	auto self = static_cast<SceneSelection *>(data);
	OBSSceneItem item = static_cast<obs_sceneitem_t *>(calldata_ptr(cd, "item"));
	QMetaObject::invokeMethod(
		self,
		[self, item] {
			if (self->itemLocked) {
				self->itemLocked(item);
			}
		},
		Qt::QueuedConnection);
}

void SceneSelection::source_remove(void *data, calldata_t *cd)
{
	auto self = static_cast<SceneSelection *>(data);
	auto source = static_cast<obs_source_t *>(calldata_ptr(cd, "source"));
	if (!self->current_ || !obs_weak_source_references_source(self->current_, source)) {
		return;
	}
	QMetaObject::invokeMethod(
		self,
		[self] {
			OBSSourceAutoRelease s = self->current();
			if (!s || obs_source_removed(s)) {
				self->show(nullptr);
			}
		},
		Qt::QueuedConnection);
}

} // namespace fiji::obs
