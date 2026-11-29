#include "canvas-clone.hpp"
#include "canvas-scenes.hpp"
#include "../model/display-fit.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <obs.hpp>
#include <util/threading.h>

#include <QMetaObject>
#include <QPointer>

#include <algorithm>
#include <cstring>
#include <list>
#include <map>
#include <string>

namespace fiji::obs {

namespace {
QVector<CanvasClone *> &registry()
{
	static QVector<CanvasClone *> list;
	return list;
}
} // namespace

// A canvas's size when it has no video info yet: from the canvas or clone that owns it.
static void knownCanvasSize(obs_canvas_t *c, uint32_t &width, uint32_t &height)
{
	for (auto e : CanvasScenes::all()) {
		if (e->canvas() == c) {
			width = e->width();
			height = e->height();
		}
	}
	for (auto e : CanvasClone::all()) {
		if (e->canvas() == c) {
			width = e->width();
			height = e->height();
		}
	}
}

struct CanvasClone::Impl {
	CanvasClone *self = nullptr;
	obs_canvas_t *canvas = nullptr;
	obs_weak_canvas_t *clone = nullptr;
	gs_vertbuffer_t *box = nullptr;
	obs_data_t *settings = nullptr;
	uint32_t canvas_width = 0;
	uint32_t canvas_height = 0;
	float zoom = 1.0f;
	float scrollX = 0.5f;
	float scrollY = 0.5f;
	std::list<OBSSource> transition_cache;
	std::list<OBSSource> scene_cache;
	std::map<obs_source_t *, obs_weak_source_t *> replace_sources;
	pthread_mutex_t replace_sources_mutex;

	obs_source_t *DuplicateSource(obs_source_t *source, obs_source_t *current);
	void DuplicateSceneItem(obs_sceneitem_t *item, obs_sceneitem_t *item2);
	void DrawBackdrop(float cx, float cy);
	void SceneDetectReplacedSource(obs_sceneitem_t *item, bool *change_source);
	void loadReplacements();
	void setUp();
	static void DrawPreview(void *data, uint32_t cx, uint32_t cy);
	static void Tick(void *param, float seconds);
	static void sourceCreated(void *param, calldata_t *cd);
	static void sourceRemoved(void *param, calldata_t *cd);
	static void sourceRenamed(void *param, calldata_t *cd);
};

void CanvasClone::Impl::setUp()
{
	canvas_width = (uint32_t)obs_data_get_int(settings, "width");
	canvas_height = (uint32_t)obs_data_get_int(settings, "height");

	auto clone_name = obs_data_get_string(settings, "clone");
	auto clone_canvas = clone_name[0] == '\0' ? obs_get_main_canvas() : obs_get_canvas_by_name(clone_name);
	if (clone_canvas) {
		clone = obs_canvas_get_weak_canvas(clone_canvas);
		obs_video_info ovi;
		if (obs_canvas_get_video_info(clone_canvas, &ovi)) {
			if (ovi.base_width > 0) {
				canvas_width = ovi.base_width;
			}
			if (ovi.base_height > 0) {
				canvas_height = ovi.base_height;
			}
		} else {
			knownCanvasSize(clone_canvas, canvas_width, canvas_height);
		}
		obs_canvas_release(clone_canvas);
	}
	if (canvas_width < 1) {
		canvas_width = 1080;
	}
	if (canvas_height < 1) {
		canvas_height = 1920;
	}

	std::string canvas_name = obs_data_get_string(settings, "name");
	if (canvas_name.empty()) {
		canvas_name = "Clone";
	}

	canvas = obs_get_canvas_by_name(canvas_name.c_str());
	if (canvas && obs_canvas_removed(canvas)) {
		obs_canvas_release(canvas);
		canvas = nullptr;
	} else if (canvas && obs_canvas_get_flags(canvas) != (ACTIVATE | SCENE_REF | EPHEMERAL)) {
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
			} else if (obs_canvas_get_flags(canvas) != (ACTIVATE | SCENE_REF | EPHEMERAL)) {
				obs_frontend_remove_canvas(canvas);
				obs_canvas_remove(canvas);
				obs_canvas_release(canvas);
				canvas = nullptr;
			} else {
				std::string name = obs_canvas_get_name(canvas);
				if (name != canvas_name) {
					obs_canvas_set_name(canvas, canvas_name.c_str());
				}
			}
		}
	}
	if (canvas) {
		obs_video_info ovi;
		if (!obs_canvas_get_video_info(canvas, &ovi) ||
		    (ovi.base_width != canvas_width || ovi.base_height != canvas_height || ovi.output_width != canvas_width ||
		     ovi.output_height != canvas_height)) {
			obs_get_video_info(&ovi);
			ovi.base_height = canvas_height;
			ovi.base_width = canvas_width;
			ovi.output_height = canvas_height;
			ovi.output_width = canvas_width;
			obs_canvas_reset_video(canvas, &ovi);
			blog(LOG_INFO, "[Fiji Suite] Canvas '%s' reset video %ux%u", canvas_name.c_str(), canvas_width,
			     canvas_height);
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
		canvas = obs_frontend_add_canvas(canvas_name.c_str(), &ovi, ACTIVATE | SCENE_REF | EPHEMERAL);
		blog(LOG_INFO, "[Fiji Suite] Add frontend canvas '%s' %ux%u", canvas_name.c_str(), canvas_width,
		     canvas_height);
		if (canvas) {
			obs_data_set_string(settings, "uuid", obs_canvas_get_uuid(canvas));
			obs_data_set_int(settings, "width", canvas_width);
			obs_data_set_int(settings, "height", canvas_height);
		}
	}
}

void CanvasClone::Impl::DrawPreview(void *data, uint32_t cx, uint32_t cy)
{
	auto window = static_cast<CanvasClone::Impl *>(data);
	if (!window || !window->canvas || obs_canvas_removed(window->canvas)) {
		return;
	}

	uint32_t sourceCX = window->canvas_width;
	if (sourceCX <= 0) {
		sourceCX = 1;
	}
	uint32_t sourceCY = window->canvas_height;
	if (sourceCY <= 0) {
		sourceCY = 1;
	}

	int x, y;
	float scale;

	fiji::model::scaleAndCenter(sourceCX, sourceCY, cx, cy, x, y, scale);
	//if (window->previewScale != scale)
	//	window->previewScale = scale;
	auto newCX = scale * float(sourceCX);
	auto newCY = scale * float(sourceCY);

	auto extraCx = (window->zoom - 1.0f) * newCX;
	auto extraCy = (window->zoom - 1.0f) * newCY;
	int newCx = newCX * window->zoom;
	int newCy = newCY * window->zoom;
	x -= extraCx * window->scrollX;
	y -= extraCy * window->scrollY;

	gs_viewport_push();
	gs_projection_push();

	gs_ortho(0.0f, newCx, 0.0f, newCy, -100.0f, 100.0f);
	gs_set_viewport(x, y, newCx, newCy);
	window->DrawBackdrop(newCx, newCy);

	const bool previous = gs_set_linear_srgb(true);

	gs_ortho(0.0f, float(sourceCX), 0.0f, float(sourceCY), -100.0f, 100.0f);
	gs_set_viewport(x, y, (int)newCX, (int)newCY);
	obs_canvas_render(window->canvas);

	gs_set_linear_srgb(previous);

	gs_ortho(float(-x), newCX + float(x), float(-y), newCY + float(y), -100.0f, 100.0f);
	gs_reset_viewport();

	gs_projection_pop();
	gs_viewport_pop();
}

void CanvasClone::Impl::Tick(void *data, float seconds)
{
	UNUSED_PARAMETER(seconds);
	auto ccd = static_cast<CanvasClone::Impl *>(data);
	if (!ccd->clone) {
		auto clone_name = obs_data_get_string(ccd->settings, "clone");
		auto clone_canvas = clone_name[0] == '\0' ? obs_get_main_canvas() : obs_get_canvas_by_name(clone_name);
		if (clone_canvas) {
			ccd->clone = obs_canvas_get_weak_canvas(clone_canvas);
			obs_video_info ovi;
			if (obs_canvas_get_video_info(clone_canvas, &ovi)) {
				if (ovi.base_width > 0) {
					ccd->canvas_width = ovi.base_width;
				}
				if (ovi.base_height > 0) {
					ccd->canvas_height = ovi.base_height;
				}
			}
			obs_canvas_release(clone_canvas);
		}
	}
	if (!ccd->clone) {
		return;
	}
	obs_canvas_t *c = obs_weak_canvas_get_canvas(ccd->clone);
	if (!c) {
		return;
	}
	if (c == ccd->canvas) {
		obs_canvas_release(c);
		return;
	}
	obs_video_info ovi;
	if (obs_canvas_get_video_info(c, &ovi)) {
		if (ovi.base_width > 0 && ccd->canvas_width != ovi.base_width) {
			ccd->canvas_width = ovi.base_width;
		}
		if (ovi.base_height > 0 && ccd->canvas_height != ovi.base_height) {
			ccd->canvas_height = ovi.base_height;
		}
	} else {
		knownCanvasSize(c, ccd->canvas_width, ccd->canvas_height);
	}
	if (obs_canvas_get_video_info(ccd->canvas, &ovi)) {
		if (ovi.base_width != ccd->canvas_width || ovi.base_height != ccd->canvas_height ||
		    ovi.output_width != ccd->canvas_width || ovi.output_height != ccd->canvas_height) {
			obs_get_video_info(&ovi);
			ovi.base_height = ccd->canvas_height;
			ovi.base_width = ccd->canvas_width;
			ovi.output_height = ccd->canvas_height;
			ovi.output_width = ccd->canvas_width;
			obs_canvas_reset_video(ccd->canvas, &ovi);
			blog(LOG_INFO, "[Fiji Suite] Canvas '%s' reset video %ux%u", obs_canvas_get_name(ccd->canvas),
			     ccd->canvas_width, ccd->canvas_height);
		}
	}
	for (int i = 0; i < MAX_CHANNELS; i++) {
		obs_source_t *s = obs_canvas_get_channel(c, i);
		obs_source_t *s2 = obs_canvas_get_channel(ccd->canvas, i);
		if (!s && !s2) {
			continue;
		}
		if (s2 && !s) {
			obs_canvas_set_channel(ccd->canvas, i, nullptr);
			obs_source_release(s2);
			continue;
		}

		obs_source_t *s3 = ccd->DuplicateSource(s, s2);
		if (s3 != s2) {
			obs_canvas_set_channel(ccd->canvas, i, s3);
		}
		obs_source_release(s);
		obs_source_release(s2);
		obs_source_release(s3);
	}

	obs_canvas_release(c);
}

void CanvasClone::Impl::DrawBackdrop(float cx, float cy)
{
	if (!box) {
		return;
	}

	GS_DEBUG_MARKER_BEGIN(GS_DEBUG_COLOR_DEFAULT, "DrawBackdrop");

	gs_effect_t *solid = obs_get_base_effect(OBS_EFFECT_SOLID);
	gs_eparam_t *color = gs_effect_get_param_by_name(solid, "color");
	gs_technique_t *tech = gs_effect_get_technique(solid, "Solid");

	vec4 colorVal;
	vec4_set(&colorVal, 0.0f, 0.0f, 0.0f, 1.0f);
	gs_effect_set_vec4(color, &colorVal);

	gs_technique_begin(tech);
	gs_technique_begin_pass(tech, 0);
	gs_matrix_push();
	gs_matrix_identity();
	gs_matrix_scale3f(float(cx), float(cy), 1.0f);

	gs_load_vertexbuffer(box);
	gs_draw(GS_TRISTRIP, 0, 0);

	gs_matrix_pop();
	gs_technique_end_pass(tech);
	gs_technique_end(tech);

	gs_load_vertexbuffer(nullptr);

	GS_DEBUG_MARKER_END();
}

void CanvasClone::Impl::SceneDetectReplacedSource(obs_sceneitem_t *item, bool *change_source)
{
	obs_source_t *source = obs_sceneitem_get_source(item);
	pthread_mutex_lock(&replace_sources_mutex);
	if (replace_sources.find(source) != replace_sources.end()) {
		pthread_mutex_unlock(&replace_sources_mutex);
		*change_source = true;
		return;
	}
	pthread_mutex_unlock(&replace_sources_mutex);
	obs_scene_t *scene = obs_scene_from_source(source);
	if (!scene) {
		scene = obs_group_from_source(source);
	}
	if (scene) {
		std::list<obs_sceneitem_t *> items;
		obs_scene_enum_items(
			scene,
			[](obs_scene_t *scene, obs_sceneitem_t *item, void *param) {
				UNUSED_PARAMETER(scene);
				auto items = (std::list<obs_sceneitem_t *> *)param;
				obs_sceneitem_addref(item);
				items->push_back(item);
				return true;
			},
			&items);
		for (auto &item2 : items) {
			if (!*change_source) {
				SceneDetectReplacedSource(item2, change_source);
			}
			obs_sceneitem_release(item2);
		}
	}
}

obs_source_t *CanvasClone::Impl::DuplicateSource(obs_source_t *source, obs_source_t *current)
{
	if (!source) {
		return nullptr;
	}

	const char *source_name = obs_source_get_name(source);

	pthread_mutex_lock(&replace_sources_mutex);
	if (obs_obj_is_private(source) && source_name) {
		for (auto it : replace_sources) {
			const char *replace_name = obs_source_get_name(it.first);
			if (replace_name && strcmp(source_name, replace_name) == 0) {
				obs_source_t *s = obs_weak_source_get_source(it.second);
				if (s) {
					source = s;
					obs_source_release(s);
					source_name = obs_source_get_name(source);
					break;
				}
			}
		}
	} else {
		auto replace = replace_sources.find(source);
		if (replace != replace_sources.end()) {
			obs_source_t *s = obs_weak_source_get_source(replace->second);
			if (s) {
				source = s;
				obs_source_release(s);
				source_name = obs_source_get_name(source);
			}
		}
	}
	pthread_mutex_unlock(&replace_sources_mutex);

	obs_source_t *duplicate = nullptr;

	enum obs_source_type source_type = obs_source_get_type(source);
	if (source_type == OBS_SOURCE_TYPE_TRANSITION) {
		if ((current && !source) || (source && !current) ||
		    (source && current && strcmp(obs_source_get_name(current), source_name) != 0)) {
			for (auto cached : transition_cache) {
				if (strcmp(obs_source_get_name(cached), source_name) != 0) {
					continue;
				}
				duplicate = obs_source_get_ref(cached);
				if (!duplicate) {
					continue;
				}
				OBSDataAutoRelease origSettings = obs_source_get_settings(source);
				OBSDataAutoRelease dupSettings = obs_source_get_settings(duplicate);
				std::string origSettingsJson = obs_data_get_json(origSettings);
				std::string dupSettingsJson = obs_data_get_json(dupSettings);
				if (origSettingsJson != dupSettingsJson) {
					obs_source_update(duplicate, origSettings);
				}
				break;
			}
			if (!duplicate) {
				duplicate = obs_source_duplicate(source, source_name, true);
				transition_cache.push_back(duplicate);
				if (transition_cache.size() > 25) {
					transition_cache.pop_front();
				}
			}

			obs_transition_set_size(duplicate, obs_source_get_width(source), obs_source_get_height(source));
			obs_transition_set_alignment(duplicate, obs_transition_get_alignment(source));
			obs_transition_set_scale_type(duplicate, obs_transition_get_scale_type(source));
		} else {
			duplicate = obs_source_get_ref(current);
		}
		obs_source_t *sa = obs_transition_get_source(source, OBS_TRANSITION_SOURCE_A);
		obs_source_t *sa2 = obs_transition_get_source(duplicate, OBS_TRANSITION_SOURCE_A);
		obs_source_t *sa3 = DuplicateSource(sa, sa2);
		obs_source_t *sb = obs_transition_get_source(source, OBS_TRANSITION_SOURCE_B);
		obs_source_t *sb2 = obs_transition_get_source(duplicate, OBS_TRANSITION_SOURCE_B);
		obs_source_t *sb3 = DuplicateSource(sb, sb2);
		if (sa3 != sa2) {
			obs_transition_set(duplicate, sa3);
		}
		if (sb3 && sb3 != sb2) {
			obs_transition_start(duplicate,
					     obs_transition_fixed(source) ? OBS_TRANSITION_MODE_AUTO : OBS_TRANSITION_MODE_MANUAL,
					     obs_frontend_get_transition_duration(), sb3);
		}

		if (!obs_transition_fixed(source)) {
			obs_transition_set_manual_time(duplicate, obs_transition_get_time(source));
		}
		obs_source_release(sa);
		obs_source_release(sa2);
		obs_source_release(sa3);
		obs_source_release(sb);
		obs_source_release(sb2);
		obs_source_release(sb3);
	} else if (source_type == OBS_SOURCE_TYPE_SCENE) {
		obs_scene_t *scene = obs_scene_from_source(source);
		if (!scene) {
			scene = obs_group_from_source(source);
		}

		std::list<obs_sceneitem_t *> items;
		obs_scene_enum_items(
			scene,
			[](obs_scene_t *scene, obs_sceneitem_t *item, void *param) {
				UNUSED_PARAMETER(scene);
				auto items = (std::list<obs_sceneitem_t *> *)param;
				obs_sceneitem_addref(item);
				items->push_back(item);
				return true;
			},
			&items);
		bool change_source = false;
		for (auto &item : items) {
			if (!change_source) {
				SceneDetectReplacedSource(item, &change_source);
			}
			obs_sceneitem_release(item);
		}
		if (!change_source) {
			duplicate = obs_source_get_ref(source);
		} else if (current && source &&
			   ((!change_source && current == source) ||
			    (current != source && strcmp(obs_source_get_name(current), source_name) == 0))) {
			duplicate = obs_source_get_ref(current);
		} else {
			for (auto cached : scene_cache) {
				if (strcmp(obs_source_get_name(cached), source_name) == 0) {
					duplicate = obs_source_get_ref(cached);
					break;
				}
			}
			if (!duplicate) {
				//duplicate = obs_source_duplicate(source, source_name, true);
				duplicate =
					obs_scene_get_source(obs_scene_duplicate(scene, source_name, OBS_SCENE_DUP_PRIVATE_REFS));
				scene_cache.push_back(duplicate);
				if (scene_cache.size() > 50) {
					scene_cache.pop_front();
				}
			}
			auto cx = obs_source_get_base_width(source);
			auto cy = obs_source_get_base_height(source);
			if (cx && cy &&
			    (cx != obs_source_get_base_width(duplicate) || cy != obs_source_get_base_height(duplicate))) {
				obs_source_save(duplicate);
				auto ss = obs_source_get_settings(duplicate);
				obs_data_set_bool(ss, "custom_size", true);
				obs_data_set_int(ss, "cx", cx);
				obs_data_set_int(ss, "cy", cy);
				obs_data_release(ss);
				obs_source_load(duplicate);
			}
		}
		if (duplicate != source) {
			obs_scene_t *scene2 = obs_scene_from_source(duplicate);
			if (!scene2) {
				scene2 = obs_group_from_source(duplicate);
			}
			if (!scene2) {
				return nullptr;
			}

			std::list<obs_sceneitem_t *> items;
			obs_scene_enum_items(
				scene2,
				[](obs_scene_t *scene, obs_sceneitem_t *item, void *param) {
					UNUSED_PARAMETER(scene);
					auto items = (std::list<obs_sceneitem_t *> *)param;
					obs_sceneitem_addref(item);
					items->push_back(item);
					return true;
				},
				&items);
			for (auto &item : items) {
				auto source = obs_sceneitem_get_source(item);
				auto source_name = obs_source_get_name(source);
				if (!obs_scene_find_source(scene, source_name)) {
					//item not found in original scene
					bool found = false;
					pthread_mutex_lock(&replace_sources_mutex);
					for (auto it = replace_sources.begin(); !found && it != replace_sources.end(); it++) {
						if (obs_weak_source_references_source(it->second, source) &&
						    obs_scene_find_source(scene, obs_source_get_name(it->first))) {
							found = true;
						}
					}
					pthread_mutex_unlock(&replace_sources_mutex);
					if (!found) {
						obs_sceneitem_remove(item);
					}
				}
				obs_sceneitem_release(item);
			}
			items.clear();

			obs_scene_enum_items(
				scene,
				[](obs_scene_t *scene, obs_sceneitem_t *item, void *param) {
					UNUSED_PARAMETER(scene);
					auto items = (std::list<obs_sceneitem_t *> *)param;
					obs_sceneitem_addref(item);
					items->push_back(item);
					return true;
				},
				&items);
			for (auto &item : items) {
				obs_sceneitem_t *item2 =
					obs_scene_find_source(scene2, obs_source_get_name(obs_sceneitem_get_source(item)));
				obs_sceneitem_t *item3 = nullptr;
				obs_source_t *source = obs_sceneitem_get_source(item);
				obs_source_t *source2 = obs_sceneitem_get_source(item2);
				obs_source_t *source3 = DuplicateSource(source, source2);
				if (!item2) {
					item2 = obs_scene_find_source(scene2, obs_source_get_name(source3));
					source2 = obs_sceneitem_get_source(item2);
				}
				if (source2 && source3 != source2) {
					obs_sceneitem_remove(item2);
					item3 = obs_scene_add(scene2, source3);
				} else if (!item2) {
					item3 = obs_scene_add(scene2, source3);
				} else {
					item3 = item2;
				}
				DuplicateSceneItem(item, item3);
				obs_source_release(source3);
				obs_sceneitem_release(item);
			}
		}
	} else {
		duplicate = obs_source_get_ref(source);
	}

	return duplicate;
}

void CanvasClone::Impl::DuplicateSceneItem(obs_sceneitem_t *item, obs_sceneitem_t *item2)
{
	if (!item || !item2) {
		return;
	}
	struct obs_transform_info transform;
	struct obs_transform_info transform2;
	obs_sceneitem_get_info2(item, &transform);
	obs_sceneitem_get_info2(item2, &transform2);
	if (memcmp(&transform, &transform2, sizeof(struct obs_transform_info)) != 0) {
		obs_sceneitem_set_info2(item2, &transform);
	}
	struct obs_sceneitem_crop crop;
	struct obs_sceneitem_crop crop2;
	obs_sceneitem_get_crop(item, &crop);
	obs_sceneitem_get_crop(item2, &crop2);
	if (memcmp(&crop, &crop2, sizeof(struct obs_sceneitem_crop)) != 0) {
		obs_sceneitem_set_crop(item2, &crop);
	}
	enum obs_blending_method blend_method = obs_sceneitem_get_blending_method(item);
	enum obs_blending_method blend_method2 = obs_sceneitem_get_blending_method(item2);
	if (blend_method != blend_method2) {
		obs_sceneitem_set_blending_method(item, blend_method);
	}

	enum obs_blending_type blending_type = obs_sceneitem_get_blending_mode(item);
	enum obs_blending_type blending_type2 = obs_sceneitem_get_blending_mode(item2);
	if (blending_type != blending_type2) {
		obs_sceneitem_set_blending_mode(item2, blending_type);
	}

	bool visible = obs_sceneitem_visible(item);
	bool visible2 = obs_sceneitem_visible(item2);
	if (visible != visible2) {
		obs_sceneitem_set_visible(item2, visible);
	}

	enum obs_scale_type scale_type = obs_sceneitem_get_scale_filter(item);
	enum obs_scale_type scale_type2 = obs_sceneitem_get_scale_filter(item2);
	if (scale_type != scale_type2) {
		obs_sceneitem_set_scale_filter(item2, scale_type);
	}

	obs_source_t *show_transition = obs_sceneitem_get_transition(item, true);
	obs_source_t *show_transition2 = obs_sceneitem_get_transition(item2, true);
	obs_source_t *show_transition3 = DuplicateSource(show_transition, show_transition2);
	if (show_transition3 != show_transition2) {
		obs_sceneitem_set_transition(item2, true, show_transition3);
	}
	obs_source_release(show_transition3);

	obs_source_t *hide_transition = obs_sceneitem_get_transition(item, false);
	obs_source_t *hide_transition2 = obs_sceneitem_get_transition(item2, false);
	obs_source_t *hide_transition3 = DuplicateSource(hide_transition, hide_transition2);
	if (hide_transition3 != hide_transition2) {
		obs_sceneitem_set_transition(item2, false, hide_transition3);
	}
	obs_source_release(hide_transition3);

	uint32_t show_transition_duration = obs_sceneitem_get_transition_duration(item, true);
	uint32_t show_transition_duration2 = obs_sceneitem_get_transition_duration(item2, true);
	if (show_transition_duration != show_transition_duration2) {
		obs_sceneitem_set_transition_duration(item2, true, show_transition_duration);
	}

	uint32_t hide_transition_duration = obs_sceneitem_get_transition_duration(item, false);
	uint32_t hide_transition_duration2 = obs_sceneitem_get_transition_duration(item2, false);
	if (hide_transition_duration != hide_transition_duration2) {
		obs_sceneitem_set_transition_duration(item2, false, hide_transition_duration);
	}

	int order_position = obs_sceneitem_get_order_position(item);
	int order_position2 = obs_sceneitem_get_order_position(item2);
	if (order_position != order_position2) {
		obs_sceneitem_set_order_position(item2, order_position);
	}
}


// A source a replacement can name: an input or a scene, not private, and of the cloned canvas if canvas-bound.
static bool choosable(CanvasClone::Impl *d, obs_source_t *source)
{
	if (!source || obs_obj_is_private(source)) {
		return false;
	}
	auto st = obs_source_get_type(source);
	if (st != OBS_SOURCE_TYPE_INPUT && st != OBS_SOURCE_TYPE_SCENE) {
		return false;
	}
	obs_canvas_t *c = obs_source_get_canvas(source);
	if (c) {
		obs_canvas_t *cc = obs_weak_canvas_get_canvas(d->clone);
		obs_canvas_release(c);
		obs_canvas_release(cc);
		if (cc != c) {
			return false;
		}
	}
	return true;
}

void CanvasClone::Impl::loadReplacements()
{
	auto clone_name = obs_data_get_string(settings, "clone");
	OBSCanvasAutoRelease clone_canvas = clone_name[0] == '\0' ? obs_get_main_canvas() : obs_get_canvas_by_name(clone_name);
	pthread_mutex_lock(&replace_sources_mutex);
	for (auto &it : replace_sources) {
		obs_weak_source_release(it.second);
	}
	replace_sources.clear();
	pthread_mutex_unlock(&replace_sources_mutex);
	OBSDataArrayAutoRelease arr = obs_data_get_array(settings, "replace_sources");
	const size_t count = obs_data_array_count(arr);
	for (size_t i = 0; i < count; i++) {
		OBSDataAutoRelease t = obs_data_array_item(arr, i);
		if (!t) {
			continue;
		}
		auto src_name = obs_data_get_string(t, "source");
		auto dst_name = obs_data_get_string(t, "replacement");
		if (!src_name || !dst_name || src_name[0] == '\0' || dst_name[0] == '\0') {
			continue;
		}
		obs_source_t *src = clone_canvas ? obs_canvas_get_source_by_name(clone_canvas, src_name) : nullptr;
		if (!src) {
			src = obs_get_source_by_name(src_name);
		}
		obs_source_t *dst = clone_canvas ? obs_canvas_get_source_by_name(clone_canvas, dst_name) : nullptr;
		if (!dst) {
			dst = obs_get_source_by_name(dst_name);
		}
		if (src && dst && src != dst) {
			pthread_mutex_lock(&replace_sources_mutex);
			replace_sources[src] = obs_source_get_weak_source(dst);
			pthread_mutex_unlock(&replace_sources_mutex);
		}
		obs_source_release(src);
		obs_source_release(dst);
	}
}

static void post(CanvasClone *self, std::function<void(CanvasClone *)> f)
{
	QPointer<CanvasClone> guard(self);
	QMetaObject::invokeMethod(self, [guard, f] {
		if (guard)
			f(guard.data());
	});
}

void CanvasClone::Impl::sourceCreated(void *param, calldata_t *cd)
{
	auto d = static_cast<Impl *>(param);
	auto source = static_cast<obs_source_t *>(calldata_ptr(cd, "source"));
	if (!choosable(d, source)) {
		return;
	}
	const QString name = QString::fromUtf8(obs_source_get_name(source));
	const QString uuid = QString::fromUtf8(obs_source_get_uuid(source));
	post(d->self, [name, uuid](CanvasClone *c) { emit c->sourceAdded(name, uuid); });
}

void CanvasClone::Impl::sourceRemoved(void *param, calldata_t *cd)
{
	auto d = static_cast<Impl *>(param);
	auto source = static_cast<obs_source_t *>(calldata_ptr(cd, "source"));
	pthread_mutex_lock(&d->replace_sources_mutex);
	for (auto it = d->replace_sources.begin(); it != d->replace_sources.end();) {
		if (it->first == source || obs_weak_source_references_source(it->second, source)) {
			obs_weak_source_release(it->second);
			it = d->replace_sources.erase(it);
		} else {
			++it;
		}
	}
	pthread_mutex_unlock(&d->replace_sources_mutex);
	const QString name = QString::fromUtf8(obs_source_get_name(source));
	post(d->self, [name](CanvasClone *c) { emit c->sourceRemoved(name); });
}

void CanvasClone::Impl::sourceRenamed(void *param, calldata_t *cd)
{
	auto d = static_cast<Impl *>(param);
	auto source = static_cast<obs_source_t *>(calldata_ptr(cd, "source"));
	const QString prev = QString::fromUtf8(calldata_string(cd, "prev_name"));
	const QString name = QString::fromUtf8(obs_source_get_name(source));
	const QString uuid = QString::fromUtf8(obs_source_get_uuid(source));
	const bool add = choosable(d, source);
	post(d->self, [prev, name, uuid, add](CanvasClone *c) {
		emit c->sourceRemoved(prev);
		if (add)
			emit c->sourceAdded(name, uuid);
	});
}

CanvasClone::CanvasClone(obs_data *settings, QObject *parent) : QObject(parent), d(std::make_unique<Impl>())
{
	d->self = this;
	d->settings = settings;
	pthread_mutex_init(&d->replace_sources_mutex, nullptr);
	obs_enter_graphics();
	gs_render_start(true);
	gs_vertex2f(0.0f, 0.0f);
	gs_vertex2f(0.0f, 1.0f);
	gs_vertex2f(1.0f, 0.0f);
	gs_vertex2f(1.0f, 1.0f);
	d->box = gs_render_save();
	obs_leave_graphics();
	registry().append(this);
	d->setUp();
	d->loadReplacements();
	obs_add_tick_callback(Impl::Tick, d.get());
	auto sh = obs_get_signal_handler();
	signal_handler_connect(sh, "source_create", Impl::sourceCreated, d.get());
	signal_handler_connect(sh, "source_remove", Impl::sourceRemoved, d.get());
	signal_handler_connect(sh, "source_rename", Impl::sourceRenamed, d.get());
}

CanvasClone::~CanvasClone()
{
	auto sh = obs_get_signal_handler();
	signal_handler_disconnect(sh, "source_create", Impl::sourceCreated, d.get());
	signal_handler_disconnect(sh, "source_remove", Impl::sourceRemoved, d.get());
	signal_handler_disconnect(sh, "source_rename", Impl::sourceRenamed, d.get());
	registry().removeAll(this);
	obs_remove_tick_callback(Impl::Tick, d.get());
	obs_data_release(d->settings);
	obs_weak_canvas_release(d->clone);
	obs_frontend_remove_canvas(d->canvas);
	obs_canvas_remove(d->canvas);
	obs_canvas_release(d->canvas);
	obs_enter_graphics();
	gs_vertexbuffer_destroy(d->box);
	obs_leave_graphics();
	pthread_mutex_lock(&d->replace_sources_mutex);
	for (auto &it : d->replace_sources) {
		obs_weak_source_release(it.second);
	}
	d->replace_sources.clear();
	pthread_mutex_unlock(&d->replace_sources_mutex);
	pthread_mutex_destroy(&d->replace_sources_mutex);
}

QVector<CanvasClone *> CanvasClone::all()
{
	return registry();
}

obs_canvas *CanvasClone::canvas() const
{
	return d->canvas;
}

QString CanvasClone::uuid() const
{
	return d->canvas ? QString::fromUtf8(obs_canvas_get_uuid(d->canvas)) : QString();
}

uint32_t CanvasClone::width() const
{
	return d->canvas_width;
}

uint32_t CanvasClone::height() const
{
	return d->canvas_height;
}

long long CanvasClone::color() const
{
	return obs_data_get_int(d->settings, "color");
}

void CanvasClone::updateSettings(obs_data *s)
{
	if (s) {
		obs_data_release(d->settings);
		d->settings = s;
	}
	auto &settings = d->settings;
	auto &clone = d->clone;
	auto &canvas = d->canvas;
	auto &canvas_width = d->canvas_width;
	auto &canvas_height = d->canvas_height;
	obs_weak_canvas_release(clone);
	clone = nullptr;
	auto clone_name = obs_data_get_string(settings, "clone");
	auto clone_canvas = clone_name[0] == '\0' ? obs_get_main_canvas() : obs_get_canvas_by_name(clone_name);
	if (clone_canvas) {
		clone = obs_canvas_get_weak_canvas(clone_canvas);
		obs_video_info ovi;
		if (obs_canvas_get_video_info(clone_canvas, &ovi)) {
			if (ovi.base_width > 0) {
				canvas_width = ovi.base_width;
			}
			if (ovi.base_height > 0) {
				canvas_height = ovi.base_height;
			}
		} else {
			knownCanvasSize(clone_canvas, canvas_width, canvas_height);
		}
		obs_canvas_release(clone_canvas);
	} else {
		canvas_width = (uint32_t)obs_data_get_int(settings, "width");
		canvas_height = (uint32_t)obs_data_get_int(settings, "height");
	}
	if (canvas_width < 1) {
		canvas_width = 1080;
	}
	if (canvas_height < 1) {
		canvas_height = 1920;
	}

	obs_video_info ovi;
	if (obs_canvas_get_video_info(canvas, &ovi) && (ovi.base_width != canvas_width || ovi.base_height != canvas_height ||
							ovi.output_width != canvas_width || ovi.output_height != canvas_height)) {
		obs_get_video_info(&ovi);
		ovi.base_height = canvas_height;
		ovi.base_width = canvas_width;
		ovi.output_height = canvas_height;
		ovi.output_width = canvas_width;
		obs_canvas_reset_video(canvas, &ovi);
		blog(LOG_INFO, "[Fiji Suite] Canvas '%s' reset video %ux%u", obs_canvas_get_name(canvas), canvas_width,
		     canvas_height);
	}
	d->loadReplacements();
	emit replacementsChanged();
}

QVector<CanvasClone::SourceChoice> CanvasClone::sourceChoices() const
{
	struct Ctx {
		Impl *d;
		QVector<SourceChoice> list;
	} ctx{d.get(), {}};
	auto add = [](void *param, obs_source_t *source) {
		auto c = static_cast<Ctx *>(param);
		if (choosable(c->d, source)) {
			c->list.append({QString::fromUtf8(obs_source_get_name(source)), QString::fromUtf8(obs_source_get_uuid(source))});
		}
		return true;
	};
	obs_enum_sources(add, &ctx);
	if (obs_canvas_t *cc = obs_weak_canvas_get_canvas(d->clone)) {
		obs_canvas_enum_scenes(cc, add, &ctx);
		obs_canvas_release(cc);
	}
	std::stable_sort(ctx.list.begin(), ctx.list.end(),
			 [](const SourceChoice &a, const SourceChoice &b) { return a.name.compare(b.name, Qt::CaseInsensitive) < 0; });
	return ctx.list;
}

QVector<QPair<QString, QString>> CanvasClone::replacements() const
{
	QVector<QPair<QString, QString>> out(Replacements);
	OBSDataArrayAutoRelease arr = obs_data_get_array(d->settings, "replace_sources");
	const size_t count = obs_data_array_count(arr);
	for (size_t i = 0; i < count && int(i) < Replacements; i++) {
		OBSDataAutoRelease t = obs_data_array_item(arr, i);
		if (t) {
			out[int(i)] = {QString::fromUtf8(obs_data_get_string(t, "source")),
				       QString::fromUtf8(obs_data_get_string(t, "replacement"))};
		}
	}
	return out;
}

void CanvasClone::setReplacement(int index, bool replacement, const QString &name)
{
	const char *key = replacement ? "replacement" : "source";
	OBSDataArrayAutoRelease arr = obs_data_get_array(d->settings, "replace_sources");
	OBSDataAutoRelease item = obs_data_array_item(arr, size_t(index));
	if (!item) {
		item = obs_data_create();
		obs_data_array_push_back(arr, item);
	} else if (strcmp(obs_data_get_string(item, key), name.toUtf8().constData()) != 0) {
		obs_data_set_string(item, key, name.toUtf8().constData());
		d->loadReplacements();
	}
}

QString CanvasClone::storedString(const QString &key) const
{
	return QString::fromUtf8(obs_data_get_string(d->settings, key.toUtf8().constData()));
}

bool CanvasClone::storedBool(const QString &key, bool fallback) const
{
	obs_data_set_default_bool(d->settings, key.toUtf8().constData(), fallback);
	return obs_data_get_bool(d->settings, key.toUtf8().constData());
}

void CanvasClone::setStoredString(const QString &key, const QString &value)
{
	obs_data_set_string(d->settings, key.toUtf8().constData(), value.toUtf8().constData());
}

void CanvasClone::setStoredBool(const QString &key, bool value)
{
	obs_data_set_bool(d->settings, key.toUtf8().constData(), value);
}

QVector<model::SavedProjector> CanvasClone::savedProjectors() const
{
	QVector<model::SavedProjector> out;
	OBSDataArrayAutoRelease pa = obs_data_get_array(d->settings, "projectors");
	const size_t count = obs_data_array_count(pa);
	for (size_t i = 0; i < count; i++) {
		OBSDataAutoRelease p = obs_data_array_item(pa, i);
		if (!p) {
			continue;
		}
		model::SavedProjector s;
		s.monitor = (int)obs_data_get_int(p, "monitor");
		s.geometry = QByteArray::fromBase64(QByteArray(obs_data_get_string(p, "geometry")));
		s.alwaysOnTop = obs_data_get_bool(p, "alwaysOnTop");
		s.alwaysOnTopOverridden = obs_data_get_bool(p, "alwaysOnTopOverridden");
		out.append(s);
	}
	return out;
}

void CanvasClone::setSavedProjectors(const QVector<model::SavedProjector> &projectors)
{
	OBSDataArrayAutoRelease pa = obs_data_array_create();
	for (const auto &s : projectors) {
		OBSDataAutoRelease p = obs_data_create();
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

void CanvasClone::screenshot()
{
	OBSSourceAutoRelease source = obs_canvas_get_channel(d->canvas, 0);
	if (source) {
		obs_frontend_take_source_screenshot(source);
	}
}

void CanvasClone::attachPreview(obs_display *display)
{
	obs_display_add_draw_callback(display, Impl::DrawPreview, d.get());
}

void CanvasClone::detachPreview(obs_display *display)
{
	obs_display_remove_draw_callback(display, Impl::DrawPreview, d.get());
}

} // namespace fiji::obs
