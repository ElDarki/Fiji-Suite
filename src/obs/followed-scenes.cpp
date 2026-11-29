#include "followed-scenes.hpp"
#include "canvas-scenes.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <obs.hpp>

#include <QMetaObject>
#include <QPointer>

#include <cstring>
#include <string>

void fiji_emit_event(const char *event, obs_data_t *data);
bool fiji_events_wanted();

namespace fiji::obs {

using model::SceneEntry;

struct FollowedScenes::Impl {
	FollowedScenes *self = nullptr;
	OBSWeakCanvas canvas;
	OBSWeakSource transition; // the transition in front of the canvas's channel, watched for switches
	std::function<void(obs_source_t *)> follower;

	OBSCanvas strong() const { return OBSGetStrongRef(canvas); }
	bool isMain() const
	{
		OBSCanvasAutoRelease main = obs_get_main_canvas();
		OBSCanvas c = strong();
		return c && c.Get() == main.Get();
	}
	CanvasScenes *engine() const
	{
		OBSCanvas c = strong();
		for (auto e : CanvasScenes::all()) {
			if (c && e->canvas() == c.Get() && e->hasSettings()) {
				return e;
			}
		}
		return nullptr;
	}
	// The scene by uuid, else by name on the canvas. A new reference, or null.
	obs_source_t *scene(const QString &uuid, const QString &name) const
	{
		obs_source_t *s = uuid.isEmpty() ? nullptr : obs_get_source_by_uuid(uuid.toUtf8().constData());
		if (!s) {
			OBSCanvas c = strong();
			s = c ? obs_canvas_get_source_by_name(c, name.toUtf8().constData()) : nullptr;
		}
		return s;
	}
	void disconnectCanvas();
	void watchTransition(obs_source_t *parent);

	static void sceneAddedCb(void *data, calldata_t *cd);
	static void sceneRemovedCb(void *data, calldata_t *cd);
	static void sceneRenamedCb(void *data, calldata_t *cd);
	static void channelChangedCb(void *data, calldata_t *cd);
	static void transitionCb(void *data, calldata_t *cd);
};

static void post(FollowedScenes *port, std::function<void(FollowedScenes *)> f)
{
	QPointer<FollowedScenes> guard(port);
	QMetaObject::invokeMethod(
		port,
		[guard, f] {
			if (guard)
				f(guard.data());
		},
		Qt::QueuedConnection);
}

void FollowedScenes::Impl::sceneAddedCb(void *data, calldata_t *cd)
{
	auto port = static_cast<FollowedScenes *>(data);
	auto scene = static_cast<obs_source_t *>(calldata_ptr(cd, "source"));
	signal_handler_t *sh = obs_source_get_signal_handler(scene);
	signal_handler_disconnect(sh, "rename", sceneRenamedCb, port);
	signal_handler_connect(sh, "rename", sceneRenamedCb, port);
	const SceneEntry entry{QString::fromUtf8(obs_source_get_name(scene)), QString::fromUtf8(obs_source_get_uuid(scene)),
			       port->d->engine() ? SceneEntry::Link::Unlinked : SceneEntry::Link::None};
	post(port, [entry](FollowedScenes *p) { emit p->sceneAdded(entry); });
}

void FollowedScenes::Impl::sceneRemovedCb(void *data, calldata_t *cd)
{
	auto scene = static_cast<obs_source_t *>(calldata_ptr(cd, "source"));
	const QString name = QString::fromUtf8(obs_source_get_name(scene));
	post(static_cast<FollowedScenes *>(data), [name](FollowedScenes *p) { emit p->sceneRemoved(name); });
}

void FollowedScenes::Impl::sceneRenamedCb(void *data, calldata_t *cd)
{
	const QString newName = QString::fromUtf8(calldata_string(cd, "new_name"));
	const QString prevName = QString::fromUtf8(calldata_string(cd, "prev_name"));
	auto scene = static_cast<obs_source_t *>(calldata_ptr(cd, "source"));
	const QString uuid = QString::fromUtf8(obs_source_get_uuid(scene));
	post(static_cast<FollowedScenes *>(data),
	     [prevName, newName, uuid](FollowedScenes *p) { emit p->sceneRenamed(prevName, newName, uuid); });
}

void FollowedScenes::Impl::channelChangedCb(void *data, calldata_t *cd)
{
	if (calldata_int(cd, "channel") != 0) {
		return;
	}
	post(static_cast<FollowedScenes *>(data), [](FollowedScenes *p) { emit p->currentChanged(); });
}

void FollowedScenes::Impl::transitionCb(void *data, calldata_t *)
{
	post(static_cast<FollowedScenes *>(data), [](FollowedScenes *p) { emit p->currentChanged(); });
}

void FollowedScenes::Impl::disconnectCanvas()
{
	OBSCanvas c = strong();
	if (auto sh = c ? obs_canvas_get_signal_handler(c) : nullptr) {
		signal_handler_disconnect(sh, "source_add", sceneAddedCb, self);
		signal_handler_disconnect(sh, "source_remove", sceneRemovedCb, self);
		signal_handler_disconnect(sh, "channel_change", channelChangedCb, self);
	}
}

void FollowedScenes::Impl::watchTransition(obs_source_t *parent)
{
	if (!parent || obs_source_get_type(parent) != OBS_SOURCE_TYPE_TRANSITION) {
		return;
	}
	signal_handler_t *sh = obs_source_get_signal_handler(parent);
	for (const char *signal : {"transition_start", "transition_video_stop", "transition_stop"}) {
		signal_handler_disconnect(sh, signal, transitionCb, self);
		signal_handler_connect(sh, signal, transitionCb, self);
	}
	transition = OBSGetWeakRef(parent);
}

FollowedScenes::FollowedScenes(QObject *parent) : ScenesPort(parent), d(std::make_unique<Impl>())
{
	d->self = this;
}

FollowedScenes::~FollowedScenes()
{
	d->disconnectCanvas();
	if (OBSSource t = OBSGetStrongRef(d->transition)) {
		signal_handler_t *sh = obs_source_get_signal_handler(t);
		for (const char *signal : {"transition_start", "transition_video_stop", "transition_stop"}) {
			signal_handler_disconnect(sh, signal, Impl::transitionCb, this);
		}
	}
}

bool FollowedScenes::follow(const QString &uuid)
{
	OBSCanvasAutoRelease c = obs_get_canvas_by_uuid(uuid.toUtf8().constData());
	OBSCanvas old = d->strong();
	if (old && c && old.Get() == c.Get()) {
		return false;
	}
	d->disconnectCanvas();
	d->canvas = OBSGetWeakRef(c.Get());
	if (auto sh = c ? obs_canvas_get_signal_handler(c) : nullptr) {
		signal_handler_connect(sh, "source_add", Impl::sceneAddedCb, this);
		signal_handler_connect(sh, "source_remove", Impl::sceneRemovedCb, this);
		signal_handler_connect(sh, "channel_change", Impl::channelChangedCb, this);
	}
	return true;
}

void FollowedScenes::setCurrentFollower(std::function<void(obs_source *)> follower)
{
	d->follower = std::move(follower);
}

bool FollowedScenes::followMain()
{
	OBSCanvasAutoRelease main = obs_get_main_canvas();
	return main && follow(QString::fromUtf8(obs_canvas_get_uuid(main)));
}

QString FollowedScenes::canvasUuid() const
{
	OBSCanvas c = d->strong();
	return c ? QString::fromUtf8(obs_canvas_get_uuid(c)) : QString();
}

bool FollowedScenes::following() const
{
	return d->strong() != nullptr;
}

bool FollowedScenes::mainCanvas() const
{
	return d->isMain();
}

bool FollowedScenes::fijiCanvas() const
{
	return !d->isMain() && d->engine() != nullptr;
}

QVector<SceneEntry> FollowedScenes::scenes()
{
	QVector<SceneEntry> out;
	OBSCanvas c = d->strong();
	if (!c) {
		return out;
	}
	auto watchRename = [this](obs_source_t *scene) {
		signal_handler_t *sh = obs_source_get_signal_handler(scene);
		signal_handler_disconnect(sh, "rename", Impl::sceneRenamedCb, this);
		signal_handler_connect(sh, "rename", Impl::sceneRenamedCb, this);
	};
	if (d->isMain()) {
		obs_frontend_source_list scenes = {};
		obs_frontend_get_scenes(&scenes);
		for (size_t i = 0; i < scenes.sources.num; i++) {
			obs_source_t *scene = scenes.sources.array[i];
			if (!scene) {
				continue;
			}
			watchRename(scene);
			out.append({QString::fromUtf8(obs_source_get_name(scene)), QString::fromUtf8(obs_source_get_uuid(scene))});
		}
		obs_frontend_source_list_free(&scenes);
		return out;
	}
	struct Entry {
		SceneEntry scene;
		int order;
	};
	struct Ctx {
		std::function<void(obs_source_t *)> watch;
		std::vector<Entry> entries;
	} ctx{watchRename, {}};
	obs_canvas_enum_scenes(
		c,
		[](void *param, obs_source_t *scene) {
			auto ctx = static_cast<Ctx *>(param);
			ctx->watch(scene);
			OBSDataAutoRelease settings = obs_source_get_settings(scene);
			ctx->entries.push_back({{QString::fromUtf8(obs_source_get_name(scene)), QString::fromUtf8(obs_source_get_uuid(scene))},
						(int)obs_data_get_int(settings, "order")});
			return true;
		},
		&ctx);
	std::stable_sort(ctx.entries.begin(), ctx.entries.end(), [](const Entry &a, const Entry &b) { return a.order < b.order; });
	for (auto &e : ctx.entries) {
		out.append(e.scene);
	}
	return out;
}

QString FollowedScenes::current()
{
	OBSCanvas c = d->strong();
	if (!c) {
		return QString();
	}
	obs_source_t *current = nullptr;
	if (d->isMain()) {
		current = obs_frontend_preview_program_mode_active() ? obs_frontend_get_current_preview_scene()
								      : obs_frontend_get_current_scene();
	} else {
		current = obs_canvas_get_channel(c, 0);
	}
	obs_source_t *parent = nullptr;
	while (current && obs_source_get_type(current) == OBS_SOURCE_TYPE_TRANSITION) {
		obs_source_release(parent);
		parent = current;
		current = obs_transition_get_active_source(parent);
	}
	d->watchTransition(parent);
	obs_source_release(parent);
	if (current && d->follower) {
		d->follower(current);
	}
	const QString name = QString::fromUtf8(obs_source_get_name(current));
	obs_source_release(current);
	return name;
}

void FollowedScenes::select(const QString &name, const QString &uuid)
{
	OBSCanvas c = d->strong();
	if (!c) {
		return;
	}
	OBSSourceAutoRelease scene = d->scene(uuid, name);
	obs_source_t *current = d->isMain() ? (obs_frontend_preview_program_mode_active() ? obs_frontend_get_current_preview_scene()
											   : obs_frontend_get_current_scene())
					    : obs_canvas_get_channel(c, 0);
	obs_source_t *parent = nullptr;
	while (current && obs_source_get_type(current) == OBS_SOURCE_TYPE_TRANSITION) {
		obs_source_release(parent);
		parent = current;
		current = obs_transition_get_active_source(parent);
	}
	d->watchTransition(parent);
	if (scene && scene.Get() != current) {
		if (d->isMain()) {
			if (obs_frontend_preview_program_mode_active()) {
				obs_frontend_set_current_preview_scene(scene);
			} else {
				obs_frontend_set_current_scene(scene);
			}
		} else if (parent) {
			obs_transition_start(parent, OBS_TRANSITION_MODE_AUTO, 0, scene);
		} else {
			obs_canvas_set_channel(c, 0, scene);
		}
	}
	obs_source_release(current);
	obs_source_release(parent);
}

QStringList FollowedScenes::linkedSceneNames()
{
	auto engine = d->engine();
	return engine ? engine->linkedSceneNames() : QStringList();
}

QString FollowedScenes::freeSceneName(const QString &base)
{
	OBSCanvas c = d->strong();
	std::string name = base.isEmpty() ? obs_module_text("Scene") : base.toUtf8().constData();
	OBSSourceAutoRelease s = obs_canvas_get_source_by_name(c, name.c_str());
	int i = 0;
	while (s) {
		i++;
		name = obs_module_text("Scene");
		name += " ";
		name += std::to_string(i);
		s = obs_canvas_get_source_by_name(c, name.c_str());
	}
	return QString::fromStdString(name);
}

bool FollowedScenes::sceneExists(const QString &name)
{
	OBSCanvas c = d->strong();
	OBSSourceAutoRelease s = c ? obs_canvas_get_source_by_name(c, name.toUtf8().constData()) : nullptr;
	return s != nullptr;
}

void FollowedScenes::addScene(const QString &name, const QString &duplicate)
{
	OBSCanvas c = d->strong();
	if (!c || sceneExists(name)) {
		return;
	}
	const QByteArray utf8 = name.toUtf8();
	obs_source_t *new_scene = nullptr;
	if (!duplicate.isEmpty()) {
		OBSSourceAutoRelease orig = obs_canvas_get_source_by_name(c, duplicate.toUtf8().constData());
		if (auto origScene = obs_scene_from_source(orig)) {
			new_scene = obs_scene_get_source(obs_scene_duplicate(origScene, utf8.constData(), OBS_SCENE_DUP_REFS));
		}
		if (new_scene) {
			obs_source_save(new_scene);
			obs_source_load(new_scene);
		}
	}
	if (!new_scene) {
		new_scene = obs_scene_get_source(obs_canvas_scene_create(c, utf8.constData()));
		obs_source_load(new_scene);
		signal_handler_connect(obs_source_get_signal_handler(new_scene), "rename", Impl::sceneRenamedCb, this);
	}
	if (fiji_events_wanted()) {
		OBSDataAutoRelease data = obs_data_create();
		obs_data_set_string(data, "canvas", obs_canvas_get_name(c));
		obs_data_set_string(data, "name", obs_source_get_name(new_scene));
		obs_data_set_string(data, "uuid", obs_source_get_uuid(new_scene));
		fiji_emit_event("scene_added", data);
	}
	obs_source_release(new_scene);
}

void FollowedScenes::removeScene(const QString &uuid, const QString &name)
{
	OBSSourceAutoRelease s = d->scene(uuid, name);
	if (!s || !obs_source_is_scene(s)) {
		return;
	}
	obs_canvas_t *c = obs_source_get_canvas(s);
	const std::string canvasName = c ? obs_canvas_get_name(c) : "";
	obs_canvas_release(c);
	obs_source_remove(s);
	if (fiji_events_wanted()) {
		OBSDataAutoRelease data = obs_data_create();
		obs_data_set_string(data, "canvas", canvasName.c_str());
		obs_data_set_string(data, "name", obs_source_get_name(s));
		obs_data_set_string(data, "uuid", obs_source_get_uuid(s));
		fiji_emit_event("scene_removed", data);
	}
}

QString FollowedScenes::sceneName(const QString &uuid, const QString &name)
{
	OBSSourceAutoRelease s = d->scene(uuid, name);
	return s && obs_source_is_scene(s) ? QString::fromUtf8(obs_source_get_name(s)) : QString();
}

model::ScenesPort::RenameResult FollowedScenes::rename(const QString &uuid, const QString &name, const QString &newName,
						       bool alsoGlobal)
{
	OBSSourceAutoRelease source = d->scene(uuid, name);
	if (!source || newName == name) {
		return RenameResult::Same;
	}
	OBSCanvas c = d->strong();
	const QByteArray utf8 = newName.toUtf8();
	OBSSourceAutoRelease taken = c ? obs_canvas_get_source_by_name(c, utf8.constData()) : nullptr;
	if (!taken && alsoGlobal) {
		taken = obs_get_source_by_name(utf8.constData());
	}
	if (taken) {
		return RenameResult::Taken;
	}
	obs_source_set_name(source, utf8.constData());
	return RenameResult::Renamed;
}

void FollowedScenes::screenshot(const QString &uuid, const QString &name)
{
	OBSSourceAutoRelease s = d->scene(uuid, name);
	if (s) {
		obs_frontend_take_source_screenshot(s);
	}
}

void FollowedScenes::openFilters(const QString &uuid, const QString &name)
{
	OBSSourceAutoRelease s = d->scene(uuid, name);
	if (s) {
		obs_frontend_open_source_filters(s);
	}
}

model::SceneOverride FollowedScenes::sceneOverride(const QString &uuid, const QString &name)
{
	model::SceneOverride o;
	OBSSourceAutoRelease s = d->scene(uuid, name);
	OBSDataAutoRelease ps = obs_source_get_private_settings(s);
	obs_data_set_default_int(ps, "transition_duration", 300);
	obs_data_set_default_bool(ps, "show_in_multiview", true);
	o.transition = QString::fromUtf8(obs_data_get_string(ps, "transition"));
	o.duration = (int)obs_data_get_int(ps, "transition_duration");
	o.showInMultiview = obs_data_get_bool(ps, "show_in_multiview");
	return o;
}

QStringList FollowedScenes::overrideChoices(const QString &current)
{
	if (auto engine = d->engine()) {
		return engine->transitionNames();
	}
	QStringList names;
	if (d->isMain()) {
		obs_frontend_source_list transitions = {};
		obs_frontend_get_transitions(&transitions);
		for (size_t i = 0; i < transitions.sources.num; i++) {
			names.append(QString::fromUtf8(obs_source_get_name(transitions.sources.array[i])));
		}
		obs_frontend_source_list_free(&transitions);
	} else if (!current.isEmpty()) {
		names.append(current);
	}
	return names;
}

void FollowedScenes::setOverrideTransition(const QString &uuid, const QString &name, const QString &transition)
{
	OBSSourceAutoRelease s = d->scene(uuid, name);
	OBSDataAutoRelease ps = obs_source_get_private_settings(s);
	obs_data_set_string(ps, "transition", transition.toUtf8().constData());
}

void FollowedScenes::setOverrideDuration(const QString &uuid, const QString &name, int ms)
{
	OBSSourceAutoRelease s = d->scene(uuid, name);
	OBSDataAutoRelease ps = obs_source_get_private_settings(s);
	obs_data_set_int(ps, "transition_duration", ms);
}

void FollowedScenes::setShowInMultiview(const QString &uuid, const QString &name, bool show)
{
	OBSSourceAutoRelease s = d->scene(uuid, name);
	OBSDataAutoRelease ps = obs_source_get_private_settings(s);
	obs_data_set_bool(ps, "show_in_multiview", show);
}

QVector<model::LinkCandidate> FollowedScenes::linkCandidates(const QString &sceneName)
{
	auto engine = d->engine();
	return engine ? engine->linkCandidates(sceneName) : QVector<model::LinkCandidate>();
}

void FollowedScenes::setLinkedScene(const QString &mainSceneUuid, const QString &linkedScene)
{
	if (auto engine = d->engine()) {
		engine->setLinkedScene(mainSceneUuid, linkedScene);
	}
}

void FollowedScenes::showOnMain(const QString &uuid, const QString &name)
{
	OBSSourceAutoRelease s = d->scene(uuid, name);
	if (!s) {
		return;
	}
	if (obs_frontend_preview_program_mode_active()) {
		obs_frontend_set_current_preview_scene(s);
	} else {
		obs_frontend_set_current_scene(s);
	}
}

} // namespace fiji::obs
