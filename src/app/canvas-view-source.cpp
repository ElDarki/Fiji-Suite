#include "canvas-view-source.hpp"

#include <obs-module.h>
#include <obs.hpp>

#include <mutex>
#include <string>

namespace fiji::app {

namespace {

constexpr const char *kSourceId = "fiji_canvas_view";
constexpr uint32_t kEmptySize = 256;  // a source with no scene to show keeps a size so it can be selected
constexpr float kRetrySeconds = 1.0f; // how often a scene that is not there (renamed, not loaded yet) is looked for

// A "Fiji Canvas" source shows one scene of another canvas (the main canvas by default) inside any scene, the way a
// nested scene does. The scene is drawn by libobs itself and handed to it as one of this source's active children,
// so its sources are shown, ticked and activated like those of any nested scene: nothing here reads a canvas's
// output texture or renders a whole canvas.
struct CanvasView {
	obs_source_t *source = nullptr;
	std::string canvasName; // empty: the main canvas
	std::string sceneName;
	std::mutex lock; // update() runs on another thread than the graphics thread
	OBSWeakSource scene;
	float retry = 0.0f;
};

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
	std::lock_guard<std::mutex> guard(v->lock);
	v->scene = weak;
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
	v->canvasName = obs_data_get_string(settings, "canvas");
	v->sceneName = obs_data_get_string(settings, "scene");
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
	delete static_cast<CanvasView *>(data);
}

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

// Tells libobs which scene this source draws, so it is activated and ticked like a nested scene's children.
void enumChildren(void *data, obs_source_enum_proc_t proc, void *param)
{
	if (g_depth > 0) {
		return; // a loop of canvas views: stop here
	}
	auto *v = static_cast<CanvasView *>(data);
	OBSSourceAutoRelease scene = current(v);
	if (scene && scene.Get() != v->source) {
		++g_depth;
		proc(v->source, scene, param);
		--g_depth;
	}
}

bool addScene(void *param, obs_source_t *scene)
{
	auto *list = static_cast<obs_property_t *>(param);
	const char *name = obs_source_get_name(scene);
	obs_property_list_add_string(list, name, name);
	return true;
}

void fillScenes(obs_property_t *list, const char *canvasName)
{
	obs_property_list_clear(list);
	OBSCanvasAutoRelease canvas =
		(!canvasName || !*canvasName) ? obs_get_main_canvas() : obs_get_canvas_by_name(canvasName);
	if (canvas) {
		obs_canvas_enum_scenes(canvas, addScene, list);
	}
}

bool canvasChanged(void *, obs_properties_t *props, obs_property_t *, obs_data_t *settings)
{
	fillScenes(obs_properties_get(props, "scene"), obs_data_get_string(settings, "canvas"));
	return true;
}

bool addCanvas(void *param, obs_canvas_t *canvas)
{
	auto *list = static_cast<obs_property_t *>(param);
	const uint32_t flags = obs_canvas_get_flags(canvas);
	if ((flags & MAIN) || (flags & EPHEMERAL)) {
		return true; // main is added first by the caller; previews and devices are not canvases a streamer made
	}
	const char *name = obs_canvas_get_name(canvas);
	obs_property_list_add_string(list, name, name);
	return true;
}

obs_properties_t *getProperties(void *data)
{
	obs_properties_t *props = obs_properties_create();
	obs_property_t *canvases = obs_properties_add_list(props, "canvas", obs_module_text("CanvasView.Canvas"),
							    OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(canvases, obs_module_text("CanvasView.Main"), "");
	obs_enum_canvases(addCanvas, canvases);
	obs_property_set_modified_callback2(canvases, canvasChanged, nullptr);

	obs_property_t *scenes = obs_properties_add_list(props, "scene", obs_module_text("CanvasView.Scene"),
							  OBS_COMBO_TYPE_EDITABLE, OBS_COMBO_FORMAT_STRING);
	auto *v = static_cast<CanvasView *>(data);
	fillScenes(scenes, v ? v->canvasName.c_str() : "");

	obs_properties_add_text(props, "hint", obs_module_text("CanvasView.Hint"), OBS_TEXT_INFO);
	return props;
}

void getDefaults(obs_data_t *settings)
{
	obs_data_set_default_string(settings, "canvas", "");
	obs_data_set_default_string(settings, "scene", "");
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
	info.enum_active_sources = enumChildren;
	info.enum_all_sources = enumChildren;
	info.get_properties = getProperties;
	obs_register_source(&info);
}

} // namespace fiji::app
