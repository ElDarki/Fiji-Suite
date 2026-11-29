#include "scene-undo.hpp"

#include <obs-frontend-api.h>
#include <obs.hpp>

#include <cstring>
#include <vector>

namespace fiji::obs {

static bool save_undo_source_enum(obs_scene_t * /* scene */, obs_sceneitem_t *item, void *p)
{
	obs_source_t *source = obs_sceneitem_get_source(item);
	if (obs_obj_is_private(source) && !obs_source_removed(source)) {
		return true;
	}

	obs_data_array_t *array = (obs_data_array_t *)p;

	/* check if the source is already stored in the array */
	const char *name = obs_source_get_name(source);
	const size_t count = obs_data_array_count(array);
	for (size_t i = 0; i < count; i++) {
		OBSDataAutoRelease sourceData = obs_data_array_item(array, i);
		if (strcmp(name, obs_data_get_string(sourceData, "name")) == 0) {
			return true;
		}
	}

	if (obs_source_is_group(source)) {
		obs_scene_enum_items(obs_group_from_source(source), save_undo_source_enum, p);
	}

	OBSDataAutoRelease source_data = obs_save_source(source);
	obs_data_array_push_back(array, source_data);
	return true;
}

static bool undoing = false;

void undoRedoScene(const char *json)
{
	OBSDataAutoRelease base = obs_data_create_from_json(json);
	OBSDataArrayAutoRelease array = obs_data_get_array(base, "array");
	std::vector<OBSSource> sources;

	/* create missing sources */
	const size_t count = obs_data_array_count(array);
	sources.reserve(count);

	undoing = true;

	for (size_t i = 0; i < count; i++) {
		OBSDataAutoRelease data = obs_data_array_item(array, i);
		const char *name = obs_data_get_string(data, "name");
		const char *canvas_uuid = obs_data_get_string(data, "canvas_uuid");
		obs_canvas_t *canvas = nullptr;
		if (canvas_uuid && canvas_uuid[0] != '\0') {
			canvas = obs_get_canvas_by_uuid(canvas_uuid);
		}

		OBSSourceAutoRelease source = canvas ? obs_canvas_get_source_by_name(canvas, name) : obs_get_source_by_name(name);
		obs_canvas_release(canvas);
		if (!source) {
			source = obs_load_source(data);
		}

		sources.push_back(source.Get());

		/* update scene/group settings to restore their
					* contents to their saved settings */
		obs_scene_t *scene = obs_group_or_scene_from_source(source);
		if (scene) {
			OBSDataAutoRelease scene_settings = obs_data_get_obj(data, "settings");
			obs_source_update(source, scene_settings);
		}
	}

	/* actually load sources now */
	for (obs_source_t *source : sources) {
		obs_source_load2(source);
	}

	undoing = false;
}

std::string backupScene(obs_scene_t *scene)
{
	OBSDataArrayAutoRelease backup_array = obs_data_array_create();
	obs_scene_enum_items(scene, save_undo_source_enum, backup_array);
	auto scene_source = obs_scene_get_source(scene);
	OBSDataAutoRelease undo_scene_data = obs_save_source(scene_source);
	obs_data_array_push_back(backup_array, undo_scene_data);
	OBSDataAutoRelease backup_data = obs_data_create();
	obs_data_set_array(backup_data, "array", backup_array);
	return obs_data_get_json(backup_data);
}

bool undoingScene()
{
	return undoing;
}

void addSceneUndo(const QString &name, const std::string &undo, const std::string &redo)
{
	obs_frontend_add_undo_redo_action(name.toUtf8().constData(), undoRedoScene, undoRedoScene, undo.c_str(), redo.c_str(),
					  false);
}

void addTransformUndo(const QString &name, const std::string &undo, const std::string &redo)
{
	obs_frontend_add_undo_redo_action(
		name.toUtf8().constData(), [](const char *data) { obs_scene_load_transform_states(data); },
		[](const char *data) { obs_scene_load_transform_states(data); }, undo.c_str(), redo.c_str(), false);
}

} // namespace fiji::obs
