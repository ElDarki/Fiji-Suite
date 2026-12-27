#include "canvas-view-source.hpp"

#include <obs-module.h>
#include <obs.hpp>

#include <string>
#include <vector>

namespace fiji::app {

namespace {

constexpr const char *kSourceId = "fiji_canvas_view";
constexpr uint32_t kEmptySize = 256; // a source with no canvas to show keeps a size so it can be selected

// A "Fiji Canvas" source draws another canvas (the main one by default) inside any scene.
//
// How it draws: a canvas whose video is running (an output, a preview or a projector feeds it) already has its last
// finished frame in a texture, so that texture is drawn: it costs one quad and cannot loop. A canvas whose video is
// not running has no fresh texture, so its scenes are rendered into a small render target of ours first.
// Nested use (a canvas view inside a canvas that is itself being drawn by one) is refused with a depth guard, so two
// canvases that show each other cannot recurse. A suspended canvas has no video and shows nothing.
struct CanvasView {
	obs_source_t *source = nullptr;
	std::string canvasName; // empty: the main canvas
	gs_texrender_t *target = nullptr;
};

thread_local int g_depth = 0; // graphics thread only

obs_canvas_t *findCanvas(const std::string &name)
{
	return name.empty() ? obs_get_main_canvas() : obs_get_canvas_by_name(name.c_str());
}

bool canvasSize(obs_canvas_t *canvas, uint32_t &cx, uint32_t &cy)
{
	obs_video_info ovi;
	if (!canvas || !obs_canvas_has_video(canvas) || !obs_canvas_get_video_info(canvas, &ovi)) {
		return false;
	}
	cx = ovi.base_width;
	cy = ovi.base_height;
	return cx > 0 && cy > 0;
}

const char *getName(void *)
{
	return obs_module_text("CanvasView");
}

void update(void *data, obs_data_t *settings)
{
	auto *v = static_cast<CanvasView *>(data);
	v->canvasName = obs_data_get_string(settings, "canvas");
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
	if (v->target) {
		obs_enter_graphics();
		gs_texrender_destroy(v->target);
		obs_leave_graphics();
	}
	delete v;
}

uint32_t size(void *data, bool width)
{
	auto *v = static_cast<CanvasView *>(data);
	OBSCanvasAutoRelease canvas = findCanvas(v->canvasName);
	uint32_t cx = 0, cy = 0;
	if (!canvasSize(canvas, cx, cy)) {
		return kEmptySize;
	}
	return width ? cx : cy;
}

uint32_t getWidth(void *data)
{
	return size(data, true);
}

uint32_t getHeight(void *data)
{
	return size(data, false);
}

void drawTexture(gs_texture_t *tex, uint32_t cx, uint32_t cy)
{
	gs_effect_t *effect = obs_get_base_effect(OBS_EFFECT_DEFAULT);
	gs_eparam_t *image = gs_effect_get_param_by_name(effect, "image");
	gs_effect_set_texture(image, tex);
	while (gs_effect_loop(effect, "Draw")) {
		gs_draw_sprite(tex, 0, cx, cy);
	}
}

void videoRender(void *data, gs_effect_t *)
{
	auto *v = static_cast<CanvasView *>(data);
	if (g_depth > 0) {
		return; // inside another canvas view's render: never nest, so no loops
	}
	OBSCanvasAutoRelease canvas = findCanvas(v->canvasName);
	OBSCanvasAutoRelease own = obs_source_get_canvas(v->source);
	uint32_t cx = 0, cy = 0;
	if (!canvas || canvas == own || !canvasSize(canvas, cx, cy)) {
		return; // nothing chosen, itself, or a canvas without video (suspended)
	}

	++g_depth;
	if (obs_canvas_video_active(canvas)) {
		obs_render_canvas_texture(canvas);
	} else {
		if (!v->target) {
			v->target = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
		}
		gs_texrender_reset(v->target);
		if (gs_texrender_begin(v->target, cx, cy)) {
			vec4 clear;
			vec4_zero(&clear);
			gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
			gs_ortho(0.0f, float(cx), 0.0f, float(cy), -100.0f, 100.0f);
			gs_blend_state_push();
			gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
			obs_canvas_render(canvas);
			gs_blend_state_pop();
			gs_texrender_end(v->target);
			if (gs_texture_t *tex = gs_texrender_get_texture(v->target)) {
				drawTexture(tex, cx, cy);
			}
		}
	}
	--g_depth;
}

bool addCanvas(void *param, obs_canvas_t *canvas)
{
	auto *list = static_cast<obs_property_t *>(param);
	if (obs_canvas_get_flags(canvas) & MAIN) {
		return true; // added first by the caller
	}
	if (obs_canvas_get_flags(canvas) & EPHEMERAL) {
		return true; // previews and devices are not canvases a streamer made
	}
	const char *name = obs_canvas_get_name(canvas);
	obs_property_list_add_string(list, name, name);
	return true;
}

obs_properties_t *getProperties(void *)
{
	obs_properties_t *props = obs_properties_create();
	obs_property_t *list = obs_properties_add_list(props, "canvas", obs_module_text("CanvasView.Canvas"),
						       OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(list, obs_module_text("CanvasView.Main"), "");
	obs_enum_canvases(addCanvas, list);
	obs_properties_add_text(props, "hint", obs_module_text("CanvasView.Hint"), OBS_TEXT_INFO);
	return props;
}

void getDefaults(obs_data_t *settings)
{
	obs_data_set_default_string(settings, "canvas", "");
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
	info.video_render = videoRender;
	info.get_properties = getProperties;
	obs_register_source(&info);
}

} // namespace fiji::app
