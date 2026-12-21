#include "canvas-scenes.hpp"
#include "scene-undo.hpp"
#include "transition-port.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <obs.hpp>
#include <util/config-file.h>
#include <util/dstr.h>

#include <QFileInfo>
#include <QMetaObject>
#include <QPointer>
#include <QUrlQuery>

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

// The plugin's events (src/app/fiji-events.hpp, implemented by the app).
void fiji_emit_event(const char *event, obs_data_t *data);
bool fiji_events_wanted();
// The profile's settings, for the components canvas's layout (src/app/plugin.cpp).
extern obs_data_t *current_profile_config;

namespace fiji::obs {

namespace {
QVector<CanvasScenes *> &registry()
{
	static QVector<CanvasScenes *> list;
	return list;
}

QString text(const char *key)
{
	return QString::fromUtf8(obs_frontend_get_locale_string(key));
}
} // namespace

struct CanvasScenes::Impl {
	CanvasScenes *self = nullptr;
	CanvasEditorShared state; // settings, canvas, scene (edited), size, studio mode, ...
	std::string canvasName;
	obs_scene_t *programScene = nullptr;
	OBSWeakSource source; // what the canvas outputs: a scene, or a transition in front of it
	OBSWeakSource previewShowing;
	std::vector<OBSSource> transitions;
	QString selectedTransition; // the one picked in the UI; an override switches back to it
	bool studioSwap = false;
	QString currentSceneName;
	obs_hotkey_id transitionHotkey = OBS_INVALID_HOTKEY_ID;
	obs_hotkey_id studioModeHotkey = OBS_INVALID_HOTKEY_ID;
	std::function<QStringList()> sceneOrder;
	std::unique_ptr<TransitionSet> transitionSet;

	obs_data_t *&settings = state.settings;
	obs_scene_t *&scene = state.scene;
	obs_canvas_t *&canvas = state.canvas;
	uint32_t &canvas_width = state.canvas_width;
	uint32_t &canvas_height = state.canvas_height;
	bool &studioMode = state.studioMode;

	void setUpCanvas();
	bool releaseVideo();
	bool restoreVideo();
	void registerHotkeys();
	void watchScene(obs_source_t *scene);
	void setProgramScene(obs_source_t *s, bool transition);
	void setEditScene(obs_source_t *s, const QString &name);
	void updatePreviewShowing();
	bool swapTransition(obs_source_t *transition);
	obs_source_t *transitionNamed(const QString &name) const;
	void loadTransitions();
	void emitSceneEvent(const char *event, const QString &oldName, const QString &newName);
	obs_source_t *sceneNamed(const QString &name) const; // a new reference, or null
	void appendTransition(obs_source_t *t);

	static void sourceAdded(void *data, calldata_t *cd);
	static void sourceRenamed(void *data, calldata_t *cd);
	static void sourceRemoved(void *data, calldata_t *cd);
	static void overrideStopped(void *data, calldata_t *cd);
	static void saveLoad(obs_data_t *save_data, bool saving, void *data);
	static void selectSceneHotkey(void *data, obs_hotkey_id, obs_hotkey_t *key, bool pressed);
};

static enum video_format formatNamed(const std::string &cf)
{
	if (cf == "NV12") {
		return VIDEO_FORMAT_NV12;
	} else if (cf == "I420") {
		return VIDEO_FORMAT_I420;
	} else if (cf == "I444") {
		return VIDEO_FORMAT_I444;
	} else if (cf == "P010") {
		return VIDEO_FORMAT_P010;
	} else if (cf == "I010") {
		return VIDEO_FORMAT_I010;
	} else if (cf == "P216") {
		return VIDEO_FORMAT_P216;
	} else if (cf == "P416") {
		return VIDEO_FORMAT_P416;
	} else if (cf == "BGRA" || cf == "RGBA") {
		return VIDEO_FORMAT_BGRA;
	}
	return VIDEO_FORMAT_NONE;
}

// A Fiji canvas: found by name or uuid (dropping one that is not ours), or made, and kept at the settings' size.
void CanvasScenes::Impl::setUpCanvas()
{
	canvas_width = (uint32_t)obs_data_get_int(settings, "width");
	if (canvas_width < 1) {
		canvas_width = 1080;
	}
	canvas_height = (uint32_t)obs_data_get_int(settings, "height");
	if (canvas_height < 1) {
		canvas_height = 1920;
	}
	canvasName = obs_data_get_string(settings, "name");
	if (canvasName.empty()) {
		canvasName = "Vertical";
	}

	canvas = obs_get_canvas_by_name(canvasName.c_str());
	if (canvas && obs_canvas_removed(canvas)) {
		obs_canvas_release(canvas);
		canvas = nullptr;
	} else if (canvas && obs_canvas_get_flags(canvas) != PROGRAM) {
		obs_frontend_remove_canvas(canvas);
		obs_canvas_remove(canvas);
		obs_canvas_release(canvas);
		canvas = nullptr;
	}
	if (!canvas) {
		canvas = obs_get_canvas_by_uuid(obs_data_get_string(settings, "uuid"));
		if (canvas) {
			if (obs_canvas_removed(canvas)) {
				obs_canvas_release(canvas);
				canvas = nullptr;
			} else if (obs_canvas_get_flags(canvas) != PROGRAM) {
				obs_frontend_remove_canvas(canvas);
				obs_canvas_remove(canvas);
				obs_canvas_release(canvas);
				canvas = nullptr;
			} else {
				std::string name = obs_canvas_get_name(canvas);
				if (name != canvasName) {
					obs_canvas_set_name(canvas, canvasName.c_str());
				}
			}
		}
	}
	const auto vf = formatNamed(obs_data_get_string(settings, "color_format"));
	const bool wantSuspended = obs_data_get_bool(settings, "suspended");
	if (canvas) {
		obs_video_info ovi;
		if (!wantSuspended &&
		    (!obs_canvas_get_video_info(canvas, &ovi) ||
		    (ovi.base_width != canvas_width || ovi.base_height != canvas_height || ovi.output_width != canvas_width ||
		     ovi.output_height != canvas_height || (vf != VIDEO_FORMAT_NONE && ovi.output_format != vf)))) {
			obs_get_video_info(&ovi);
			ovi.base_height = canvas_height;
			ovi.base_width = canvas_width;
			ovi.output_height = canvas_height;
			ovi.output_width = canvas_width;
			if (vf != VIDEO_FORMAT_NONE) {
				ovi.output_format = vf;
			}
			if (obs_canvas_reset_video(canvas, &ovi)) {
				blog(LOG_INFO, "[Fiji Suite] Canvas '%s' reset video %ux%u", obs_canvas_get_name(canvas),
				     canvas_width, canvas_height);
			} else {
				blog(LOG_ERROR, "[Fiji Suite] Failed to reset video on canvas '%s'", obs_canvas_get_name(canvas));
			}
		}
		if (strcmp(obs_data_get_string(settings, "uuid"), "") == 0) {
			obs_data_set_string(settings, "uuid", obs_canvas_get_uuid(canvas));
		}
	} else {
		obs_video_info ovi;
		obs_get_video_info(&ovi);
		ovi.base_height = canvas_height;
		ovi.base_width = canvas_width;
		ovi.output_height = canvas_height;
		ovi.output_width = canvas_width;
		if (vf != VIDEO_FORMAT_NONE) {
			ovi.output_format = vf;
		}
		canvas = obs_frontend_add_canvas(canvasName.c_str(), &ovi, PROGRAM);
		blog(LOG_INFO, "[Fiji Suite] Add frontend canvas '%s' %ux%u", canvasName.c_str(), canvas_width, canvas_height);
		if (canvas) {
			obs_data_set_string(settings, "uuid", obs_canvas_get_uuid(canvas));
			obs_data_set_int(settings, "width", canvas_width);
			obs_data_set_int(settings, "height", canvas_height);
		}
	}
	if (canvas) {
		signal_handler_connect(obs_canvas_get_signal_handler(canvas), "source_add", sourceAdded, self);
		if (wantSuspended) {
			releaseVideo(); // a suspended canvas keeps its scenes but not its render targets
		}
	}
}

// Frees the canvas's video mix (its render textures and colour conversion) without removing the canvas or its scenes.
// libobs refuses while an output reads the canvas. Passing no video info is how obs_canvas_reset_video drops the mix.
bool CanvasScenes::Impl::releaseVideo()
{
	if (!canvas) {
		return false;
	}
	if (!obs_canvas_has_video(canvas)) {
		return true;
	}
	if (!obs_canvas_reset_video(canvas, nullptr) || obs_canvas_has_video(canvas)) {
		blog(LOG_WARNING, "[Fiji Suite] Canvas '%s' could not release its video", obs_canvas_get_name(canvas));
		return false;
	}
	blog(LOG_INFO, "[Fiji Suite] Canvas '%s' suspended, video released", obs_canvas_get_name(canvas));
	return true;
}

bool CanvasScenes::Impl::restoreVideo()
{
	if (!canvas) {
		return false;
	}
	if (obs_canvas_has_video(canvas)) {
		return true;
	}
	obs_video_info ovi;
	obs_get_video_info(&ovi);
	ovi.base_width = ovi.output_width = canvas_width;
	ovi.base_height = ovi.output_height = canvas_height;
	const auto vf = formatNamed(obs_data_get_string(settings, "color_format"));
	if (vf != VIDEO_FORMAT_NONE) {
		ovi.output_format = vf;
	}
	if (!obs_canvas_reset_video(canvas, &ovi)) {
		blog(LOG_ERROR, "[Fiji Suite] Failed to restore video on canvas '%s'", obs_canvas_get_name(canvas));
		return false;
	}
	blog(LOG_INFO, "[Fiji Suite] Canvas '%s' resumed %ux%u", obs_canvas_get_name(canvas), canvas_width, canvas_height);
	return true;
}

bool CanvasScenes::suspended() const
{
	return d->settings && obs_data_get_bool(d->settings, "suspended");
}

bool CanvasScenes::setSuspended(bool on, QString *problem)
{
	if (!d->settings || !d->canvas) {
		if (problem) {
			*problem = QStringLiteral("NotSuspendable"); // the components canvas follows the scene collection
		}
		return false;
	}
	if (on) {
		const auto verdict = model::suspendVerdict(obs_canvas_has_video(d->canvas), obs_canvas_video_active(d->canvas));
		if (verdict == model::SuspendVerdict::Busy) {
			if (problem) {
				*problem = QStringLiteral("CanvasBusy");
			}
			return false;
		}
		if (!d->releaseVideo()) {
			if (problem) {
				*problem = QStringLiteral("CanvasBusy");
			}
			return false;
		}
	} else if (!d->restoreVideo()) {
		if (problem) {
			*problem = QStringLiteral("ResumeFailed");
		}
		return false;
	}
	obs_data_set_bool(d->settings, "suspended", on);
	return true;
}

CanvasScenes::CanvasScenes(obs_data *settings, QObject *parent) : QObject(parent), d(std::make_unique<Impl>())
{
	d->self = this;
	d->settings = settings;
	d->setUpCanvas();
	d->studioSwap = obs_data_get_bool(settings, "studio_swap");
	d->state.locked = obs_data_get_bool(settings, "preview_locked");
	d->loadTransitions();
	d->registerHotkeys();
	registry().append(this);
	obs_frontend_add_save_callback(Impl::saveLoad, d.get());
}

CanvasScenes::CanvasScenes(const QString &canvasName, QObject *parent) : QObject(parent), d(std::make_unique<Impl>())
{
	d->self = this;
	d->canvasName = canvasName.toStdString();
	registry().append(this);
	obs_frontend_add_save_callback(Impl::saveLoad, d.get());
}

CanvasScenes::~CanvasScenes()
{
	registry().removeAll(this);
	obs_frontend_remove_save_callback(Impl::saveLoad, d.get());
	d->studioMode = false;
	d->updatePreviewShowing();
	if (d->transitionHotkey != OBS_INVALID_HOTKEY_ID) {
		obs_hotkey_unregister(d->transitionHotkey);
	}
	if (d->studioModeHotkey != OBS_INVALID_HOTKEY_ID) {
		obs_hotkey_unregister(d->studioModeHotkey);
	}
	if (d->settings) {
		saveTransitionsAndHotkeys();
	}
	obs_data_release(d->settings);
	if (d->canvas) {
		if (auto sh = obs_canvas_get_signal_handler(d->canvas)) {
			signal_handler_disconnect(sh, "source_add", Impl::sourceAdded, this);
		}
	}
	obs_canvas_release(d->canvas);

	obs_source_t *oldTransition = obs_weak_source_get_source(d->source);
	if (oldTransition && obs_source_get_type(oldTransition) == OBS_SOURCE_TYPE_TRANSITION) {
		d->source = nullptr;
		signal_handler_disconnect(obs_source_get_signal_handler(oldTransition), "transition_stop", Impl::overrideStopped,
					  this);
		obs_source_dec_showing(oldTransition);
		obs_source_dec_active(oldTransition);
	}
	obs_source_release(oldTransition);
	d->transitions.clear();
}

QVector<CanvasScenes *> CanvasScenes::all()
{
	return registry();
}

CanvasScenes *CanvasScenes::named(const QString &name)
{
	for (auto c : registry()) {
		if (c->canvas() && name.compare(c->name(), Qt::CaseInsensitive) == 0) {
			return c;
		}
	}
	return nullptr;
}

bool CanvasScenes::hasSettings() const
{
	return d->settings != nullptr;
}

obs_canvas *CanvasScenes::canvas() const
{
	return d->canvas;
}

obs_data *CanvasScenes::settings() const
{
	return d->settings;
}

QString CanvasScenes::name() const
{
	return d->canvas ? QString::fromUtf8(obs_canvas_get_name(d->canvas)) : QString::fromStdString(d->canvasName);
}

QString CanvasScenes::uuid() const
{
	return d->canvas ? QString::fromUtf8(obs_canvas_get_uuid(d->canvas)) : QString();
}

uint32_t CanvasScenes::width() const
{
	return d->canvas_width;
}

uint32_t CanvasScenes::height() const
{
	return d->canvas_height;
}

long long CanvasScenes::color() const
{
	return d->settings ? obs_data_get_int(d->settings, "color") : 0;
}

CanvasEditorShared &CanvasScenes::editorState()
{
	return d->state;
}

obs_weak_source *CanvasScenes::shown() const
{
	return d->source;
}

QSize CanvasScenes::shownSize() const
{
	OBSSource s = OBSGetStrongRef(d->source);
	return QSize(int(obs_source_get_width(s)), int(obs_source_get_height(s)));
}

QSize CanvasScenes::shownBaseSize() const
{
	OBSSource s = OBSGetStrongRef(d->source);
	return QSize(int(obs_source_get_base_width(s)), int(obs_source_get_base_height(s)));
}

void CanvasScenes::updateSettings(obs_data *s)
{
	if (s) {
		obs_data_release(d->settings);
		d->settings = s;
	}
	d->canvas_width = (uint32_t)obs_data_get_int(d->settings, "width");
	if (d->canvas_width < 1) {
		d->canvas_width = 1080;
	}
	d->canvas_height = (uint32_t)obs_data_get_int(d->settings, "height");
	if (d->canvas_height < 1) {
		d->canvas_height = 1920;
	}
	obs_video_info ovi;
	if (obs_canvas_get_video_info(d->canvas, &ovi) &&
	    (ovi.base_width != d->canvas_width || ovi.base_height != d->canvas_height || ovi.output_width != d->canvas_width ||
	     ovi.output_height != d->canvas_height)) {
		obs_get_video_info(&ovi);
		ovi.base_height = d->canvas_height;
		ovi.base_width = d->canvas_width;
		ovi.output_height = d->canvas_height;
		ovi.output_width = d->canvas_width;
		if (obs_canvas_reset_video(d->canvas, &ovi)) {
			blog(LOG_INFO, "[Fiji Suite] Canvas '%s' reset video %ux%u", obs_canvas_get_name(d->canvas),
			     d->canvas_width, d->canvas_height);
		} else {
			blog(LOG_ERROR, "[Fiji Suite] Failed to reset video on canvas '%s'", obs_canvas_get_name(d->canvas));
		}
	}
}

void CanvasScenes::Impl::registerHotkeys()
{
	const QString canvasTitle = QString::fromUtf8(obs_canvas_get_name(canvas));
	std::string hotkeyName = "FijiSuiteTransition";
	hotkeyName += obs_canvas_get_name(canvas);
	transitionHotkey = obs_hotkey_register_frontend(
		hotkeyName.c_str(), QString::fromUtf8(obs_module_text("TransitionHotkey")).arg(canvasTitle).toUtf8().constData(),
		[](void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed) {
			if (pressed) {
				auto engine = static_cast<CanvasScenes *>(data);
				QMetaObject::invokeMethod(engine, [engine] { engine->transitionToProgram(); }, Qt::QueuedConnection);
			}
		},
		self);
	OBSDataArrayAutoRelease transitionKeys = obs_data_get_array(settings, "transition_hotkey");
	obs_hotkey_load(transitionHotkey, transitionKeys);

	hotkeyName = "FijiSuiteStudioMode";
	hotkeyName += obs_canvas_get_name(canvas);
	studioModeHotkey = obs_hotkey_register_frontend(
		hotkeyName.c_str(), QString::fromUtf8(obs_module_text("StudioModeHotkey")).arg(canvasTitle).toUtf8().constData(),
		[](void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed) {
			if (pressed) {
				auto engine = static_cast<CanvasScenes *>(data);
				QMetaObject::invokeMethod(
					engine, [engine] { engine->setStudioMode(!engine->studioMode()); }, Qt::QueuedConnection);
			}
		},
		self);
	OBSDataArrayAutoRelease studioKeys = obs_data_get_array(settings, "studio_mode_hotkey");
	obs_hotkey_load(studioModeHotkey, studioKeys);
}

void CanvasScenes::Impl::selectSceneHotkey(void *data, obs_hotkey_id, obs_hotkey_t *key, bool pressed)
{
	if (!pressed) {
		return;
	}
	auto engine = static_cast<CanvasScenes *>(data);
	auto potential_source = (obs_weak_source_t *)obs_hotkey_get_registerer(key);
	OBSSourceAutoRelease source = obs_weak_source_get_source(potential_source);
	if (source) {
		const QString name = QString::fromUtf8(obs_source_get_name(source));
		QPointer<CanvasScenes> guard(engine);
		QMetaObject::invokeMethod(engine, [guard, name] {
			if (guard)
				guard->switchScene(name, true);
		});
	}
}

// A scene of this canvas: OBS's "select scene" hotkey, and its renames and removal.
void CanvasScenes::Impl::watchScene(obs_source_t *src)
{
	std::string ssn = obs_canvas_get_name(canvas);
	ssn += " ";
	ssn += obs_frontend_get_locale_string("Basic.Hotkeys.SelectScene");
	obs_hotkey_register_source(src, "OBSBasic.SelectScene", ssn.c_str(), selectSceneHotkey, self);
	auto sh = obs_source_get_signal_handler(src);
	signal_handler_connect(sh, "rename", sourceRenamed, self);
	signal_handler_connect(sh, "remove", sourceRemoved, self);
}

QVector<CanvasScenes::Scene> CanvasScenes::loadScenes()
{
	struct Entry {
		Scene scene;
		int order;
	};
	std::vector<Entry> entries;
	struct Ctx {
		Impl *d;
		std::vector<Entry> *entries;
	} ctx{d.get(), &entries};
	obs_canvas_enum_scenes(
		d->canvas,
		[](void *param, obs_source_t *src) {
			auto c = static_cast<Ctx *>(param);
			c->d->watchScene(src);
			OBSDataAutoRelease settings = obs_source_get_settings(src);
			Scene s{QString::fromUtf8(obs_source_get_name(src)), QString::fromUtf8(obs_source_get_uuid(src)),
				obs_data_get_bool(settings, "canvas_active")};
			c->entries->push_back({s, (int)obs_data_get_int(settings, "order")});
			return true;
		},
		&ctx);
	std::stable_sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) { return a.order < b.order; });
	QVector<Scene> out;
	for (const auto &e : entries) {
		out.append(e.scene);
	}
	return out;
}

QString CanvasScenes::programSceneName() const
{
	return QString::fromUtf8(obs_source_get_name(obs_scene_get_source(d->programScene)));
}

QString CanvasScenes::previewSceneName() const
{
	return d->currentSceneName;
}

obs_scene *CanvasScenes::editScene() const
{
	return d->scene;
}

bool CanvasScenes::studioMode() const
{
	return d->studioMode;
}

bool CanvasScenes::studioSwap() const
{
	return d->studioSwap;
}

void CanvasScenes::setStudioSwap(bool swap)
{
	d->studioSwap = swap;
	if (d->settings) {
		obs_data_set_bool(d->settings, "studio_swap", swap);
	}
}

obs_source_t *CanvasScenes::Impl::sceneNamed(const QString &name) const
{
	return canvas ? obs_canvas_get_source_by_name(canvas, name.toUtf8().constData()) : nullptr;
}

void CanvasScenes::Impl::emitSceneEvent(const char *event, const QString &oldName, const QString &newName)
{
	if (!fiji_events_wanted() || oldName == newName) {
		return;
	}
	OBSDataAutoRelease data = obs_data_create();
	obs_data_set_int(data, "width", canvas_width);
	obs_data_set_int(data, "height", canvas_height);
	obs_data_set_string(data, "canvas", obs_canvas_get_name(canvas));
	obs_data_set_string(data, "old_scene", oldName.toUtf8().constData());
	obs_data_set_string(data, "new_scene", newName.toUtf8().constData());
	fiji_emit_event(event, data);
}

void CanvasScenes::setStudioMode(bool enabled)
{
	if (!d->settings || d->studioMode == enabled) {
		return;
	}
	d->studioMode = enabled;
	obs_data_set_bool(d->settings, "studio_mode", enabled);
	if (!enabled && d->programScene != d->scene) {
		// leaving studio mode: the preview goes back to showing what is live
		if (d->programScene) {
			auto program = obs_scene_get_source(d->programScene);
			d->setEditScene(program, QString::fromUtf8(obs_source_get_name(program)));
		} else {
			d->setProgramScene(obs_scene_get_source(d->scene), false);
		}
	}
	d->updatePreviewShowing();
	if (fiji_events_wanted()) {
		OBSDataAutoRelease data = obs_data_create();
		obs_data_set_string(data, "canvas", obs_canvas_get_name(d->canvas));
		obs_data_set_bool(data, "enabled", enabled);
		fiji_emit_event("studio_mode_changed", data);
	}
	emit studioModeChanged(enabled);
}

// The preview scene is not on the canvas output in studio mode, so it is marked as showing here to keep its sources
// rendering.
void CanvasScenes::Impl::updatePreviewShowing()
{
	OBSSource old = OBSGetStrongRef(previewShowing);
	obs_source_t *want = studioMode ? obs_scene_get_source(scene) : nullptr;
	if (old == want) {
		return;
	}
	if (old) {
		obs_source_dec_showing(old);
	}
	if (want) {
		obs_source_inc_showing(want);
	}
	previewShowing = OBSGetWeakRef(want);
}

void CanvasScenes::Impl::setProgramScene(obs_source_t *s, bool transition)
{
	auto oldProgram = obs_scene_get_source(programScene);
	if (s == oldProgram) {
		return;
	}
	const QString oldProgramName = QString::fromUtf8(obs_source_get_name(oldProgram));
	if (!source || obs_weak_source_references_source(source, oldProgram)) {
		source = OBSGetWeakRef(s);
		if (canvas) {
			obs_canvas_set_channel(canvas, 0, s);
		}
	} else {
		OBSSource oldSource = OBSGetStrongRef(source);
		if (oldSource && obs_source_get_type(oldSource) == OBS_SOURCE_TYPE_TRANSITION) {
			OBSDataAutoRelease private_settings = s ? obs_source_get_private_settings(s) : nullptr;
			obs_source_t *override_transition =
				transitionNamed(QString::fromUtf8(obs_data_get_string(private_settings, "transition")));
			if (swapTransition(override_transition)) {
				oldSource = OBSGetStrongRef(source);
				signal_handler_connect(obs_source_get_signal_handler(oldSource), "transition_stop", overrideStopped,
						       self);
			}
			int duration = 0;
			if (override_transition) {
				duration = (int)obs_data_get_int(private_settings, "transition_duration");
			}
			if (duration <= 0) {
				duration = obs_frontend_get_transition_duration();
			}
			auto sourceA = obs_transition_get_source(oldSource, OBS_TRANSITION_SOURCE_A);
			if (sourceA != oldProgram) {
				obs_transition_set(oldSource, oldProgram);
			}
			obs_source_release(sourceA);
			if (transition) {
				obs_transition_start(oldSource, OBS_TRANSITION_MODE_AUTO, duration, s);
			} else {
				obs_transition_set(oldSource, s);
			}
		} else {
			source = OBSGetWeakRef(s);
			if (canvas) {
				obs_canvas_set_channel(canvas, 0, s);
			}
		}
	}
	programScene = obs_scene_from_source(s);
	emitSceneEvent("switch_scene", oldProgramName, QString::fromUtf8(obs_source_get_name(s)));
}

void CanvasScenes::Impl::setEditScene(obs_source_t *s, const QString &sceneName)
{
	if (s == obs_scene_get_source(scene)) {
		return;
	}
	scene = obs_scene_from_source(s);
	updatePreviewShowing();
	const QString oldName = currentSceneName;
	if (!sceneName.isEmpty()) {
		currentSceneName = sceneName;
		emit self->previewChanged(sceneName);
	}
	emit self->editSceneChanged(s);
	emitSceneEvent("preview_scene_changed", oldName, currentSceneName);
}

void CanvasScenes::switchScene(const QString &name, bool transition)
{
	OBSSourceAutoRelease s = name.isEmpty() ? nullptr : d->sceneNamed(name);
	if (!obs_source_is_scene(s) && !name.isEmpty()) {
		return;
	}
	d->setProgramScene(s, transition);
	// in studio mode the preview keeps its own scene; an empty name means a scene in use was removed, clearing both
	if (!d->studioMode || name.isEmpty()) {
		d->setEditScene(s, name);
	}
}

void CanvasScenes::selectScene(const QString &name)
{
	OBSSourceAutoRelease s = d->sceneNamed(name);
	if (!obs_source_is_scene(s)) {
		return;
	}
	if (!d->studioMode || !d->programScene) {
		d->setProgramScene(s, true);
	}
	d->setEditScene(s, name);
}

void CanvasScenes::transitionToProgram()
{
	if (!d->studioMode || !d->scene) {
		return;
	}
	// keep the outgoing scene alive across the switch so it can go back into the preview
	OBSSource previous = obs_scene_get_source(d->programScene);
	d->setProgramScene(obs_scene_get_source(d->scene), true);
	if (d->studioSwap && previous) {
		d->setEditScene(previous, QString::fromUtf8(obs_source_get_name(previous)));
	}
}

QString CanvasScenes::freeSceneName(const QString &base) const
{
	std::string name = base.isEmpty() ? obs_module_text("Scene") : base.toUtf8().constData();
	OBSSourceAutoRelease s = obs_canvas_get_source_by_name(d->canvas, name.c_str());
	int i = 0;
	while (s) {
		i++;
		name = obs_module_text("Scene");
		name += " ";
		name += std::to_string(i);
		s = obs_canvas_get_source_by_name(d->canvas, name.c_str());
	}
	return QString::fromStdString(name);
}

bool CanvasScenes::sceneExists(const QString &name) const
{
	OBSSourceAutoRelease s = d->sceneNamed(name);
	return s != nullptr;
}

bool CanvasScenes::addScene(const QString &name, const QString &duplicateOf)
{
	if (sceneExists(name)) {
		return false;
	}
	const QByteArray utf8 = name.toUtf8();
	obs_source_t *new_scene = nullptr;
	if (!duplicateOf.isEmpty()) {
		OBSSourceAutoRelease origSceneSource = d->sceneNamed(duplicateOf);
		if (auto origScene = obs_scene_from_source(origSceneSource)) {
			new_scene = obs_scene_get_source(obs_scene_duplicate(origScene, utf8.constData(), OBS_SCENE_DUP_REFS));
		}
		if (new_scene) {
			obs_source_save(new_scene);
			obs_source_load(new_scene);
		}
	}
	if (!new_scene) {
		obs_scene_t *ns = obs_canvas_scene_create(d->canvas, utf8.constData());
		new_scene = obs_scene_get_source(ns);
		obs_source_load(new_scene);
		d->watchScene(new_scene);
	}
	if (fiji_events_wanted()) {
		OBSDataAutoRelease data = obs_data_create();
		obs_data_set_string(data, "canvas", obs_canvas_get_name(d->canvas));
		obs_data_set_string(data, "name", obs_source_get_name(new_scene));
		obs_data_set_string(data, "uuid", obs_source_get_uuid(new_scene));
		fiji_emit_event("scene_added", data);
	}
	const QString added = QString::fromUtf8(obs_source_get_name(new_scene));
	obs_source_release(new_scene);
	selectScene(added);
	return true;
}

bool CanvasScenes::removeScene(const QString &name)
{
	OBSSourceAutoRelease s = d->sceneNamed(name);
	if (!s || !obs_source_is_scene(s)) {
		return false;
	}
	obs_source_remove(s);
	if (fiji_events_wanted()) {
		OBSDataAutoRelease data = obs_data_create();
		obs_data_set_string(data, "canvas", obs_canvas_get_name(d->canvas));
		obs_data_set_string(data, "name", obs_source_get_name(s));
		obs_data_set_string(data, "uuid", obs_source_get_uuid(s));
		fiji_emit_event("scene_removed", data);
	}
	return true;
}

CanvasScenes::RenameResult CanvasScenes::renameScene(const QString &oldName, const QString &newName, bool alsoGlobal)
{
	if (oldName == newName) {
		return RenameResult::Same;
	}
	OBSSourceAutoRelease source = d->sceneNamed(oldName);
	if (!source && alsoGlobal) {
		source = obs_get_source_by_name(oldName.toUtf8().constData());
	}
	if (!source) {
		return RenameResult::Same;
	}
	const QByteArray utf8 = newName.toUtf8();
	OBSSourceAutoRelease taken = obs_canvas_get_source_by_name(d->canvas, utf8.constData());
	if (!taken && alsoGlobal) {
		taken = obs_get_source_by_name(utf8.constData());
	}
	if (taken) {
		return RenameResult::Taken;
	}
	obs_source_set_name(source, utf8.constData());
	return RenameResult::Renamed;
}

void CanvasScenes::saveCollection()
{
	obs_frontend_save();
}

void CanvasScenes::setSceneOrder(std::function<QStringList()> order)
{
	d->sceneOrder = std::move(order);
}

// ---- OBS's signals (on its threads; the engine's signals go out on the UI thread) ---------------------------------
void CanvasScenes::Impl::sourceAdded(void *data, calldata_t *cd)
{
	auto engine = static_cast<CanvasScenes *>(data);
	auto source = static_cast<obs_source_t *>(calldata_ptr(cd, "source"));
	if (!obs_source_is_scene(source)) {
		return;
	}
	obs_canvas_t *c = obs_source_get_canvas(source);
	obs_canvas_release(c);
	if (!c || c != engine->d->canvas) {
		return;
	}
	const QString name = QString::fromUtf8(obs_source_get_name(source));
	if (name.isEmpty()) {
		return;
	}
	QPointer<CanvasScenes> guard(engine);
	QMetaObject::invokeMethod(engine, [guard, name] {
		if (!guard)
			return;
		OBSSourceAutoRelease scene = guard->d->sceneNamed(name);
		if (!scene)
			return;
		guard->d->watchScene(scene);
		emit guard->sceneAdded(name);
	});
}

void CanvasScenes::Impl::sourceRenamed(void *data, calldata_t *cd)
{
	auto engine = static_cast<CanvasScenes *>(data);
	const QString prevName = QString::fromUtf8(calldata_string(cd, "prev_name"));
	const QString newName = QString::fromUtf8(calldata_string(cd, "new_name"));
	auto source = static_cast<obs_source_t *>(calldata_ptr(cd, "source"));
	if (!source || !obs_source_is_scene(source)) {
		return;
	}
	// links from main canvas scenes follow the rename
	obs_frontend_source_list scenes = {};
	obs_frontend_get_scenes(&scenes);
	for (size_t i = 0; i < scenes.sources.num; i++) {
		OBSDataAutoRelease ss = obs_source_get_settings(scenes.sources.array[i]);
		OBSDataArrayAutoRelease c = obs_data_get_array(ss, "canvas");
		if (!c) {
			continue;
		}
		const auto count = obs_data_array_count(c);
		for (size_t j = 0; j < count; j++) {
			OBSDataAutoRelease item = obs_data_array_item(c, j);
			if (QString::fromUtf8(obs_data_get_string(item, "scene")) == prevName) {
				obs_data_set_string(item, "scene", calldata_string(cd, "new_name"));
			}
		}
	}
	obs_frontend_source_list_free(&scenes);
	QPointer<CanvasScenes> guard(engine);
	QMetaObject::invokeMethod(engine, [guard, prevName, newName] {
		if (guard)
			emit guard->sceneRenamed(prevName, newName);
	});
}

void CanvasScenes::Impl::sourceRemoved(void *data, calldata_t *cd)
{
	auto engine = static_cast<CanvasScenes *>(data);
	auto source = static_cast<obs_source_t *>(calldata_ptr(cd, "source"));
	if (!obs_source_is_scene(source)) {
		return;
	}
	obs_canvas_t *c = obs_source_get_canvas(source);
	obs_canvas_release(c);
	if (!c || c != engine->d->canvas) {
		return;
	}
	auto d = engine->d.get();
	QPointer<CanvasScenes> guard(engine);
	if (obs_weak_source_references_source(d->source, source) || source == obs_scene_get_source(d->scene) ||
	    source == obs_scene_get_source(d->programScene)) {
		QMetaObject::invokeMethod(engine, [guard] {
			if (guard)
				guard->switchScene(QString(), false);
		});
	}
	const QString name = QString::fromUtf8(obs_source_get_name(source));
	if (name.isEmpty()) {
		return;
	}
	QMetaObject::invokeMethod(engine, [guard, name] {
		if (guard)
			emit guard->sceneRemoved(name);
	});
}

void CanvasScenes::Impl::overrideStopped(void *data, calldata_t *)
{
	auto engine = static_cast<CanvasScenes *>(data);
	QPointer<CanvasScenes> guard(engine);
	QMetaObject::invokeMethod(
		engine,
		[guard] {
			if (guard)
				guard->d->swapTransition(guard->d->transitionNamed(guard->d->selectedTransition));
		},
		Qt::QueuedConnection);
}

void CanvasScenes::Impl::saveLoad(obs_data_t *, bool saving, void *data)
{
	auto d = static_cast<Impl *>(data);
	if (saving) {
		if (!d->sceneOrder) {
			return;
		}
		const QStringList order = d->sceneOrder();
		for (int row = 0; row < order.size(); row++) {
			OBSSourceAutoRelease scene = d->sceneNamed(order[row]);
			if (scene) {
				OBSDataAutoRelease settings = obs_source_get_settings(scene);
				obs_data_set_int(settings, "order", row);
				obs_data_set_bool(settings, "canvas_active", order[row] == d->currentSceneName);
			}
		}
		return;
	}
	if (d->canvas && obs_canvas_removed(d->canvas)) {
		obs_canvas_release(d->canvas);
		d->canvas = nullptr;
	}
	if (!d->canvas) {
		d->canvas = obs_get_canvas_by_name(d->canvasName.c_str());
		if (d->canvas) {
			if (obs_canvas_removed(d->canvas)) {
				obs_canvas_release(d->canvas);
				d->canvas = nullptr;
			} else if (!d->settings && obs_canvas_get_flags(d->canvas) != SCENE_REF) {
				obs_frontend_remove_canvas(d->canvas);
				obs_canvas_remove(d->canvas);
				obs_canvas_release(d->canvas);
				d->canvas = nullptr;
			}
		}
	}
	if (d->settings) {
		return;
	}
	// the components canvas follows the scene collection
	obs_video_info ovi;
	obs_get_video_info(&ovi);
	if (!d->canvas) {
		d->canvas = obs_frontend_add_canvas(d->canvasName.c_str(), &ovi, SCENE_REF);
		blog(LOG_INFO, "[Fiji Suite] Add frontend canvas '%s'", d->canvasName.c_str());
	} else if (obs_canvas_reset_video(d->canvas, &ovi)) {
		blog(LOG_INFO, "[Fiji Suite] Reset video on canvas '%s' to %ux%u", obs_canvas_get_name(d->canvas), ovi.base_width,
		     ovi.base_height);
	} else {
		blog(LOG_ERROR, "[Fiji Suite] Failed to reset video on canvas '%s'", obs_canvas_get_name(d->canvas));
	}
	if (d->canvas) {
		if (auto sh = obs_canvas_get_signal_handler(d->canvas)) {
			signal_handler_disconnect(sh, "source_add", sourceAdded, d->self);
			signal_handler_connect(sh, "source_add", sourceAdded, d->self);
		}
	}
	emit d->self->reloaded();
}

// ---- the scene log --------------------------------------------------------------------------------------------
static void logFilter(obs_source_t *, obs_source_t *filter, void *v_val)
{
	const int indent_count = (int)(intptr_t)v_val;
	const std::string indent(size_t(indent_count) * 4, ' ');
	blog(LOG_INFO, "%s- filter: '%s' (%s)", indent.c_str(), obs_source_get_name(filter), obs_source_get_id(filter));
}

static bool logSceneItem(obs_scene_t *, obs_sceneitem_t *item, void *v_val)
{
	obs_source_t *source = obs_sceneitem_get_source(item);
	const char *name = obs_source_get_name(source);
	const char *id = obs_source_get_id(source);
	const int indent_count = (int)(intptr_t)v_val;
	const std::string indent(size_t(indent_count) * 4, ' ');

	blog(LOG_INFO, "%s- source: '%s' (%s)", indent.c_str(), name, id);

	if (obs_source_get_output_flags(source) & OBS_SOURCE_AUDIO) {
		const uint32_t all_mixers = (1 << MAX_AUDIO_MIXES) - 1;
		uint32_t mixers = obs_source_get_audio_mixers(source);
		if (mixers == 0) {
			blog(LOG_INFO, "    %s- audio tracks: none", indent.c_str());
		} else if ((mixers & all_mixers) != all_mixers) {
			std::string tracks;
			for (uint32_t i = 0; i < MAX_AUDIO_MIXES; i++) {
				if (mixers & (1 << i)) {
					tracks += " ";
					tracks += std::to_string(i + 1);
				}
			}
			blog(LOG_INFO, "    %s- audio tracks:%s", indent.c_str(), tracks.c_str());
		}
#if LIBOBS_API_VER >= MAKE_SEMANTIC_VERSION(33, 0, 0)
		if (obs_source_get_monitoring_enabled(source)) {
			blog(LOG_INFO, "    %s- monitoring: enabled", indent.c_str());
		}
#else
		obs_monitoring_type monitoring_type = obs_source_get_monitoring_type(source);
		if (monitoring_type != OBS_MONITORING_TYPE_NONE) {
			const char *type = (monitoring_type == OBS_MONITORING_TYPE_MONITOR_ONLY) ? "monitor only"
												 : "monitor and output";
			blog(LOG_INFO, "    %s- monitoring: %s", indent.c_str(), type);
		}
#endif
	}
	const int child_indent = 1 + indent_count;
	obs_source_enum_filters(source, logFilter, (void *)(intptr_t)child_indent);

	obs_source_t *show_tn = obs_sceneitem_get_transition(item, true);
	obs_source_t *hide_tn = obs_sceneitem_get_transition(item, false);
	if (show_tn) {
		blog(LOG_INFO, "    %s- show: '%s' (%s)", indent.c_str(), obs_source_get_name(show_tn), obs_source_get_id(show_tn));
	}
	if (hide_tn) {
		blog(LOG_INFO, "    %s- hide: '%s' (%s)", indent.c_str(), obs_source_get_name(hide_tn), obs_source_get_id(hide_tn));
	}

	if (obs_sceneitem_is_group(item)) {
		obs_sceneitem_group_enum_items(item, logSceneItem, (void *)(intptr_t)child_indent);
	}
	return true;
}

void CanvasScenes::logScenes(const QStringList &order)
{
	blog(LOG_INFO, "------------------------------------------------");
	blog(LOG_INFO, "[Fiji Suite] Canvas '%s' scenes:", obs_canvas_get_name(d->canvas));
	for (const auto &sceneName : order) {
		blog(LOG_INFO, "- scene '%s':", sceneName.toUtf8().constData());
		obs_scene_t *scene = obs_canvas_get_scene_by_name(d->canvas, sceneName.toUtf8().constData());
		obs_scene_enum_items(scene, logSceneItem, (void *)(intptr_t)1);
		obs_source_enum_filters(obs_scene_get_source(scene), logFilter, (void *)(intptr_t)1);
		obs_scene_release(scene);
	}
	blog(LOG_INFO, "------------------------------------------------");
}

// ---- linked scenes: a main canvas scene's settings hold {name, width, height, scene} per canvas -----------------
// The entry of `links` for this canvas; an unnamed entry of the same size is adopted. A new reference, or null.
static obs_data_t *linkEntry(obs_data_array_t *links, obs_canvas_t *canvas, uint32_t width, uint32_t height, size_t *index)
{
	const auto count = obs_data_array_count(links);
	for (size_t i = 0; i < count; i++) {
		obs_data_t *item = obs_data_array_item(links, i);
		if (!item) {
			continue;
		}
		if (strcmp(obs_data_get_string(item, "name"), obs_canvas_get_name(canvas)) == 0) {
			if (index)
				*index = i;
			return item;
		}
		if (strcmp(obs_data_get_string(item, "name"), "") == 0 && obs_data_get_int(item, "width") == width &&
		    obs_data_get_int(item, "height") == height) {
			obs_data_set_string(item, "name", obs_canvas_get_name(canvas));
			if (index)
				*index = i;
			return item;
		}
		obs_data_release(item);
	}
	return nullptr;
}

QStringList CanvasScenes::linkedSceneNames()
{
	QStringList names;
	obs_frontend_source_list scenes = {};
	obs_frontend_get_scenes(&scenes);
	for (size_t i = 0; i < scenes.sources.num; i++) {
		OBSDataAutoRelease settings = obs_source_get_settings(scenes.sources.array[i]);
		OBSDataArrayAutoRelease c = obs_data_get_array(settings, "canvas");
		if (!c) {
			continue;
		}
		OBSDataAutoRelease item = linkEntry(c, d->canvas, d->canvas_width, d->canvas_height, nullptr);
		if (item) {
			names.append(QString::fromUtf8(obs_data_get_string(item, "scene")));
		}
	}
	obs_frontend_source_list_free(&scenes);
	return names;
}

QVector<CanvasScenes::LinkCandidate> CanvasScenes::linkCandidates(const QString &sceneName)
{
	QVector<LinkCandidate> out;
	obs_frontend_source_list scenes = {};
	obs_frontend_get_scenes(&scenes);
	for (size_t i = 0; i < scenes.sources.num; i++) {
		obs_source_t *src = scenes.sources.array[i];
		LinkCandidate candidate{QString::fromUtf8(obs_source_get_name(src)), QString::fromUtf8(obs_source_get_uuid(src)),
					false};
		OBSDataAutoRelease settings = obs_source_get_settings(src);
		OBSDataArrayAutoRelease c = obs_data_get_array(settings, "canvas");
		if (c) {
			OBSDataAutoRelease item = linkEntry(c, d->canvas, d->canvas_width, d->canvas_height, nullptr);
			candidate.linked = item && QString::fromUtf8(obs_data_get_string(item, "scene")) == sceneName;
		}
		out.append(candidate);
	}
	obs_frontend_source_list_free(&scenes);
	return out;
}

void CanvasScenes::setLinkedScene(const QString &mainSceneUuid, const QString &linkedScene)
{
	OBSSourceAutoRelease mainScene = obs_get_source_by_uuid(mainSceneUuid.toUtf8().constData());
	if (!mainScene) {
		return;
	}
	OBSDataAutoRelease ss = obs_source_get_settings(mainScene);
	OBSDataArrayAutoRelease c = obs_data_get_array(ss, "canvas");
	size_t index = 0;
	OBSDataAutoRelease found = c ? linkEntry(c, d->canvas, d->canvas_width, d->canvas_height, &index) : nullptr;
	if (found && linkedScene.isEmpty()) {
		obs_data_array_erase(c, index);
	}
	if (!linkedScene.isEmpty()) {
		if (!found) {
			if (!c) {
				c = obs_data_array_create();
				obs_data_set_array(ss, "canvas", c);
			}
			found = obs_data_create();
			obs_data_set_string(found, "name", obs_canvas_get_name(d->canvas));
			obs_data_set_int(found, "width", d->canvas_width);
			obs_data_set_int(found, "height", d->canvas_height);
			obs_data_array_push_back(c, found);
		}
		obs_data_set_string(found, "scene", linkedScene.toUtf8().constData());
	}
	emit linksChanged();
}

void CanvasScenes::mainSceneChanged()
{
	OBSSourceAutoRelease current_scene = obs_frontend_get_current_scene();
	if (!current_scene) {
		return;
	}
	OBSDataAutoRelease ss = obs_source_get_settings(current_scene);
	OBSDataArrayAutoRelease c = obs_data_get_array(ss, "canvas");
	if (!c) {
		return;
	}
	OBSDataAutoRelease found = linkEntry(c, d->canvas, d->canvas_width, d->canvas_height, nullptr);
	if (found) {
		switchScene(QString::fromUtf8(obs_data_get_string(found, "scene")));
	}
}

void CanvasScenes::showOnMain(const QString &name)
{
	OBSSourceAutoRelease s = d->sceneNamed(name);
	if (!s) {
		return;
	}
	if (obs_frontend_preview_program_mode_active()) {
		obs_frontend_set_current_preview_scene(s);
	} else {
		obs_frontend_set_current_scene(s);
	}
}

void CanvasScenes::screenshotScene(const QString &name)
{
	OBSSourceAutoRelease s = d->sceneNamed(name);
	if (s) {
		obs_frontend_take_source_screenshot(s);
	}
}

void CanvasScenes::openSceneFilters(const QString &name)
{
	OBSSourceAutoRelease s = d->sceneNamed(name);
	if (s) {
		obs_frontend_open_source_filters(s);
	}
}

void CanvasScenes::openSceneProperties(const QString &name)
{
	OBSSourceAutoRelease s = obs_get_source_by_name(name.toUtf8().constData());
	if (s) {
		obs_frontend_open_source_properties(s);
	}
}

void CanvasScenes::screenshotProgram()
{
	OBSSource s = OBSGetStrongRef(d->source);
	obs_frontend_take_source_screenshot(s);
}

CanvasScenes::SceneOverride CanvasScenes::sceneOverride(const QString &name)
{
	SceneOverride o;
	OBSSourceAutoRelease s = d->sceneNamed(name);
	if (!s) {
		s = obs_get_source_by_name(name.toUtf8().constData());
	}
	OBSDataAutoRelease ps = obs_source_get_private_settings(s);
	obs_data_set_default_int(ps, "transition_duration", 300);
	obs_data_set_default_bool(ps, "show_in_multiview", true);
	o.transition = QString::fromUtf8(obs_data_get_string(ps, "transition"));
	o.duration = (int)obs_data_get_int(ps, "transition_duration");
	o.showInMultiview = obs_data_get_bool(ps, "show_in_multiview");
	return o;
}

void CanvasScenes::setOverrideTransition(const QString &name, const QString &transition)
{
	OBSSourceAutoRelease s = d->sceneNamed(name);
	OBSDataAutoRelease ps = obs_source_get_private_settings(s);
	obs_data_set_string(ps, "transition", transition.toUtf8().constData());
}

void CanvasScenes::setOverrideDuration(const QString &name, int ms)
{
	OBSSourceAutoRelease s = d->sceneNamed(name);
	OBSDataAutoRelease ps = obs_source_get_private_settings(s);
	obs_data_set_int(ps, "transition_duration", ms);
}

void CanvasScenes::setShowInMultiview(const QString &name, bool show)
{
	OBSSourceAutoRelease s = d->sceneNamed(name);
	OBSDataAutoRelease ps = obs_source_get_private_settings(s);
	obs_data_set_bool(ps, "show_in_multiview", show);
}

// ---- transitions -----------------------------------------------------------------------------------------------
obs_source_t *CanvasScenes::Impl::transitionNamed(const QString &name) const
{
	if (name.isEmpty()) {
		return nullptr;
	}
	const QByteArray utf8 = name.toUtf8();
	for (const auto &tr : transitions) {
		if (strcmp(utf8.constData(), obs_source_get_name(tr)) == 0) {
			return tr;
		}
	}
	return nullptr;
}

bool CanvasScenes::Impl::swapTransition(obs_source_t *newTransition)
{
	if (!newTransition || obs_weak_source_references_source(source, newTransition)) {
		return false;
	}
	obs_transition_set_size(newTransition, canvas_width, canvas_height);
	obs_source_t *oldTransition = obs_weak_source_get_source(source);
	if (!oldTransition || obs_source_get_type(oldTransition) != OBS_SOURCE_TYPE_TRANSITION) {
		if (oldTransition) {
			obs_transition_set(newTransition, oldTransition);
			obs_source_release(oldTransition);
		}
		source = OBSGetWeakRef(newTransition);
		if (canvas) {
			obs_canvas_set_channel(canvas, 0, newTransition);
		}
		obs_source_inc_showing(newTransition);
		obs_source_inc_active(newTransition);
		return true;
	}
	signal_handler_disconnect(obs_source_get_signal_handler(oldTransition), "transition_stop", overrideStopped, self);
	obs_source_inc_showing(newTransition);
	obs_source_inc_active(newTransition);
	obs_transition_swap_begin(newTransition, oldTransition);
	source = OBSGetWeakRef(newTransition);
	if (canvas) {
		obs_canvas_set_channel(canvas, 0, newTransition);
	}
	obs_transition_swap_end(newTransition, oldTransition);
	obs_source_dec_showing(oldTransition);
	obs_source_dec_active(oldTransition);
	obs_source_release(oldTransition);
	return true;
}

void CanvasScenes::Impl::loadTransitions()
{
	size_t idx = 0;
	const char *id;
	while (obs_enum_transition_types(idx++, &id)) {
		if (obs_is_source_configurable(id)) {
			continue;
		}
		OBSSourceAutoRelease tr = obs_source_create_private(id, obs_source_get_display_name(id), NULL);
		transitions.emplace_back(tr);
	}
	OBSDataArrayAutoRelease transition_array = obs_data_get_array(settings, "transitions");
	const size_t c = obs_data_array_count(transition_array);
	for (size_t i = 0; i < c; i++) {
		OBSDataAutoRelease td = obs_data_array_item(transition_array, i);
		if (!td) {
			continue;
		}
		OBSSourceAutoRelease transition = obs_load_private_source(td);
		if (transition) {
			transitions.emplace_back(transition);
		}
	}
	auto current = transitionNamed(QString::fromUtf8(obs_data_get_string(settings, "transition")));
	if (!current) {
		current = transitionNamed(QString::fromUtf8(obs_source_get_display_name("fade_transition")));
	}
	swapTransition(current);
	for (const auto &tr : transitions) {
		if (obs_weak_source_references_source(source, tr)) {
			selectedTransition = QString::fromUtf8(obs_source_get_name(tr));
		}
	}
}

void CanvasScenes::Impl::appendTransition(obs_source_t *t)
{
	transitions.emplace_back(t);
	emit self->transitionsChanged();
	self->setCurrentTransition(QString::fromUtf8(obs_source_get_name(t)));
}

QStringList CanvasScenes::transitionNames() const
{
	QStringList names;
	for (const auto &tr : d->transitions) {
		names.append(QString::fromUtf8(obs_source_get_name(tr)));
	}
	return names;
}

QVector<obs_source *> CanvasScenes::transitionSources() const
{
	QVector<obs_source *> out;
	for (const auto &tr : d->transitions) {
		out.append(tr.Get());
	}
	return out;
}

QString CanvasScenes::currentTransition() const
{
	return d->selectedTransition;
}

bool CanvasScenes::transitionConfigurable(const QString &name) const
{
	obs_source_t *t = d->transitionNamed(name);
	return t && obs_is_source_configurable(obs_source_get_id(t));
}

void CanvasScenes::setCurrentTransition(const QString &name)
{
	obs_source_t *t = d->transitionNamed(name);
	if (!t) {
		return;
	}
	d->selectedTransition = name;
	d->swapTransition(t);
	emit currentTransitionChanged(name);
}

QVector<CanvasScenes::TransitionChoice> CanvasScenes::obsTransitionsToCopy() const
{
	QVector<TransitionChoice> out;
	obs_frontend_source_list list = {};
	obs_frontend_get_transitions(&list);
	for (size_t i = 0; i < list.sources.num; i++) {
		obs_source_t *tr = list.sources.array[i];
		const QString name = QString::fromUtf8(obs_source_get_name(tr));
		const bool enabled = obs_is_source_configurable(obs_source_get_id(tr)) && !d->transitionNamed(name);
		out.append({name, name, enabled});
	}
	obs_frontend_source_list_free(&list);
	return out;
}

QVector<CanvasScenes::TransitionChoice> CanvasScenes::transitionTypes() const
{
	QVector<TransitionChoice> out;
	size_t idx = 0;
	const char *id;
	while (obs_enum_transition_types(idx++, &id)) {
		if (obs_is_source_configurable(id)) {
			out.append({QString::fromUtf8(id), QString::fromUtf8(obs_source_get_display_name(id)), true});
		}
	}
	return out;
}

QString CanvasScenes::copyObsTransition(const QString &name)
{
	const QByteArray wanted = name.toUtf8();
	obs_frontend_source_list list = {};
	obs_frontend_get_transitions(&list);
	OBSSourceAutoRelease copy;
	for (size_t i = 0; i < list.sources.num; i++) {
		obs_source_t *tr = list.sources.array[i];
		if (wanted == obs_source_get_name(tr)) {
			OBSDataAutoRelease data = obs_save_source(tr);
			copy = obs_load_private_source(data);
			break;
		}
	}
	obs_frontend_source_list_free(&list);
	if (!copy) {
		return QString();
	}
	d->appendTransition(copy);
	return QString::fromUtf8(obs_source_get_name(copy));
}

bool CanvasScenes::transitionNameTaken(const QString &name) const
{
	return d->transitionNamed(name) != nullptr;
}

QString CanvasScenes::defaultTransitionName(const QString &typeId) const
{
	return QString::fromUtf8(obs_source_get_display_name(typeId.toUtf8().constData()));
}

QString CanvasScenes::addTransition(const QString &typeId, const QString &name)
{
	OBSSourceAutoRelease t = obs_source_create_private(typeId.toUtf8().constData(), name.toUtf8().constData(), nullptr);
	if (!t) {
		return QString();
	}
	d->appendTransition(t);
	obs_frontend_open_source_properties(t);
	return QString::fromUtf8(obs_source_get_name(t));
}

bool CanvasScenes::removeTransition(const QString &name)
{
	const QByteArray utf8 = name.toUtf8();
	for (auto it = d->transitions.begin(); it != d->transitions.end(); ++it) {
		if (strcmp(utf8.constData(), obs_source_get_name(it->Get())) == 0) {
			if (!obs_is_source_configurable(obs_source_get_id(it->Get()))) {
				return false;
			}
			d->transitions.erase(it);
			emit transitionsChanged();
			return true;
		}
	}
	return false;
}

bool CanvasScenes::renameTransition(const QString &oldName, const QString &newName)
{
	obs_source_t *t = d->transitionNamed(oldName);
	if (!t) {
		return false;
	}
	obs_source_set_name(t, newName.toUtf8().constData());
	if (d->selectedTransition == oldName) {
		d->selectedTransition = newName;
	}
	emit transitionsChanged();
	return true;
}

void CanvasScenes::openTransitionProperties(const QString &name)
{
	if (obs_source_t *t = d->transitionNamed(name)) {
		obs_frontend_open_source_properties(t);
	}
}

void CanvasScenes::addTransitionFromData(const char *type, const char *name, obs_data *settings)
{
	if (!type || type[0] == '\0' || !name || name[0] == '\0' || d->transitionNamed(QString::fromUtf8(name))) {
		return;
	}
	OBSSourceAutoRelease source = obs_source_create(type, name, settings, nullptr);
	if (source) {
		d->transitions.emplace_back(source);
		QPointer<CanvasScenes> guard(this);
		QMetaObject::invokeMethod(this, [guard] {
			if (guard)
				emit guard->transitionsChanged();
		});
	}
}

// The canvas's transitions for the Transitions dock (controller::TransitionsController).
class CanvasTransitionSet final : public TransitionSet {
public:
	explicit CanvasTransitionSet(CanvasScenes &engine) : engine(engine) {}
	bool ownList() const override { return true; }
	QList<model::TransitionInfo> transitions() override
	{
		QList<model::TransitionInfo> out;
		for (const auto &name : engine.transitionNames()) {
			out.append({name, engine.transitionConfigurable(name)});
		}
		return out;
	}
	QString current() override { return engine.currentTransition(); }
	void select(const QString &name) override { engine.setCurrentTransition(name); }
	bool copyFromMain(const QString &mainName) override { return !engine.copyObsTransition(mainName).isEmpty(); }
	bool addNew(const QString &typeId, const QString &name) override { return !engine.addTransition(typeId, name).isEmpty(); }
	bool remove(const QString &name) override { return engine.removeTransition(name); }
	bool rename(const QString &name, const QString &newName) override { return engine.renameTransition(name, newName); }
	void openProperties(const QString &name) override { engine.openTransitionProperties(name); }

private:
	CanvasScenes &engine;
};

TransitionSet *CanvasScenes::transitionSet()
{
	if (!d->transitionSet) {
		d->transitionSet = std::make_unique<CanvasTransitionSet>(*this);
	}
	return d->transitionSet.get();
}

// ---- saved state -----------------------------------------------------------------------------------------------
// The components canvas keeps its layout in the profile under its name; the preview flags were never prefixed.
static std::string storedKey(const std::string &canvasName, const QString &key)
{
	const std::string k = key.toStdString();
	return (k == "preview_disabled" || k == "preview_locked") ? k : canvasName + "_" + k;
}

QString CanvasScenes::storedString(const QString &key) const
{
	if (d->settings) {
		return QString::fromUtf8(obs_data_get_string(d->settings, key.toUtf8().constData()));
	}
	if (!current_profile_config) {
		return QString();
	}
	return QString::fromUtf8(obs_data_get_string(current_profile_config, storedKey(d->canvasName, key).c_str()));
}

bool CanvasScenes::storedBool(const QString &key, bool fallback) const
{
	obs_data_t *data = d->settings ? d->settings : current_profile_config;
	if (!data) {
		return fallback;
	}
	const std::string k = d->settings ? key.toStdString() : storedKey(d->canvasName, key);
	obs_data_set_default_bool(data, k.c_str(), fallback);
	return obs_data_get_bool(data, k.c_str());
}

void CanvasScenes::setStoredString(const QString &key, const QString &value)
{
	obs_data_t *data = d->settings ? d->settings : current_profile_config;
	if (data) {
		const std::string k = d->settings ? key.toStdString() : storedKey(d->canvasName, key);
		obs_data_set_string(data, k.c_str(), value.toUtf8().constData());
	}
}

void CanvasScenes::setStoredBool(const QString &key, bool value)
{
	obs_data_t *data = d->settings ? d->settings : current_profile_config;
	if (data) {
		const std::string k = d->settings ? key.toStdString() : storedKey(d->canvasName, key);
		obs_data_set_bool(data, k.c_str(), value);
	}
}

QVector<CanvasScenes::SavedProjector> CanvasScenes::savedProjectors() const
{
	QVector<SavedProjector> out;
	OBSDataArrayAutoRelease pa = d->settings ? obs_data_get_array(d->settings, "projectors") : nullptr;
	const size_t count = obs_data_array_count(pa);
	for (size_t i = 0; i < count; i++) {
		OBSDataAutoRelease p = obs_data_array_item(pa, i);
		if (!p) {
			continue;
		}
		SavedProjector s;
		s.sourceUuid = QString::fromUtf8(obs_data_get_string(p, "source_uuid"));
		s.monitor = (int)obs_data_get_int(p, "monitor");
		s.geometry = QByteArray::fromBase64(QByteArray(obs_data_get_string(p, "geometry")));
		s.alwaysOnTop = obs_data_get_bool(p, "alwaysOnTop");
		s.alwaysOnTopOverridden = obs_data_get_bool(p, "alwaysOnTopOverridden");
		out.append(s);
	}
	return out;
}

void CanvasScenes::setSavedProjectors(const QVector<SavedProjector> &projectors)
{
	if (!d->settings) {
		return;
	}
	OBSDataArrayAutoRelease pa = obs_data_array_create();
	for (const auto &s : projectors) {
		OBSDataAutoRelease p = obs_data_create();
		OBSSourceAutoRelease source = s.sourceUuid.isEmpty() ? nullptr : obs_get_source_by_uuid(s.sourceUuid.toUtf8().constData());
		obs_data_set_string(p, "source_name", source ? obs_source_get_name(source) : "");
		obs_data_set_string(p, "source_uuid", s.sourceUuid.toUtf8().constData());
		obs_data_set_int(p, "monitor", s.monitor);
		obs_data_set_string(p, "geometry", s.geometry.toBase64().constData());
		if (s.alwaysOnTopOverridden) {
			obs_data_set_bool(p, "alwaysOnTop", s.alwaysOnTop);
		}
		obs_data_set_bool(p, "alwaysOnTopOverridden", s.alwaysOnTopOverridden);
		obs_data_array_push_back(pa, p);
	}
	obs_data_set_array(d->settings, "projectors", pa);
}

void CanvasScenes::saveTransitionsAndHotkeys()
{
	if (!d->settings) {
		return;
	}
	if (d->transitionHotkey != OBS_INVALID_HOTKEY_ID) {
		OBSDataArrayAutoRelease keys = obs_hotkey_save(d->transitionHotkey);
		obs_data_set_array(d->settings, "transition_hotkey", keys);
	}
	if (d->studioModeHotkey != OBS_INVALID_HOTKEY_ID) {
		OBSDataArrayAutoRelease keys = obs_hotkey_save(d->studioModeHotkey);
		obs_data_set_array(d->settings, "studio_mode_hotkey", keys);
	}
	OBSDataArrayAutoRelease transition_array = obs_data_array_create();
	for (const auto &transition : d->transitions) {
		if (!obs_is_source_configurable(obs_source_get_id(transition))) {
			continue;
		}
		OBSDataAutoRelease transition_data = obs_save_source(transition);
		if (transition_data) {
			obs_data_array_push_back(transition_array, transition_data);
		}
	}
	obs_data_set_array(d->settings, "transitions", transition_array);
	obs_data_set_string(d->settings, "transition", d->selectedTransition.toUtf8().constData());
}

// ---- drops -----------------------------------------------------------------------------------------------------
static void addDropSource(CanvasScenes::Impl *d, obs_data_t *data, const char *type, const QString &name)
{
	type = obs_get_latest_input_type_id(type);
	if (type == nullptr || !obs_source_get_display_name(type)) {
		return;
	}
	std::string baseName = name.toStdString();
	if (baseName.empty()) {
		baseName = obs_source_get_display_name(type);
	}
	std::string sourceName = baseName;
	OBSSourceAutoRelease s = nullptr;
	obs_source_t *created_source = nullptr;
	int i = 2;
	if (obs_get_source_output_flags(type) & OBS_SOURCE_REQUIRES_CANVAS) {
		while ((s = obs_canvas_get_source_by_name(d->canvas, sourceName.c_str()))) {
			sourceName = baseName + " (" + std::to_string(i++) + ")";
		}
		created_source = obs_scene_get_source(obs_canvas_scene_create(d->canvas, sourceName.c_str()));
	} else {
		while ((s = obs_get_source_by_name(sourceName.c_str()))) {
			sourceName = baseName + " (" + std::to_string(i++) + ")";
		}
		created_source = obs_source_create(type, sourceName.c_str(), data, nullptr);
	}
	if (d->scene && created_source) {
		obs_scene_add(d->scene, created_source);
	}
	obs_source_release(created_source);
}

static const char *textExtensions[] = {"txt", "log", nullptr};
static const char *imageExtensions[] = {"bmp", "gif", "jpeg", "jpg",
#ifdef _WIN32
					"jxr",
#endif
					"png", "tga", "webp", nullptr};
static const char *htmlExtensions[] = {"htm", "html", nullptr};
static const char *mediaExtensions[] = {
	"3ga",   "669",  "a52",  "aac",  "ac3",  "adt", "adts", "aif", "aifc", "aiff", "amb",  "amr", "aob",  "ape",   "au",
	"awb",   "caf",  "dts",  "flac", "it",   "kar", "m4a",  "m4b", "m4p",  "m5p",  "mid",  "mka", "mlp",  "mod",   "mpa",
	"mp1",   "mp2",  "mp3",  "mpc",  "mpga", "mus", "oga",  "ogg", "oma",  "opus", "qcp",  "ra",  "rmi",  "s3m",   "sid",
	"spx",   "tak",  "thd",  "tta",  "voc",  "vqf", "w64",  "wav", "wma",  "wv",   "xa",   "xm",  "3g2",  "3gp",   "3gp2",
	"3gpp",  "amv",  "asf",  "avi",  "bik",  "crf", "divx", "drc", "dv",   "evo",  "f4v",  "flv", "gvi",  "gxf",   "iso",
	"m1v",   "m2v",  "m2t",  "m2ts", "m4v",  "mkv", "mov",  "mp2", "mp2v", "mp4",  "mp4v", "mpe", "mpeg", "mpeg1", "mpeg2",
	"mpeg4", "mpg",  "mpv2", "mts",  "mtv",  "mxf", "mxg",  "nsv", "nuv",  "ogg",  "ogm",  "ogv", "ogx",  "ps",    "rec",
	"rm",    "rmvb", "rpl",  "thp",  "tod",  "ts",  "tts",  "txd", "vob",  "vro",  "webm", "wm",  "wmv",  "wtv",   nullptr};

static bool hasExtension(const char **list, const char *suffix)
{
	for (const char **cmp = list; *cmp; cmp++) {
		if (astrcmpi(*cmp, suffix) == 0) {
			return true;
		}
	}
	return false;
}

void CanvasScenes::addDroppedFile(const QString &file)
{
	const QByteArray suffixArray = QFileInfo(file).suffix().toUtf8();
	const char *suffix = suffixArray.constData();
	const QString fileName = QUrl::fromLocalFile(file).fileName();
	const QByteArray path = file.toUtf8();
	OBSDataAutoRelease s = obs_data_create();
	if (hasExtension(textExtensions, suffix)) {
#ifdef _WIN32
		obs_data_set_bool(s, "read_from_file", true);
		obs_data_set_string(s, "file", path.constData());
		addDropSource(d.get(), s, "text_gdiplus", fileName);
#else
		obs_data_set_bool(s, "from_file", true);
		obs_data_set_string(s, "text_file", path.constData());
		addDropSource(d.get(), s, "text_ft2_source", fileName);
#endif
	} else if (hasExtension(htmlExtensions, suffix)) {
		obs_data_set_bool(s, "is_local_file", true);
		obs_data_set_string(s, "local_file", path.constData());
		obs_data_set_int(s, "width", d->canvas_width);
		obs_data_set_int(s, "height", d->canvas_height);
		addDropSource(d.get(), s, "browser_source", fileName);
	} else if (hasExtension(imageExtensions, suffix)) {
		obs_data_set_string(s, "file", path.constData());
		addDropSource(d.get(), s, "image_source", fileName);
	} else if (hasExtension(mediaExtensions, suffix)) {
		obs_data_set_string(s, "local_file", path.constData());
		addDropSource(d.get(), s, "ffmpeg_source", fileName);
	}
}

void CanvasScenes::addDroppedText(const QString &dropped)
{
	OBSDataAutoRelease s = obs_data_create();
	obs_data_set_string(s, "text", dropped.toUtf8().constData());
#ifdef _WIN32
	addDropSource(d.get(), s, "text_gdiplus", QString());
#else
	addDropSource(d.get(), s, "text_ft2_source", QString());
#endif
}

void CanvasScenes::addDroppedUrl(const QUrl &dropped)
{
	QUrl url = dropped;
	OBSDataAutoRelease s = obs_data_create();
	QUrlQuery query = QUrlQuery(url.query(QUrl::FullyEncoded));
	int cx = int(d->canvas_width);
	int cy = int(d->canvas_height);
	if (query.hasQueryItem("layer-width")) {
		cx = query.queryItemValue("layer-width").toInt();
	}
	if (query.hasQueryItem("layer-height")) {
		cy = query.queryItemValue("layer-height").toInt();
	}
	if (query.hasQueryItem("layer-css")) {
		// QUrl::FullyDecoded does not decode an application/x-www-form-urlencoded space written as '+', so that
		// is done first; this lets JavaScript's searchParams.append add css to the query.
		QString fullyEncoded = query.queryItemValue("layer-css", QUrl::FullyEncoded);
		fullyEncoded = fullyEncoded.replace("+", "%20");
		QString decoded = QUrl::fromPercentEncoding(QByteArray::fromStdString(fullyEncoded.toUtf8().constData()));
		obs_data_set_string(s, "css", decoded.toUtf8().constData());
	}
	obs_data_set_int(s, "width", cx);
	obs_data_set_int(s, "height", cy);
	const QString name = query.hasQueryItem("layer-name") ? query.queryItemValue("layer-name", QUrl::FullyDecoded) : url.host();
	query.removeQueryItem("layer-width");
	query.removeQueryItem("layer-height");
	query.removeQueryItem("layer-name");
	query.removeQueryItem("layer-css");
	url.setQuery(query);
	obs_data_set_string(s, "url", url.url().toUtf8().constData());
	addDropSource(d.get(), s, "browser_source", name);
}

void CanvasScenes::addSourceByUuid(const QString &uuid)
{
	OBSSourceAutoRelease source = obs_get_source_by_uuid(uuid.toUtf8().constData());
	if (source && d->scene) {
		obs_scene_add(d->scene, source);
	}
}

} // namespace fiji::obs
