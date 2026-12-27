#include "canvas-view-source.hpp"

#include <obs-module.h>
#include <obs.hpp>

#include <mutex>
#include <string>

namespace fiji::app {

namespace {

constexpr const char *kSourceId = "fiji_canvas_view";
constexpr uint32_t kEmptySize = 256;  // a source with no scene to show keeps a size so it can be selected
constexpr char kSeparator = '\x1f'; // between the canvas name and the scene name in the "target" setting
constexpr float kRetrySeconds = 1.0f; // how often a scene that is not there (renamed, not loaded yet) is looked for

// A "Fiji Canvas" source shows one scene of another canvas (the main canvas by default) inside any scene, the way a
// nested scene does. The scene is drawn by libobs itself, and this source keeps it shown and active while the source
// itself is, so its sources run like those of any nested scene: nothing here reads a canvas's output texture or
// renders a whole canvas.
struct CanvasView {
	obs_source_t *source = nullptr;
	std::string canvasName; // empty: the main canvas
	std::string sceneName;
	std::mutex lock; // update() runs on another thread than the graphics thread
	OBSWeakSource scene;
	float retry = 0.0f;
	// This source's own show / active state, and the scene that currently holds a reference for each. libobs only
	// activates children once, when the parent activates, so a scene picked later would never be started (and the
	// old one never stopped); the references are therefore moved by hand.
	std::recursive_mutex syncLock; // show/hide/activate and update() run on different threads, and a loop of views re-enters
	bool showing = false;
	bool active = false;
	OBSSource heldShow;
	OBSSource heldActive;
};

// Makes the scene that holds our show / active references the scene being shown now.
void syncRefs(CanvasView *v)
{
	std::lock_guard<std::recursive_mutex> sync(v->syncLock);
	OBSSourceAutoRelease scene;
	bool showing, active;
	{
		std::lock_guard<std::mutex> guard(v->lock);
		scene = obs_weak_source_get_source(v->scene);
		showing = v->showing;
		active = v->active;
	}
	obs_source_t *wantShow = showing ? scene.Get() : nullptr;
	obs_source_t *wantActive = active ? scene.Get() : nullptr;
	if (wantShow == v->source) {
		wantShow = nullptr; // never hold a reference on ourselves
	}
	if (wantActive == v->source) {
		wantActive = nullptr;
	}
	if (v->heldShow.Get() != wantShow) {
		OBSSource old = v->heldShow;
		v->heldShow = wantShow;
		if (wantShow) {
			obs_source_inc_showing(wantShow);
		}
		if (old) {
			obs_source_dec_showing(old);
		}
	}
	if (v->heldActive.Get() != wantActive) {
		OBSSource old = v->heldActive;
		v->heldActive = wantActive;
		if (wantActive) {
			obs_source_inc_active(wantActive);
		}
		if (old) {
			obs_source_dec_active(old);
		}
	}
}

thread_local int g_depth = 0; // render and enumeration depth, this thread only

// The scene as a strong reference, or null. Caller releases.
obs_source_t *findScene(const std::string &canvasName, const std::string &sceneName)
{
	if (sceneName.empty()) {
		return nullptr;
	}
	OBSCanvasAutoRelease canvas = canvasName.empty() ? obs_get_main_canvas() : obs_get_canvas_by_name(canvasName.c_str());
	if (!canvas) {
		return nullptr;
	}
	obs_source_t *found = obs_canvas_get_source_by_name(canvas, sceneName.c_str());
	if (found && !obs_source_is_scene(found)) {
		obs_source_release(found);
		return nullptr;
	}
	return found;
}

void resolve(CanvasView *v)
{
	OBSSourceAutoRelease found = findScene(v->canvasName, v->sceneName);
	OBSWeakSource weak = OBSGetWeakRef(found.Get());
	{
		std::lock_guard<std::mutex> guard(v->lock);
		v->scene = weak;
	}
	syncRefs(v);
}

// A strong reference to the scene being shown, or null. Caller releases.
obs_source_t *current(CanvasView *v)
{
	std::lock_guard<std::mutex> guard(v->lock);
	return obs_weak_source_get_source(v->scene);
}

const char *getName(void *)
{
	return obs_module_text("CanvasView");
}

void update(void *data, obs_data_t *settings)
{
	auto *v = static_cast<CanvasView *>(data);
	const std::string target = obs_data_get_string(settings, "target");
	const size_t split = target.find(kSeparator);
	if (split != std::string::npos) {
		v->canvasName = target.substr(0, split);
		v->sceneName = target.substr(split + 1);
	} else { // settings saved by the first version: a canvas and a scene
		v->canvasName = obs_data_get_string(settings, "canvas");
		v->sceneName = obs_data_get_string(settings, "scene");
	}
	resolve(v);
}

void *create(obs_data_t *settings, obs_source_t *source)
{
	auto *v = new CanvasView;
	v->source = source;
	update(v, settings);
	return v;
}

void destroy(void *data)
{
	auto *v = static_cast<CanvasView *>(data);
	{
		std::lock_guard<std::mutex> guard(v->lock);
		v->showing = false;
		v->active = false;
	}
	syncRefs(v);
	delete v;
}

void setState(void *data, bool CanvasView::*flag, bool on)
{
	auto *v = static_cast<CanvasView *>(data);
	{
		std::lock_guard<std::mutex> guard(v->lock);
		v->*flag = on;
	}
	syncRefs(v);
}

void show(void *data) { setState(data, &CanvasView::showing, true); }
void hide(void *data) { setState(data, &CanvasView::showing, false); }
void activate(void *data) { setState(data, &CanvasView::active, true); }
void deactivate(void *data) { setState(data, &CanvasView::active, false); }

uint32_t getWidth(void *data)
{
	OBSSourceAutoRelease scene = current(static_cast<CanvasView *>(data));
	return scene ? obs_source_get_width(scene) : kEmptySize;
}

uint32_t getHeight(void *data)
{
	OBSSourceAutoRelease scene = current(static_cast<CanvasView *>(data));
	return scene ? obs_source_get_height(scene) : kEmptySize;
}

void videoTick(void *data, float seconds)
{
	auto *v = static_cast<CanvasView *>(data);
	OBSSourceAutoRelease scene = current(v);
	if (scene && !obs_source_removed(scene)) {
		return;
	}
	v->retry -= seconds;
	if (v->retry <= 0.0f) {
		v->retry = kRetrySeconds;
		resolve(v);
	}
}

void videoRender(void *data, gs_effect_t *)
{
	if (g_depth > 0) {
		return; // one level only: a scene that (through other canvas views) shows itself cannot loop
	}
	OBSSourceAutoRelease scene = current(static_cast<CanvasView *>(data));
	if (!scene || obs_source_removed(scene)) {
		return;
	}
	++g_depth;
	obs_source_video_render(scene);
	--g_depth;
}

struct SceneList {
	obs_property_t *list;
	std::string canvasLabel;
	std::string canvasName; // empty: the main canvas
};

bool addScene(void *param, obs_source_t *scene)
{
	auto *f = static_cast<SceneList *>(param);
	const char *name = obs_source_get_name(scene);
	const std::string label = f->canvasLabel + " / " + name;
	const std::string value = f->canvasName + kSeparator + name;
	obs_property_list_add_string(f->list, label.c_str(), value.c_str());
	return true;
}

bool addCanvasScenes(void *param, obs_canvas_t *canvas)
{
	const uint32_t flags = obs_canvas_get_flags(canvas);
	if ((flags & MAIN) || (flags & EPHEMERAL)) {
		return true; // main is listed first by the caller; previews and devices are not canvases a streamer made
	}
	const char *name = obs_canvas_get_name(canvas);
	SceneList f{static_cast<obs_property_t *>(param), name, name};
	obs_canvas_enum_scenes(canvas, addScene, &f);
	return true;
}

obs_properties_t *getProperties(void *)
{
	obs_properties_t *props = obs_properties_create();
	obs_property_t *list = obs_properties_add_list(props, "target", obs_module_text("CanvasView.Scene"),
						       OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	if (OBSCanvasAutoRelease main = obs_get_main_canvas()) {
		SceneList f{list, obs_module_text("CanvasView.Main"), ""};
		obs_canvas_enum_scenes(main, addScene, &f);
	}
	obs_enum_canvases(addCanvasScenes, list);
	obs_properties_add_text(props, "hint", obs_module_text("CanvasView.Hint"), OBS_TEXT_INFO);
	return props;
}

void getDefaults(obs_data_t *settings)
{
	obs_data_set_default_string(settings, "target", "");
}

} // namespace

void registerCanvasView()
{
	static obs_source_info info = {};
	info.id = kSourceId;
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW;
	info.icon_type = OBS_ICON_TYPE_DESKTOP_CAPTURE;
	info.get_name = getName;
	info.create = create;
	info.destroy = destroy;
	info.update = update;
	info.get_defaults = getDefaults;
	info.get_width = getWidth;
	info.get_height = getHeight;
	info.video_tick = videoTick;
	info.video_render = videoRender;
	info.show = show;
	info.hide = hide;
	info.activate = activate;
	info.deactivate = deactivate;
	info.get_properties = getProperties;
	obs_register_source(&info);
}

} // namespace fiji::app
