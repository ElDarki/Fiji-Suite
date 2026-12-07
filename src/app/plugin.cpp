#include <obs.hpp>
#include <obs-frontend-api.h>
#include <util/config-file.h>
#include <QCheckBox>
#include "../view/config-dialog.hpp"
#include "../obs/obs-scene-items.hpp"
#include <QPointer>
#include "../obs/settings-catalog.hpp"
#include "../obs/obs-hotkeys.hpp"
#include "../controller/settings-controller.hpp"
#include "deck-server.hpp"
#include "../bridge/deck-server.hpp"
#include <QDesktopServices>
#include <QUrl>
#include "../view/name-dialog.hpp"
#include "../view/canvas-clone-dock.hpp"
#include "../view/canvas-dock.hpp"
#include "canvas-docks.hpp"
#include "../obs/canvas-scenes.hpp"
#include "../view/multiview-dock.hpp"
#include "../view/picture.hpp"
#include "obs-picture.hpp"
#include "../view/projector.hpp"
#include "projectors.hpp"
#include "../controller/multiview-controller.hpp"
#include "../view/scenes-dock.hpp"
#include "../obs/followed-scenes.hpp"
#include "../view/sources-dock.hpp"
#include "../bridge/bot-link.hpp"
#include "../controller/command-dispatcher.hpp"
#include "../controller/deck-controller.hpp"
#include "../controller/outputs-controller.hpp"
#include "../controller/transform-controller.hpp"
#include "../controller/properties-controller.hpp"
#include "../controller/capture-controller.hpp"
#include "../controller/live-scenes-controller.hpp"
#include "../controller/transitions-controller.hpp"
#include "../controller/filters-controller.hpp"
#include "../controller/stats-controller.hpp"
#include "../controller/obs-command-handler.hpp"
#include "../controller/output-controller.hpp"
#include "../controller/update-checker.hpp"
#include "../model/deck-model.hpp"
#include "../model/reaction-profile.hpp"
#include "../controller/reaction-controller.hpp"
#include "../obs/obs-audio-level.hpp"
#include "reactive-image-source.hpp"
#include "../view/reaction-dock.hpp"
#include "../model/captures.hpp"
#include "../model/live-scenes.hpp"
#include "../model/filters.hpp"
#include "../model/output-stats.hpp"
#include "../obs/obs-data-store.hpp"
#include "../obs/obs-deck-hotkeys.hpp"
#include "../obs/obs-deck-steps.hpp"
#include "../obs/obs-look.hpp"
#include "../obs/main-outputs.hpp"
#include "../obs/output-catalog.hpp"
#include "../obs/item-transformer.hpp"
#include "../obs/property-session.hpp"
#include "../obs/scene-selection.hpp"
#include "../obs/obs-captures.hpp"
#include "../obs/obs-live-scenes.hpp"
#include "../obs/obs-transitions.hpp"
#include "../obs/obs-filters.hpp"
#include "../obs/obs-stats.hpp"
#include "../obs/github-releases.hpp"
#include "../obs/update-installer.hpp"
#include "../obs/request-obs-api.hpp"
#include "../state/deck-keys.hpp"
#include "../state/deck-toggles.hpp"
#include "../state/output-states.hpp"
#include "../view/restart-notice.hpp"
#include "../view/update-offer.hpp"
#include "../view/output-dock.hpp"
#include "../view/transform-dock.hpp"
#include "../view/properties-dock.hpp"
#include "../view/text.hpp"
#include "../view/icons.hpp"
#include "../obs/obs-icons.hpp"
#include "../view/capture-dock.hpp"
#include "../view/live-scenes-dock.hpp"
#include "../view/transitions-dock.hpp"
#include "../view/filters-dock.hpp"
#include "../view/stats-dock.hpp"
#include "../state/link-state.hpp"
#include "fiji-events.hpp"
#include <obs-websocket-api.h>
#include "../version.h"
#include <obs-frontend-api.h>
#include <obs.hpp>
#include <obs-module.h>
#include <QApplication>
#include <QDockWidget>
#include <QMainWindow>
#include <QMap>
#include <QMenu>
#include <util/dstr.h>

OBS_DECLARE_MODULE()
OBS_MODULE_AUTHOR("darkzeromex");
OBS_MODULE_USE_DEFAULT_LOCALE("fiji-suite", "en-US")

// The single dock mode this fork uses; see the comment on modesTabBar in obs_module_load.
#define DOCK_MODE "Default"
// Per-profile configuration file.
#define CONFIG_FILE "fiji-suite.json"

obs_data_t *current_profile_config = nullptr;

// The profile's settings, for src/obs (the outputs, the canvas colours); null before a profile is loaded.
obs_data_t *fiji_profile_config()
{
	return current_profile_config;
}
QTabBar *modesTabBar = nullptr;


OBSBasicSettings *configDialog = nullptr;
// What the settings dialogs ask of OBS and of the plugin (made at load; the hooks reach the core and the deck server).
static fiji::controller::SettingsController *settings_controller = nullptr;
static fiji::obs::ObsHotkeys *hotkey_port = nullptr;
// The Outputs dock's parts: the plugin's outputs (listed from the profile), OBS's own, the dock's hotkeys and the
// controller that starts them (one after another through its sequencer). Made with the docks.
struct OutputsParts {
	fiji::obs::OutputCatalog catalog;
	fiji::obs::MainOutputs main;
	fiji::obs::OutputHotkeys hotkeys;
	fiji::controller::OutputsController controller{catalog, main, hotkeys};
};
static OutputsParts *outputs = nullptr;
// Docks handed to obs_frontend_add_dock_by_id belong to OBS: it deletes them with its main window (before
// obs_module_unload) or in obs_frontend_remove_dock. QPointer turns null when that happens, so nothing here can
// reach a dock OBS has already freed, and nothing here deletes one.
QPointer<fiji::view::OutputDock> output_dock;

// For obs-websocket and the Multiview: the outputs, or null before the docks are made / after unload.
fiji::controller::OutputsController *fiji_outputs()
{
	return outputs ? &outputs->controller : nullptr;
}
// The Properties dock's parts: what is selected (followed in OBS), the shown source's form (OBS side) and the
// controller. The selection also drives the Filters and Transform docks. Made with the docks.
struct PropertiesParts {
	fiji::obs::SceneSelection selection;
	fiji::obs::PropertySession session;
	fiji::controller::PropertiesController controller{session};
};
static PropertiesParts *properties = nullptr;
static QPointer<fiji::view::PropertiesDock> properties_dock;

// For the Filters and Transform docks: show this source's (a filter's, a transition's) settings, and the dock.
void fiji_properties_open(OBSSource source)
{
	if (!properties) {
		return;
	}
	QMetaObject::invokeMethod(&properties->session, [source] {
		properties->session.show(source);
		if (properties_dock && properties_dock->parentWidget()) {
			properties_dock->parentWidget()->show();
		}
	}, Qt::QueuedConnection);
}

static void properties_follow_scene(OBSSource scene)
{
	if (properties) {
		QMetaObject::invokeMethod(&properties->selection, [scene] { properties->selection.sceneChanged(scene); },
					  Qt::QueuedConnection);
	}
}
// The Filters dock's parts: the shown source's filters (model), OBS's side (adapter and port) and the controller.
// Opening a filter shows it in the Properties dock. Made with the docks; the dock itself is OBS's to delete.
static void filters_open(const QString &key);
struct FiltersParts {
	fiji::model::FilterList model;
	fiji::obs::ObsFilters obs{model};
	fiji::controller::FiltersController controller{model, obs, filters_open};
};
static FiltersParts *filters = nullptr;
static QPointer<fiji::view::FiltersDock> filters_dock;

// For the Properties dock (src/view/properties-dock.cpp), from any thread: show this source's filters, or stop.
void fiji_filters_show(OBSSource source)
{
	if (filters) {
		QMetaObject::invokeMethod(&filters->obs, [source] { filters->obs.show(source); }, Qt::QueuedConnection);
	}
}

void fiji_filters_deselect(OBSSource source)
{
	if (filters) {
		QMetaObject::invokeMethod(&filters->obs, [source] { filters->obs.deselected(source); }, Qt::QueuedConnection);
	}
}

// A filter chosen in the Filters dock opens in the Properties dock.
static void filters_open(const QString &key)
{
	if (!filters || !properties) {
		return;
	}
	OBSSourceAutoRelease filter = filters->obs.filterSource(key);
	if (filter) {
		fiji_properties_open(OBSSource(filter.Get()));
	}
}
// The Transform dock's parts: the selected item (OBS side) and the controller. Made with the docks.
struct TransformParts {
	fiji::obs::ItemTransformer item;
	fiji::controller::TransformController controller{item};
};
static TransformParts *transform = nullptr;
static QPointer<fiji::view::TransformDock> transform_dock;
// Live Scenes: the list (model), OBS's scenes (port), what the dock and obs-websocket do with it (controller), and
// saving it with the scene collection. Made with the docks; the dock itself is OBS's to delete.
struct LiveScenesParts {
	fiji::model::LiveScenes model;
	fiji::obs::ObsScenes scenes;
	fiji::controller::LiveScenesController controller{model, scenes};
	std::unique_ptr<fiji::obs::ObsLiveScenesSync> sync;
};
LiveScenesParts *live_scenes = nullptr;
QPointer<fiji::view::LiveScenesDock> live_scenes_dock;

static void live_scenes_program_changed()
{
	if (live_scenes) {
		QMetaObject::invokeMethod(&live_scenes->model, [] { live_scenes->controller.programChanged(); },
					  Qt::QueuedConnection);
	}
}

// For obs-websocket (src/app/obs-websocket.cpp).
bool fiji_live_scenes_available()
{
	return live_scenes != nullptr;
}

QJsonArray fiji_live_scenes_list()
{
	return live_scenes ? live_scenes->model.toJson() : QJsonArray();
}

void fiji_live_scenes_change(const QString &scene, bool add)
{
	if (!live_scenes) {
		return;
	}
	QMetaObject::invokeMethod(&live_scenes->model, [scene, add] {
		if (add) {
			live_scenes->controller.add(scene);
		} else {
			live_scenes->controller.remove(scene);
		}
	});
}
CanvasDock *component_dock = nullptr;
// The Stats dock's parts: the rows (model), OBS's counters (adapter) and the clock's controller. Made with the docks;
// the dock itself is OBS's to delete.
struct StatsParts {
	fiji::model::OutputStats stats;
	fiji::obs::ObsStatsSource source;
	fiji::controller::StatsController controller{source, stats};
	explicit StatsParts(fiji::model::StatsNames names) : stats(std::move(names)) {}
};
static StatsParts *stats = nullptr;
static QPointer<fiji::view::StatsDock> stats_dock;
static QPointer<fiji::view::ReactionDock> reactions_dock;

static QString stats_mode_setting(const QString &mode)
{
	return mode.isEmpty() ? QStringLiteral("stats_state") : QStringLiteral("stats_state_") + mode;
}

// The Stats dock's columns are kept per dock mode in the profile settings.
static void stats_save_mode(QString mode)
{
	if (!stats_dock || !current_profile_config) {
		return;
	}
	if (mode.isEmpty() && modesTabBar) {
		const auto d = modesTabBar->tabData(modesTabBar->currentIndex());
		mode = (d.isValid() && !d.toString().isEmpty()) ? d.toString() : modesTabBar->tabText(modesTabBar->currentIndex());
	}
	obs_data_set_string(current_profile_config, stats_mode_setting(mode).toUtf8().constData(),
			    stats_dock->headerState().toBase64().constData());
}

static void stats_load_mode(const QString &mode)
{
	if (!stats_dock || !current_profile_config) {
		return;
	}
	const char *state = obs_data_get_string(current_profile_config, stats_mode_setting(mode).toUtf8().constData());
	if (state[0] == '\0') {
		state = obs_data_get_string(current_profile_config, stats_mode_setting(mode.toLower()).toUtf8().constData());
	}
	if (state[0] != '\0') {
		stats_dock->restoreHeaderState(QByteArray::fromBase64(state));
	}
}

// For the Stats dock's canvas colours (src/obs/obs-stats.cpp): the colour the user gave a canvas, or -1.
long long fiji_canvas_color(const char *canvas_name)
{
	if (!current_profile_config || !canvas_name) {
		return -1;
	}
	long long color = -1;
	OBSDataArrayAutoRelease canvases = obs_data_get_array(current_profile_config, "canvas");
	const size_t count = obs_data_array_count(canvases);
	for (size_t i = 0; i < count && color < 0; ++i) {
		OBSDataAutoRelease c = obs_data_array_item(canvases, i);
		if (c && strcmp(obs_data_get_string(c, "name"), canvas_name) == 0) {
			color = obs_data_get_int(c, "color") & 0xffffff;
		}
	}
	return color;
}
ScenesDock *scenes_dock = nullptr;
SourcesDock *sources_dock = nullptr;
// The Sources dock's port; the Scenes dock tells it which scene to follow.
QPointer<fiji::obs::ObsSceneItems> sources_scene_items;
// The Transitions dock's parts: OBS's own transitions and the catalogue (adapter), and the controller, which works on
// the canvas the Scenes dock shows. Made with the docks; the dock itself is OBS's to delete.
struct TransitionsParts {
	fiji::obs::FrontendTransitions frontend;
	fiji::controller::TransitionsController controller{frontend, frontend};
};
static TransitionsParts *transitions = nullptr;
static QPointer<fiji::view::TransitionsDock> transitions_dock;

// For the Scenes dock (src/view/scenes-dock.cpp): it switched canvas, or that canvas's transition changed.
void fiji_transitions_use_canvas(obs_canvas_t *canvas, CanvasDock *canvasDock)
{
	if (!transitions) {
		return;
	}
	if (canvasDock) {
		transitions->controller.use(canvasDock->GetTransitionSet(), canvasDock);
		return;
	}
	OBSCanvasAutoRelease main_canvas = obs_get_main_canvas();
	if (canvas && canvas == main_canvas.Get()) {
		transitions->controller.useMain();
	} else {
		transitions->controller.use(nullptr); // a canvas without a dock has no transitions of its own here
	}
}

void fiji_transitions_current_changed()
{
	if (transitions) {
		QMetaObject::invokeMethod(&transitions->controller, [] { transitions->controller.obsCurrentChanged(); },
					  Qt::QueuedConnection);
	}
}

static void transitions_obs_news(void (fiji::controller::TransitionsController::*news)())
{
	if (transitions) {
		QMetaObject::invokeMethod(&transitions->controller, [news] { (transitions->controller.*news)(); },
					  Qt::QueuedConnection);
	}
}
MultiviewDock *multiview_dock = nullptr;
obs_hotkey_id multiview_over_preview_hotkey = OBS_INVALID_HOTKEY_ID;


extern std::list<CanvasDock *> canvas_docks;
extern std::list<CanvasCloneDock *> canvas_clone_docks;


static bool finished_loading = false;

// The Capture dock's parts: the list (model), OBS's captures (adapter and port) and the menu's controller. Made with
// the docks; the dock itself is OBS's to delete.
struct CaptureParts {
	fiji::model::Captures model;
	fiji::obs::ObsCaptures obs{model};
	fiji::controller::CaptureController controller{obs};
};
static CaptureParts *captures = nullptr;

void transition_start(void *, calldata_t *)
{
	live_scenes_program_changed();
	for (const auto &it : canvas_docks) {
		QMetaObject::invokeMethod(it, "MainSceneChanged", Qt::QueuedConnection);
	}
}

void save_dock_state(QString mode)
{
	if (mode.isEmpty() || !current_profile_config) {
		return;
	}
	for (const auto &it : canvas_docks) {
		QMetaObject::invokeMethod(it, "SaveSettings", Q_ARG(bool, false), Q_ARG(QString, mode));
	}
	for (const auto &it : canvas_clone_docks) {
		QMetaObject::invokeMethod(it, "SaveSettings", Q_ARG(bool, false), Q_ARG(QString, mode));
	}
	if (component_dock) {
		QMetaObject::invokeMethod(component_dock, "SaveSettings", Q_ARG(bool, false), Q_ARG(QString, mode));
	}
	stats_save_mode(mode);
}

static bool scene_collection_changing = false;

void load_dock_state(QString mode)
{
	if (!current_profile_config) {
		return;
	}
	scene_collection_changing = false;
	QList<QDockWidget *> visible_canvas_docks;
	for (const auto &it : canvas_docks) {
		auto dw = qobject_cast<QDockWidget *>(it->parentWidget());
		if (dw && dw->isVisible()) {
			visible_canvas_docks.append(dw);
		}
		QMetaObject::invokeMethod(it, "LoadMode", Qt::QueuedConnection, Q_ARG(QString, mode));
	}
	for (const auto &it : canvas_clone_docks) {
		auto dw = qobject_cast<QDockWidget *>(it->parentWidget());
		if (dw && dw->isVisible()) {
			visible_canvas_docks.append(dw);
		}
		QMetaObject::invokeMethod(it, "LoadMode", Qt::QueuedConnection, Q_ARG(QString, mode));
	}
	if (component_dock) {
		QMetaObject::invokeMethod(component_dock, "LoadMode", Qt::QueuedConnection, Q_ARG(QString, mode));
	}
	if (stats_dock) {
		QMetaObject::invokeMethod(stats_dock, [mode] { stats_load_mode(mode); }, Qt::QueuedConnection);
	}
	if (scenes_dock && !visible_canvas_docks.isEmpty()) {
		QMetaObject::invokeMethod(scenes_dock, "UpdateCanvasFromDockList",
					  Q_ARG(QList<QDockWidget *>, visible_canvas_docks));
	}
}

void load_outputs()
{
	QMetaObject::invokeMethod(
		output_dock,
		[] {
			if (outputs) {
				outputs->controller.load();
			}
		},
		Qt::QueuedConnection);
}

void load_canvas(bool check_new_canvas)
{
	auto main_window = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	if (!main_window) {
		return;
	}
	auto canvas = obs_data_get_array(current_profile_config, "canvas");
	auto canvas_count = obs_data_array_count(canvas);
	for (size_t i = 0; i < canvas_count;) {
		obs_data_t *t = obs_data_array_item(canvas, i);
		if (!t) {
			i++;
			continue;
		}
		if (obs_data_get_bool(t, "delete")) {
			const char *canvas_name = obs_data_get_string(t, "name");
			obs_frontend_remove_dock(canvas_name);
			auto uuid = obs_data_get_string(t, "uuid");
			for (const auto &it : canvas_docks) {
				if (strcmp(obs_canvas_get_uuid(it->GetCanvas()), uuid) == 0) {
					obs_frontend_remove_dock(it->parentWidget()->objectName().toUtf8().constData());
					break;
				}
			}
			for (const auto &it : canvas_clone_docks) {
				if (strcmp(obs_canvas_get_uuid(it->GetCanvas()), uuid) == 0) {
					obs_frontend_remove_dock(it->parentWidget()->objectName().toUtf8().constData());
					break;
				}
			}
			obs_canvas_t *c = obs_get_canvas_by_uuid(uuid);
			if (c && obs_canvas_removed(c)) {
				obs_canvas_release(c);
				c = nullptr;
			}
			if (!c) {
				c = obs_get_canvas_by_name(canvas_name);
			}
			if (c && obs_canvas_removed(c)) {
				obs_canvas_release(c);
				c = nullptr;
			}
			if (c) {
				obs_frontend_remove_canvas(c);
				obs_canvas_remove(c);
				obs_canvas_release(c);
			}
			obs_data_array_erase(canvas, i);
			obs_data_release(t);
			canvas_count--;
		} else if (strcmp(obs_data_get_string(t, "type"), "clone") == 0) {
			auto uuid = obs_data_get_string(t, "uuid");
			auto name = obs_data_get_string(t, "name");
			for (const auto &it : canvas_docks) {
				if (strcmp(obs_canvas_get_uuid(it->GetCanvas()), uuid) == 0) {
					obs_frontend_remove_dock(it->parentWidget()->objectName().toUtf8().constData());
					check_new_canvas = false;
					break;
				}
			}
			CanvasCloneDock *ccd = nullptr;
			for (const auto &it : canvas_clone_docks) {
				auto cuuid = obs_canvas_get_uuid(it->GetCanvas());
				if (strcmp(cuuid, uuid) == 0) {
					if (obs_canvas_removed(it->GetCanvas()) ||
					    strcmp(it->parentWidget()->objectName().toUtf8().constData(), name) != 0) {
						// canvas name changed, remove old dock and create a new one
						obs_frontend_remove_dock(it->parentWidget()->objectName().toUtf8().constData());
						check_new_canvas = false;
					} else {
						ccd = it;
					}
					break;
				} else if (strcmp(it->parentWidget()->objectName().toUtf8().constData(), name) == 0) {
					if (obs_canvas_removed(it->GetCanvas())) {
						obs_frontend_remove_dock(name);
						check_new_canvas = false;
						break;
					}
					obs_data_set_string(t, "uuid", cuuid);
					ccd = it;
					break;
				}
			}
			if (ccd) {
				ccd->UpdateSettings(t);
			} else {
				ccd = fiji::app::makeCanvasCloneDock(t, main_window);
				std::string title = name;
				if (obs_frontend_add_dock_by_id(name, title.c_str(), ccd)) {
					canvas_clone_docks.push_back(ccd);
					if (!obs_data_get_bool(t, "has_loaded")) {
						ccd->parentWidget()->show();
						obs_data_set_bool(t, "has_loaded", true);
					}
				} else {
					delete ccd;
				}
			}
			i++;
		} else {
			auto uuid = obs_data_get_string(t, "uuid");
			auto name = obs_data_get_string(t, "name");
			for (const auto &it : canvas_clone_docks) {
				if (strcmp(obs_canvas_get_uuid(it->GetCanvas()), uuid) == 0) {
					obs_frontend_remove_dock(it->parentWidget()->objectName().toUtf8().constData());
					check_new_canvas = false;
					break;
				}
			}
			CanvasDock *cd = nullptr;
			for (const auto &it : canvas_docks) {
				auto cuuid = obs_canvas_get_uuid(it->GetCanvas());
				if (strcmp(cuuid, uuid) == 0) {
					if (obs_canvas_removed(it->GetCanvas()) ||
					    strcmp(it->parentWidget()->objectName().toUtf8().constData(), name) != 0) {
						// canvas name changed, remove old dock and create a new one
						obs_frontend_remove_dock(it->parentWidget()->objectName().toUtf8().constData());
						check_new_canvas = false;
					} else {
						cd = it;
					}
					break;
				} else if (strcmp(it->parentWidget()->objectName().toUtf8().constData(), name) == 0) {
					if (obs_canvas_removed(it->GetCanvas())) {
						obs_frontend_remove_dock(name);
						check_new_canvas = false;
						break;
					}
					obs_data_set_string(t, "uuid", cuuid);
					cd = it;
					break;
				}
			}

			if (cd) {
				cd->UpdateSettings(t);
			} else {
				cd = fiji::app::makeCanvasDock(t, main_window);
				std::string title = name;
				if (obs_frontend_add_dock_by_id(name, title.c_str(), cd)) {
					canvas_docks.push_back(cd);
					if (!obs_data_get_bool(t, "has_loaded")) {
						cd->parentWidget()->show();
						obs_data_set_bool(t, "has_loaded", true);
					}
				} else {
					delete cd;
				}
			}
			i++;
		}
	}
	obs_data_array_release(canvas);
	for (const auto &it : canvas_clone_docks) {
		it->UpdateSettings(nullptr);
	}
	MultiviewDock::RebuildAll();
}

void save_current_profile_config(bool save_docks)
{
	if (!current_profile_config) {
		return;
	}
	char *profile_path = obs_frontend_get_current_profile_path();
	if (!profile_path) {
		return;
	}

	struct dstr path;
	dstr_init_copy(&path, profile_path);
	bfree(profile_path);

	if (!dstr_is_empty(&path) && dstr_end(&path) != '/') {
		dstr_cat_ch(&path, '/');
	}
	dstr_cat(&path, CONFIG_FILE);

	if (save_docks) {
		save_dock_state(QStringLiteral(DOCK_MODE));
	}
	if (multiview_over_preview_hotkey != OBS_INVALID_HOTKEY_ID) {
		OBSDataArrayAutoRelease keys = obs_hotkey_save(multiview_over_preview_hotkey);
		obs_data_set_array(current_profile_config, "multiview_over_preview_hotkey", keys);
	}
	if (outputs) {
		outputs->controller.save();
	}

	if (!obs_data_save_json_safe(current_profile_config, path.array, "tmp", "bak")) {
		blog(LOG_WARNING, "[Fiji Suite] Failed to save configuration file");
	} else {
		blog(LOG_INFO, "[Fiji Suite] Saved configuration file");
	}

	dstr_free(&path);
}

void load_current_profile_config()
{
	obs_data_release(current_profile_config);
	current_profile_config = nullptr;

	char *profile_path = obs_frontend_get_current_profile_path();
	if (!profile_path) {
		return;
	}

	struct dstr path;
	dstr_init_copy(&path, profile_path);
	bfree(profile_path);

	if (!dstr_is_empty(&path) && dstr_end(&path) != '/') {
		dstr_cat_ch(&path, '/');
	}
	dstr_cat(&path, CONFIG_FILE);

	current_profile_config = obs_data_create_from_json_file_safe(path.array, "bak");
	dstr_free(&path);
	if (!current_profile_config) {
		current_profile_config = obs_data_create();
		obs_data_set_bool(current_profile_config, "main_stream_output_show", true);
		obs_data_set_bool(current_profile_config, "main_record_output_show", true);
		obs_data_set_bool(current_profile_config, "main_backtrack_output_show", true);
		obs_data_set_bool(current_profile_config, "main_virtual_cam_output_show", true);
		blog(LOG_WARNING, "[Fiji Suite] No configuration file loaded");
	} else {
		blog(LOG_INFO, "[Fiji Suite] Loaded configuration file");
	}

	bool first_create = false;
	auto canvas = obs_data_get_array(current_profile_config, "canvas");
	if (!canvas) {
		first_create = true;
		canvas = obs_data_array_create();
		const char *canvas_name = "Vertical";
		auto new_canvas = obs_data_create();
		obs_data_set_string(new_canvas, "name", canvas_name);
		obs_data_set_int(new_canvas, "color", 0x1F1A17);
		obs_data_array_push_back(canvas, new_canvas);
		obs_data_release(new_canvas);

		obs_data_set_array(current_profile_config, "canvas", canvas);

		auto outputs2 = obs_data_get_array(current_profile_config, "outputs");
		if (!outputs2) {
			outputs2 = obs_data_array_create();
			obs_data_set_array(current_profile_config, "outputs", outputs2);
		}
		if (obs_data_array_count(outputs2) < 1) {
			auto new_output = obs_data_create();
			obs_data_set_bool(new_output, "enabled", true);
			obs_data_set_string(new_output, "type", "stream");
			obs_data_set_string(new_output, "name", "Vertical Stream");
			obs_data_set_string(new_output, "canvas", canvas_name);
			obs_data_array_push_back(outputs2, new_output);
			obs_data_release(new_output);

			new_output = obs_data_create();
			obs_data_set_bool(new_output, "enabled", true);
			obs_data_set_string(new_output, "type", "backtrack");

			config_t *config = obs_frontend_get_profile_config();
			const char *mode = config_get_string(config, "Output", "Mode");
			const char *path = nullptr;
			if (mode && strcmp(mode, "Advanced") == 0) {
				path = config_get_string(config, "AdvOut", "RecFilePath");
			}
			if (!path || path[0] == '\0') {
				path = config_get_string(config, "SimpleOutput", "FilePath");
			}
			if (path) {
				obs_data_set_string(new_output, "path", path);
			}
			obs_data_set_string(new_output, "filename", "%CCYY-%MM-%DD %hh-%mm-%ss Vertical Backtrack");
			obs_data_set_string(new_output, "format", "hybrid_mp4");
			obs_data_set_string(new_output, "name", "Vertical Backtrack");
			obs_data_set_string(new_output, "canvas", canvas_name);
			obs_data_set_int(new_output, "max_time_sec", 10);
			obs_data_array_push_back(outputs2, new_output);
			obs_data_release(new_output);

			new_output = obs_data_create();
			obs_data_set_bool(new_output, "enabled", true);
			obs_data_set_string(new_output, "type", "virtual_cam");
			obs_data_set_string(new_output, "name", "Vertical Virtual Camera");
			obs_data_set_string(new_output, "canvas", canvas_name);
			obs_data_array_push_back(outputs2, new_output);
			obs_data_release(new_output);
		}
		obs_data_array_release(outputs2);
	} else {
		obs_data_array_release(canvas);
	}
	load_canvas(first_create);

	load_outputs();

	OBSDataArrayAutoRelease overPreviewKeys = obs_data_get_array(current_profile_config, "multiview_over_preview_hotkey");
	obs_hotkey_load(multiview_over_preview_hotkey, overPreviewKeys);

	QMetaObject::invokeMethod(
		modesTabBar, [] { load_dock_state(QStringLiteral(DOCK_MODE)); }, Qt::QueuedConnection);
}

static bool all_string_settings_the_same(obs_data_t *settings_a, obs_data_t *settings_b)
{
	size_t string_count = 0;
	obs_data_item_t *i = obs_data_first(settings_a);
	while (i) {
		const enum obs_data_type t = obs_data_item_gettype(i);
		if (t == OBS_DATA_STRING) {
			string_count++;
			const char *name = obs_data_item_get_name(i);
			const char *value_a = obs_data_item_get_string(i);
			const char *value_b = obs_data_get_string(settings_b, name);
			if (strcmp(value_a, value_b) != 0) {
				return false;
			}
		}
		obs_data_item_next(&i);
	}
	return string_count > 0;
}

static void log_same_sources()
{
	std::list<obs_source_t *> sources;
	obs_enum_sources(
		[](void *data, obs_source_t *source) {
			auto sources = static_cast<std::list<obs_source_t *> *>(data);
			auto id_a = obs_source_get_id(source);
			auto settings_a = obs_source_get_settings(source);
			bool do_not_duplicate = obs_source_get_output_flags(source) & OBS_SOURCE_DO_NOT_DUPLICATE;
			if (settings_a) {
				const char *json_a = obs_data_get_json(settings_a);
				for (auto &it : (*sources)) {
					auto id_b = obs_source_get_id(it);
					if (strcmp(id_a, id_b) == 0) {
						auto settings_b = obs_source_get_settings(it);
						if (settings_b) {
							const char *json_b = obs_data_get_json(settings_b);
							if (strcmp(json_a, json_b) == 0) {
								blog(LOG_WARNING,
								     "[Fiji Suite] Duplicate source found: '%s', '%s'",
								     obs_source_get_name(source), obs_source_get_name(it));
							} else if (do_not_duplicate &&
								   all_string_settings_the_same(settings_a, settings_b)) {
								blog(LOG_WARNING,
								     "[Fiji Suite] Similar source found: '%s', '%s'",
								     obs_source_get_name(source), obs_source_get_name(it));
							}
							obs_data_release(settings_b);
						}
					}
				}
				obs_data_release(settings_a);
			}
			sources->push_back(obs_source_get_ref(source));
			return true;
		},
		&sources);
	for (auto &it : sources) {
		obs_source_release(it);
	}
}

// The MVC + State side of the plugin (CLAUDE.md), built when the module loads: the dispatcher that runs every command
// on this (the UI) thread and its handlers (OBS, decks), the decks with their key states, store, steps and hotkeys,
// the link state machine and the optional bot link. The legacy code reaches it through fiji_command and the
// plugin's events.
namespace {
void emit_text_event(const char *event, const QString &text)
{
	if (!fiji_events_wanted()) {
		return;
	}
	OBSDataAutoRelease data = obs_data_create();
	obs_data_set_string(data, "text", text.toUtf8().constData());
	fiji_emit_event(event, data);
}

struct Core {
	fiji::state::LinkStateMachine link;
	fiji::controller::CommandDispatcher dispatcher;
	fiji::obs::RequestObsApi obs;
	fiji::controller::ObsCommandHandler handler{obs};
	fiji::state::OutputStates outputs;
	fiji::controller::OutputController outputController{obs, outputs};
	fiji::obs::ObsDataStore store{fiji::obs::ObsDataStore::configFolder()};
	fiji::model::DeckModel deckModel{store};
	fiji::state::DeckKeys keys;
	fiji::state::DeckToggles toggles;
	fiji::obs::ObsDeckSteps steps;
	fiji::obs::ObsDeckHotkeys hotkeys;
	fiji::controller::DeckController decks{deckModel, keys, toggles, steps, hotkeys};
	fiji::model::ReactionProfiles reactionProfiles{store};
	fiji::controller::ReactionController reactions{reactionProfiles};
	fiji::bridge::BotLink bot{dispatcher, link, QStringLiteral(PROJECT_VERSION),
				  [](const QString &line) { blog(LOG_INFO, "[Fiji Suite] %s", line.toUtf8().constData()); }};
	fiji::obs::GitHubReleases releases{QStringLiteral("fiji-suite/" PROJECT_VERSION)};
	fiji::obs::FrontendUpdateSettings updateSettings;
	fiji::obs::ObsUpdateInstaller installer{QStringLiteral("fiji-suite/" PROJECT_VERSION)};
	fiji::controller::UpdateChecker updates{releases, updateSettings, installer, QStringLiteral(PROJECT_VERSION)};
	QString mainScene; // for scene.program's "previous"

	Core()
	{
		dispatcher.registerHandler(&handler);
		dispatcher.registerHandler(&decks);
		dispatcher.registerHandler(&outputController);
		dispatcher.registerHandler(&reactions);
		reactionProfiles.load();
		fiji::app::setReactionProfiles(reactionProfiles.profiles());
		QObject::connect(&reactionProfiles, &fiji::model::ReactionProfiles::profilesChanged, [this] {
			fiji::app::setReactionProfiles(reactionProfiles.profiles());
			fiji::app::refreshReactiveImages();
		});
		QObject::connect(&reactions, &fiji::controller::ReactionController::previewChanged,
				 [](const QString &id, int state) { fiji::app::setReactionPreview(id, state); });
		fiji::bridge::BotLink::setInstance(&bot);
		QObject::connect(&outputs, &fiji::state::OutputStates::stateChanged,
				 [this](const QString &output, fiji::state::OutputStateId state, const QString &error) {
					 bot.acl().publishOutputState(output, fiji::state::outputStateName(state), error);
				 });
		hotkeys.onKey = [this](const QString &button, bool pressed) {
			dispatcher.post({pressed ? QStringLiteral("deck.press") : QStringLiteral("deck.release"),
					 {{"button", button}},
					 fiji::controller::CommandSource::Hotkey,
					 {}});
		};
		QObject::connect(&decks, &fiji::controller::DeckController::decksChanged,
				 [] { fiji_emit_event("decks_changed", nullptr); });
		// button_state: {button, running, on?}; "on" only for a toggle key (bridge contract 1.4)
		const auto keyEvent = [this](const QString &button, bool running) {
			if (!fiji_events_wanted()) {
				return;
			}
			OBSDataAutoRelease data = obs_data_create();
			obs_data_set_string(data, "button", button.toUtf8().constData());
			obs_data_set_bool(data, "running", running);
			if (decks.isToggle(button)) {
				obs_data_set_bool(data, "on", decks.isOn(button));
			}
			fiji_emit_event("button_state", data);
		};
		QObject::connect(&decks, &fiji::controller::DeckController::keyChanged, keyEvent);
		QObject::connect(&decks, &fiji::controller::DeckController::toggleChanged,
				 [this, keyEvent](const QString &button, bool) { keyEvent(button, decks.isRunning(button)); });
		QObject::connect(&decks, &fiji::controller::DeckController::say,
				 [](const QString &text) { emit_text_event("say", text); });
		QObject::connect(&decks, &fiji::controller::DeckController::notice, [](const QString &text) {
			blog(LOG_INFO, "[Fiji Suite] Deck: %s", text.toUtf8().constData());
			emit_text_event("deck_notification", text);
		});
		installer.cleanUp(); // what an earlier update left behind (the replaced DLL)
		QObject::connect(&updates, &fiji::controller::UpdateChecker::offerUpdate,
				 [this](const QString &latest, const QString &current, bool canInstall) {
			const auto text = [](const char *key) { return QString::fromUtf8(obs_module_text(key)); };
			blog(LOG_INFO, "[Fiji Suite] Version %s is available (this is %s)", latest.toUtf8().constData(),
			     current.toUtf8().constData());
			fiji::view::UpdateOfferTexts texts{text("UpdateTitle"), text("UpdateText").arg(latest, current),
							   text(canInstall ? "UpdateInfoInstall" : "UpdateInfo"), text("UpdateDownload"),
							   text("UpdateSkip"), text("UpdateLater"), text("UpdateInstall"),
							   text("UpdateDownloading"), text("UpdateInstalled"), text("UpdateRestartNow"),
							   text("UpdateFlatpakReady"), text("UpdateCopy"), text("UpdateClose"), {}};
			texts.failed = [text](const QString &reason) {
				const char *key = reason == "checksum"     ? "UpdateFailedChecksum"
						  : reason == "permission" ? "UpdateFailedPermission"
						  : reason == "download"   ? "UpdateFailedDownload"
									   : "UpdateFailed";
				return text(key);
			};
			auto offer = fiji::view::showUpdateOffer(
				static_cast<QWidget *>(obs_frontend_get_main_window()), texts,
				QStringLiteral("https://github.com/ElDarki/Fiji-Suite/releases/latest"), canInstall,
				{[this, latest] { updates.skip(latest); }, [this] { updates.install(); }, [this] { updates.restartObs(); }});
			QObject::connect(&updates, &fiji::controller::UpdateChecker::installProgress, offer,
					 &fiji::view::UpdateOffer::setProgress);
			QObject::connect(&updates, &fiji::controller::UpdateChecker::installed, offer,
					 &fiji::view::UpdateOffer::showInstalled);
			QObject::connect(&updates, &fiji::controller::UpdateChecker::downloaded, offer,
					 &fiji::view::UpdateOffer::showDownloaded);
			QObject::connect(&updates, &fiji::controller::UpdateChecker::installFailed, offer, [offer](const QString &reason) {
				blog(LOG_WARNING, "[Fiji Suite] Installing the update failed: %s", reason.toUtf8().constData());
				offer->showFailed(reason);
			});
		});
		decks.start();
	}
	~Core()
	{
		updates.stop();
		fiji::bridge::BotLink::setInstance(nullptr);
		decks.shutdown();
	}
};
Core *core = nullptr;
bool themes_added = false; // this start copied themes OBS has not listed yet: it lists them after a restart

void start_core()
{
	if (core) {
		return;
	}
	core = new Core;
}

void stop_core()
{
	if (core) {
		core->bot.shutdown();
		delete core;
		core = nullptr;
	}
}

// OBS's own main canvas has no Fiji Suite dock to report it, so its changes are told to the bridge from here.
void main_canvas_event(enum obs_frontend_event event)
{
	if (!core || !core->bot.acl().linked()) {
		return;
	}
	if (event == OBS_FRONTEND_EVENT_SCENE_CHANGED) {
		OBSSourceAutoRelease scene = obs_frontend_get_current_scene();
		const auto name = scene ? QString::fromUtf8(obs_source_get_name(scene)) : QString();
		if (name != core->mainScene) {
			core->bot.acl().onPluginEvent(QStringLiteral("main_scene_changed"),
						      {{"scene", name}, {"previous", core->mainScene}});
			core->mainScene = name;
		}
	} else if (event == OBS_FRONTEND_EVENT_SCENE_LIST_CHANGED || event == OBS_FRONTEND_EVENT_TRANSITION_LIST_CHANGED) {
		core->bot.acl().onPluginEvent(QStringLiteral("scene_list_changed"), {});
	}
}
} // namespace

fiji::controller::CommandResult fiji_command(const fiji::controller::Command &command)
{
	if (!core) {
		fiji::controller::CommandResult r;
		r.ok = false;
		r.code = QStringLiteral("NOT_FOUND");
		r.message = QStringLiteral("Decks are not available");
		return r;
	}
	return core->dispatcher.call(command);
}

void fiji_core_event(const char *event, obs_data_t *data)
{
	if (!core || !data) {
		return;
	}
	core->outputs.onPluginEvent(QString::fromUtf8(event), QString::fromUtf8(obs_data_get_string(data, "output")),
				    QString::fromUtf8(obs_data_get_string(data, "last_error")));
}

fiji::state::LinkStateMachine *fiji_link_state()
{
	return core ? &core->link : nullptr;
}

void fiji_set_bot_address(const QString &address)
{
	if (core) {
		core->bot.setAddress(address);
	}
}

static void frontend_event(enum obs_frontend_event event, void *private_data)
{
	UNUSED_PARAMETER(private_data);
	if (event == OBS_FRONTEND_EVENT_SCENE_LIST_CHANGED || event == OBS_FRONTEND_EVENT_TRANSITION_LIST_CHANGED) {
		main_canvas_event(event);
	}
	if (event == OBS_FRONTEND_EVENT_FINISHED_LOADING) {
		finished_loading = true;
		if (themes_added) {
			themes_added = false;
			fiji::view::showRestartNotice(static_cast<QWidget *>(obs_frontend_get_main_window()),
						      QString::fromUtf8(obs_module_text("ThemesAddedTitle")),
						      QString::fromUtf8(obs_module_text("ThemesAddedText")));
		}
		log_same_sources();
		struct obs_frontend_source_list transitions = {};
		obs_frontend_get_transitions(&transitions);
		for (size_t i = 0; i < transitions.sources.num; i++) {
			auto sh = obs_source_get_signal_handler(transitions.sources.array[i]);
			signal_handler_connect(sh, "transition_start", transition_start, nullptr);
		}
		obs_frontend_source_list_free(&transitions);

		load_current_profile_config();
		auto scene = obs_frontend_get_current_scene();
		if (scene) {
			properties_follow_scene(OBSSource(scene));
			obs_source_release(scene);
		}
		if (scenes_dock) {
			QMetaObject::invokeMethod(scenes_dock, "FinishedLoading", Qt::QueuedConnection);
		}
		fiji::app::DeckServerHost::start();
		// The bot link runs whenever a bot address is set, independent of the remote control switch.
		// It starts here, not earlier: the bot may ask for OBS state as soon as it is connected.
		start_core();
		{
			OBSSourceAutoRelease scene = obs_frontend_get_current_scene();
			core->mainScene = scene ? QString::fromUtf8(obs_source_get_name(scene)) : QString();
		}
		if (auto user_config = obs_frontend_get_user_config()) {
			const char *address = config_get_string(user_config, "FijiSuite", "BotAddress");
			fiji_set_bot_address(QString::fromUtf8(address ? address : ""));
		}
		core->updates.start(); // asks GitHub once per start, in the background, when the user allows it
	} else if (event == OBS_FRONTEND_EVENT_PROFILE_CHANGED) {
		load_current_profile_config();
	} else if (event == OBS_FRONTEND_EVENT_PROFILE_CHANGING) {
		save_current_profile_config(true);
	} else if (event == OBS_FRONTEND_EVENT_EXIT || event == OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN) {
		if (reactions_dock) {
			reactions_dock->exiting(); // before the core goes: the dock reads its profiles and dispatcher
		}
		stop_core(); // the bot link, and the decks: every key and sound stops, the hotkeys go
		fiji::app::DeckServerHost::stop();
		MultiviewDock::CloseWindows();
		MultiviewDock::ClearAll();
		if (current_profile_config) {
			obs_data_release(current_profile_config);
			current_profile_config = nullptr;
		}
		if (output_dock) {
			output_dock->exiting();
		}
		if (properties) {
			properties->selection.exiting();
		}
	} else if (event == OBS_FRONTEND_EVENT_VIRTUALCAM_STARTED) {
		if (outputs) {
			outputs->controller.mainStatusChanged(fiji::controller::OutputsController::VirtualCam, true);
		}
	} else if (event == OBS_FRONTEND_EVENT_VIRTUALCAM_STOPPED) {
		if (outputs) {
			outputs->controller.mainStatusChanged(fiji::controller::OutputsController::VirtualCam, false);
		}
	} else if (event == OBS_FRONTEND_EVENT_STREAMING_STARTING || event == OBS_FRONTEND_EVENT_STREAMING_STARTED) {
		if (outputs) {
			outputs->controller.mainStatusChanged(fiji::controller::OutputsController::Stream, true);
		}
	} else if (event == OBS_FRONTEND_EVENT_STREAMING_STOPPING || event == OBS_FRONTEND_EVENT_STREAMING_STOPPED) {
		if (outputs) {
			outputs->controller.mainStatusChanged(fiji::controller::OutputsController::Stream, false);
		}
	} else if (event == OBS_FRONTEND_EVENT_RECORDING_STARTING || event == OBS_FRONTEND_EVENT_RECORDING_STARTED) {
		if (outputs) {
			outputs->controller.mainStatusChanged(fiji::controller::OutputsController::Record, true);
		}
	} else if (event == OBS_FRONTEND_EVENT_RECORDING_STOPPING || event == OBS_FRONTEND_EVENT_RECORDING_STOPPED) {
		if (outputs) {
			outputs->controller.mainStatusChanged(fiji::controller::OutputsController::Record, false);
		}
	} else if (event == OBS_FRONTEND_EVENT_REPLAY_BUFFER_STARTING || event == OBS_FRONTEND_EVENT_REPLAY_BUFFER_STARTED) {
		if (outputs) {
			outputs->controller.mainStatusChanged(fiji::controller::OutputsController::Backtrack, true);
		}
	} else if (event == OBS_FRONTEND_EVENT_REPLAY_BUFFER_STOPPING || event == OBS_FRONTEND_EVENT_REPLAY_BUFFER_STOPPED) {
		if (outputs) {
			outputs->controller.mainStatusChanged(fiji::controller::OutputsController::Backtrack, false);
		}
	} else if (event == OBS_FRONTEND_EVENT_SCENE_CHANGED || event == OBS_FRONTEND_EVENT_PREVIEW_SCENE_CHANGED) {
		main_canvas_event(event);
		live_scenes_program_changed();
		if (scenes_dock) {
			QMetaObject::invokeMethod(scenes_dock, "MainSceneChanged", Qt::QueuedConnection);
		}
		for (const auto &it : canvas_docks) {
			QMetaObject::invokeMethod(it, "MainSceneChanged", Qt::QueuedConnection);
		}
	} else if (event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED) {
		if (finished_loading) {
			log_same_sources();
			struct obs_frontend_source_list transitions = {};
			obs_frontend_get_transitions(&transitions);
			for (size_t i = 0; i < transitions.sources.num; i++) {
				auto sh = obs_source_get_signal_handler(transitions.sources.array[i]);
				signal_handler_connect(sh, "transition_start", transition_start, nullptr);
			}
			obs_frontend_source_list_free(&transitions);
			load_current_profile_config();

			auto scene = obs_frontend_get_current_scene();
			if (scene) {
				properties_follow_scene(OBSSource(scene));
				obs_source_release(scene);
			}
		}
	} else if (event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING) {
		scene_collection_changing = true;
	} else if (event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP) {
		MultiviewDock::ClearAll();
		for (auto i = canvas_clone_docks.size(); i > 0; i--) {
			auto it = canvas_clone_docks.begin();
			std::advance(it, i - 1);
			auto dock = (*it)->parentWidget();
			if (dock) {
				obs_frontend_remove_dock(dock->objectName().toUtf8().constData());
			}
		}

		for (auto i = canvas_docks.size(); i > 0; i--) {
			auto it = canvas_docks.begin();
			std::advance(it, i - 1);
			auto dock = (*it)->parentWidget();
			if (dock) {
				obs_frontend_remove_dock(dock->objectName().toUtf8().constData());
			}
		}
	} else if (event == OBS_FRONTEND_EVENT_TRANSITION_DURATION_CHANGED) {
		transitions_obs_news(&fiji::controller::TransitionsController::obsDurationChanged);
	} else if (event == OBS_FRONTEND_EVENT_TRANSITION_CHANGED) {
		transitions_obs_news(&fiji::controller::TransitionsController::obsCurrentChanged);
	} else if (event == OBS_FRONTEND_EVENT_TRANSITION_LIST_CHANGED) {
		transitions_obs_news(&fiji::controller::TransitionsController::obsListChanged);
	}
}

bool obs_data_array_equal(obs_data_array_t *a, obs_data_array_t *b)
{
	size_t a_count = obs_data_array_count(a);
	size_t b_count = obs_data_array_count(b);
	if (a_count != b_count) {
		return false;
	}
	for (size_t i = 0; i < a_count; i++) {
		obs_data_t *a_item = obs_data_array_item(a, i);
		obs_data_t *b_item = obs_data_array_item(b, i);
		const char *a_json = obs_data_get_json(a_item);
		const char *b_json = obs_data_get_json(b_item);
		bool equal = (strcmp(a_json, b_json) == 0);
		obs_data_release(a_item);
		obs_data_release(b_item);
		if (!equal) {
			return false;
		}
	}
	return true;
}

void open_config_dialog(int tab, const char *create_type)
{
	if (!configDialog) {
		configDialog = new OBSBasicSettings(*settings_controller, (QMainWindow *)obs_frontend_get_main_window());
		QObject::connect(configDialog, &OBSBasicSettings::accepted, [] {

		});
	}
	auto settings = obs_data_create();
	if (current_profile_config) {
		const char *geom = obs_data_get_string(current_profile_config, "config_geometry");
		if (geom && strlen(geom)) {
			QByteArray ba = QByteArray::fromBase64(QByteArray(geom));
			configDialog->restoreGeometry(ba);
		}
		obs_data_apply(settings, current_profile_config);
	}

	// the dialog edits a copy as model::Data; it comes back as obs_data when accepted
	fiji::model::Data edited = fiji::obs::toModel(settings);
	configDialog->LoadSettings(edited);
	if (tab > 0) {
		configDialog->ShowTab(tab);
	}
	configDialog->show();
	configDialog->SetCreateType(create_type);

	if (configDialog->exec() == QDialog::Accepted) {
		obs_data_release(settings);
		settings = fiji::obs::toObs(edited);
		bool canvas_changed = false;
		bool outputs_changed = false;
		bool check_new_canvas = false;
		if (current_profile_config) {
			auto show = obs_data_get_bool(settings, "main_stream_output_show");
			if (show != obs_data_get_bool(current_profile_config, "main_stream_output_show")) {
				obs_data_set_bool(current_profile_config, "main_stream_output_show", show);
				outputs_changed = true;
			}
			show = obs_data_get_bool(settings, "main_record_output_show");
			if (show != obs_data_get_bool(current_profile_config, "main_record_output_show")) {
				obs_data_set_bool(current_profile_config, "main_record_output_show", show);
				outputs_changed = true;
			}
			show = obs_data_get_bool(settings, "main_backtrack_output_show");
			if (show != obs_data_get_bool(current_profile_config, "main_backtrack_output_show")) {
				obs_data_set_bool(current_profile_config, "main_backtrack_output_show", show);
				outputs_changed = true;
			}
			show = obs_data_get_bool(settings, "main_virtual_cam_output_show");
			if (show != obs_data_get_bool(current_profile_config, "main_virtual_cam_output_show")) {
				obs_data_set_bool(current_profile_config, "main_virtual_cam_output_show", show);
				outputs_changed = true;
			}
			obs_data_array_t *a = obs_data_get_array(current_profile_config, "canvas");
			obs_data_array_t *b = obs_data_get_array(settings, "canvas");
			if (!obs_data_array_equal(a, b)) {
				canvas_changed = true;
				obs_data_set_array(current_profile_config, "canvas", b);
			}
			obs_data_array_release(a);
			obs_data_array_release(b);
			a = obs_data_get_array(current_profile_config, "outputs");
			b = obs_data_get_array(settings, "outputs");
			if (!obs_data_array_equal(a, b)) {
				outputs_changed = true;
				check_new_canvas = true;
				obs_data_set_array(current_profile_config, "outputs", b);
			}
			obs_data_array_release(a);
			obs_data_array_release(b);
			obs_data_release(settings);
		} else {
			canvas_changed = true;
			outputs_changed = true;
			current_profile_config = settings;
		}
		obs_data_set_string(current_profile_config, "config_geometry", configDialog->saveGeometry().toBase64().constData());
		configDialog->SaveHotkeys();

		save_current_profile_config(true);
		if (canvas_changed) {
			load_canvas(check_new_canvas);
			if (fiji_events_wanted()) {
				fiji_emit_event("canvas_changed", nullptr);
			}
		}

		if (outputs_changed) {
			load_outputs();
			if (fiji_events_wanted()) {
				fiji_emit_event("outputs_changed", nullptr);
			}
		}
	} else {
		obs_data_release(settings);
	}
}
extern "C" const struct obs_source_info component_info;

bool obs_module_load(void)
{
	settings_controller = new fiji::controller::SettingsController;
	settings_controller->pluginVersion = QStringLiteral(PROJECT_VERSION);
	settings_controller->link = [] { return fiji_link_state(); };
	settings_controller->setBotAddress = [](const QString &address) { fiji_set_bot_address(address); };
	settings_controller->deckAddress = [](bool network) {
		auto server = fiji::app::DeckServerHost::get();
		return server ? (network ? server->networkAddress() : server->localAddress()) : QString();
	};
	settings_controller->restartDeckServer = [] { fiji::app::DeckServerHost::start(); };
	settings_controller->resetDeckToken = [] { fiji::app::DeckServerHost::resetToken(); };
	hotkey_port = new fiji::obs::ObsHotkeys;
	fiji::view::setHotkeyPort(hotkey_port);
	fiji::view::setTextSources([](const char *key) { return QString::fromUtf8(obs_module_text(key)); },
				   [](const char *key) { return QString::fromUtf8(obs_frontend_get_locale_string(key)); });
	fiji::view::setIconSource([](fiji::view::ObsIcon kind, const QString &type) {
		switch (kind) {
		case fiji::view::ObsIcon::Scene:
			return fiji::obs::sceneIcon();
		case fiji::view::ObsIcon::Group:
			return fiji::obs::groupIcon();
		case fiji::view::ObsIcon::Image:
			return fiji::obs::imageIcon();
		case fiji::view::ObsIcon::Default:
			return fiji::obs::defaultIcon();
		case fiji::view::ObsIcon::SourceType:
			break;
		}
		return fiji::obs::sourceTypeIcon(type);
	});
	blog(LOG_INFO, "[Fiji Suite] loaded version %s", PROJECT_VERSION);

	obs_register_source(&component_info);

	// Her fonts, and the Fiji Sun / Fiji Moon themes copied where OBS looks for them.
	themes_added = fiji::obs::installLook();

	obs_frontend_add_event_callback(frontend_event, nullptr);

	const auto main_window = static_cast<QMainWindow *>(obs_frontend_get_main_window());

	// Upstream keeps one window layout per "dock mode" and reads the current mode from this
	// tab bar. This fork has a single mode and never shows the bar: it leaves the OBS window
	// layout alone. The bar only exists so the canvas docks, the stats dock and the websocket
	// requests, which all ask it for the current mode, keep working unmodified.
	modesTabBar = new QTabBar();
	CanvasDock::SetModeSource([] {
		if (!modesTabBar || modesTabBar->currentIndex() < 0) {
			return QString();
		}
		const auto d = modesTabBar->tabData(modesTabBar->currentIndex());
		return (d.isValid() && !d.toString().isEmpty()) ? d.toString() : modesTabBar->tabText(modesTabBar->currentIndex());
	});
	modesTabBar->addTab(QStringLiteral(DOCK_MODE));

	obs_frontend_add_tools_menu_item(
		obs_module_text("FijiSuiteSettings"), [](void *) { open_config_dialog(0, nullptr); }, nullptr);
	obs_frontend_add_tools_menu_item(
		obs_module_text("AddCanvas"), [](void *) { open_config_dialog(1, nullptr); }, nullptr);
	obs_frontend_add_tools_menu_item(
		obs_module_text("FijiSuiteMultiview"),
		[](void *) {
			if (multiview_dock && multiview_dock->parentWidget()) {
				multiview_dock->parentWidget()->show();
				multiview_dock->parentWidget()->raise();
			}
		},
		nullptr);
	obs_frontend_add_tools_menu_item(
		obs_module_text("OpenDecks"),
		[](void *) {
			if (auto server = fiji::app::DeckServerHost::get()) {
				QDesktopServices::openUrl(QUrl(server->localAddress()));
			}
		},
		nullptr);
	obs_frontend_add_tools_menu_item(
		obs_module_text("MultiviewOverPreview"), [](void *) { MultiviewDock::ToggleOverMainPreview(); }, nullptr);
	multiview_over_preview_hotkey = obs_hotkey_register_frontend(
		"FijiSuiteMultiviewOverPreview", obs_module_text("MultiviewOverPreview"),
		[](void *, obs_hotkey_id, obs_hotkey_t *, bool pressed) {
			auto window = static_cast<QMainWindow *>(obs_frontend_get_main_window());
			if (pressed && window) {
				QMetaObject::invokeMethod(window, [] { MultiviewDock::ToggleOverMainPreview(); }, Qt::QueuedConnection);
			}
		},
		nullptr);

	// Remote control is on unless switched off in the settings dialog; see obs_module_post_load.
	if (auto user_config = obs_frontend_get_user_config()) {
		config_set_default_bool(user_config, "FijiSuite", "RemoteControl", true);
		config_set_default_bool(user_config, "FijiSuite", "CheckForUpdates", true);
	}

	outputs = new OutputsParts;
	output_dock = new fiji::view::OutputDock(outputs->controller, main_window);
	output_dock->openSettings = [](int tab, const char *type) { open_config_dialog(tab, type); };
	output_dock->saveProfile = [] { save_current_profile_config(false); };
	obs_frontend_add_dock_by_id("FijiSuiteOutput", obs_module_text("FijiSuiteOutput"), output_dock);
	transform = new TransformParts;
	transform->item.openProperties = [](obs_source_t *source) { fiji_properties_open(OBSSource(source)); };
	properties = new PropertiesParts;
	properties->session.fallback = [] { return properties->selection.current(); };
	properties->selection.sourceShown = [](obs_source_t *source) { properties->session.show(source); };
	properties->selection.filtersShown = [](obs_source_t *source) { fiji_filters_show(OBSSource(source)); };
	properties->selection.filtersDeselected = [](obs_source_t *source) { fiji_filters_deselect(OBSSource(source)); };
	properties->selection.itemSelected = [](obs_sceneitem_t *item) { transform->item.setItem(item); };
	properties->selection.itemDeselected = [](obs_sceneitem_t *item) { transform->item.unsetItem(item); };
	properties->selection.itemTransformed = [](obs_sceneitem_t *item) { transform->item.itemTransformed(item); };
	properties->selection.itemLocked = [](obs_sceneitem_t *item) { transform->item.itemLocked(item); };
	properties_dock = new fiji::view::PropertiesDock(properties->controller, main_window);
	obs_frontend_add_dock_by_id("FijiSuiteProperties", obs_module_text("FijiSuiteProperties"), properties_dock);
	filters = new FiltersParts;
	{
		auto locale = [](const char *key) { return QString::fromUtf8(obs_frontend_get_locale_string(key)); };
		fiji::view::FiltersTexts texts{locale("Add"),
					       locale("RemoveFilter"),
					       locale("SourceProperties"),
					       locale("MoveFilterUp"),
					       locale("MoveFilterDown"),
					       locale("Duplicate"),
					       locale("Rename"),
					       locale("Basic.MainMenu.Edit.Order"),
					       locale("Basic.MainMenu.Edit.Order.MoveToTop"),
					       locale("Basic.MainMenu.Edit.Order.MoveToBottom"),
					       QString::fromUtf8(obs_module_text("NoSourceSelected")),
					       QString::fromUtf8(obs_module_text("FilterName"))};
		auto askName = [](QWidget *parent, const QString &title, QString &name) {
			std::string answer = name.toStdString();
			if (!NameDialog::AskForName(parent, title, answer)) {
				return false;
			}
			name = QString::fromStdString(answer);
			return true;
		};
		filters_dock = new fiji::view::FiltersDock(filters->model, filters->controller, texts, askName, main_window);
	}
	obs_frontend_add_dock_by_id("FijiSuiteFilters", obs_module_text("FijiSuiteFilters"), filters_dock);
	transform_dock = new fiji::view::TransformDock(transform->controller, main_window);
	obs_frontend_add_dock_by_id("FijiSuiteTransform", obs_module_text("FijiSuiteTransform"), transform_dock);
	live_scenes = new LiveScenesParts;
	live_scenes->sync = std::make_unique<fiji::obs::ObsLiveScenesSync>(live_scenes->model);
	live_scenes_dock = new fiji::view::LiveScenesDock(
		live_scenes->model, live_scenes->controller,
		{QString::fromUtf8(obs_frontend_get_locale_string("Add")),
		 QString::fromUtf8(obs_frontend_get_locale_string("RemoveScene")),
		 QString::fromUtf8(obs_frontend_get_locale_string("MoveSceneUp")),
		 QString::fromUtf8(obs_frontend_get_locale_string("MoveSceneDown"))},
		main_window);
	obs_frontend_add_dock_by_id("FijiSuiteLiveScenes", obs_module_text("FijiSuiteLiveScenes"), live_scenes_dock);
	captures = new CaptureParts;
	auto capture_dock = new fiji::view::CaptureDock(captures->model, captures->controller,
							QString::fromUtf8(obs_module_text("Config")), main_window);
	obs_frontend_add_dock_by_id("FijiSuiteCapture", obs_module_text("FijiSuiteCapture"), capture_dock);
	stats = new StatsParts({QString::fromUtf8(obs_module_text("BuiltinRecord")),
				QString::fromUtf8(obs_module_text("BuiltinStream")),
				QString::fromUtf8(obs_module_text("BuiltinVirtualCamera"))});
	stats_dock = new fiji::view::StatsDock(stats->stats, stats->controller,
					       [](const char *key) { return QString::fromUtf8(obs_module_text(key)); },
					       main_window);
	obs_frontend_add_dock_by_id("FijiSuiteStats", obs_module_text("FijiSuiteStats"), stats_dock);
	auto followed_scenes = new fiji::obs::FollowedScenes;
	followed_scenes->setCurrentFollower([](obs_source_t *scene) {
		if (sources_scene_items) {
			sources_scene_items->followScene(scene);
		}
	});
	scenes_dock = new ScenesDock(followed_scenes, main_window);
	QObject::connect(scenes_dock, &ScenesDock::canvasFollowed, [](const QString &uuid, CanvasDock *dock) {
		OBSCanvasAutoRelease canvas = obs_get_canvas_by_uuid(uuid.toUtf8().constData());
		fiji_transitions_use_canvas(canvas, dock);
	});
	QObject::connect(scenes_dock, &ScenesDock::currentChanged, [] { fiji_transitions_current_changed(); });
	obs_frontend_add_dock_by_id("FijiSuiteScenes", obs_module_text("FijiSuiteScenes"), scenes_dock);
	sources_scene_items = new fiji::obs::ObsSceneItems({}, nullptr, nullptr);
	sources_dock = new SourcesDock(sources_scene_items, main_window);
	sources_scene_items->setParent(sources_dock);
	QObject::connect(sources_dock, &QObject::destroyed, [] { sources_dock = nullptr; });
	obs_frontend_add_dock_by_id("FijiSuiteSources", obs_module_text("FijiSuiteSources"), sources_dock);
	transitions = new TransitionsParts;
	{
		auto locale = [](const char *key) { return QString::fromUtf8(obs_frontend_get_locale_string(key)); };
		fiji::view::TransitionsTexts texts{locale("Basic.TransitionDuration"),
						  locale("Basic.AddTransition"),
						  locale("Basic.RemoveTransition"),
						  locale("Basic.TransitionProperties"),
						  QString::fromUtf8(obs_module_text("CopyFromMain")),
						  locale("ConfirmRemove.Title"),
						  locale("ConfirmRemove.Text"),
						  locale("Rename"),
						  locale("Properties"),
						  QString::fromUtf8(obs_module_text("TransitionName"))};
		auto askName = [](QWidget *parent, const QString &title, QString &name) {
			std::string answer = name.toStdString();
			if (!NameDialog::AskForName(parent, title, answer)) {
				return false;
			}
			name = QString::fromStdString(answer);
			return true;
		};
		transitions_dock = new fiji::view::TransitionsDock(transitions->controller, texts, askName, main_window);
	}
	obs_frontend_add_dock_by_id("FijiSuiteTransitions", obs_module_text("FijiSuiteTransitions"),
				    transitions_dock);
	start_core(); // the decks register their hotkeys now, so OBS's settings show them
	fiji::app::registerReactiveImage();
	reactions_dock = new fiji::view::ReactionDock(
		core->reactionProfiles, core->dispatcher,
		[](const char *key) { return QString::fromUtf8(obs_module_text(key)); },
		[] { return fiji::obs::ObsAudioLevels::audioSourceNames(); }, main_window);
	obs_frontend_add_dock_by_id("FijiSuiteReactions", obs_module_text("FijiSuiteReactions"), reactions_dock);
	fiji::view::setMainWindow(main_window);
	fiji::view::setPictureFactory([](fiji::view::PictureKind kind, const QString &id, bool black, QWidget *parent) -> QWidget * {
		return new fiji::app::ObsPicture(kind == fiji::view::PictureKind::Source, id, black, parent);
	});
	fiji::view::Projector::SetOptions(
		{[] { return config_get_bool(obs_frontend_get_user_config(), "BasicWindow", "ProjectorAlwaysOnTop"); },
		 [] { return config_get_bool(obs_frontend_get_user_config(), "BasicWindow", "HideProjectorCursor"); },
		 [] { return config_get_bool(obs_frontend_get_user_config(), "BasicWindow", "CloseExistingProjectors"); }});
	fiji::view::Projector::SetFactory([](const QString &canvasUuid, const QString &sourceUuid, int monitor,
					     std::function<void(fiji::view::Projector *)> deleteProjector) {
		OBSSourceAutoRelease source = sourceUuid.isEmpty() ? nullptr : obs_get_source_by_uuid(sourceUuid.toUtf8().constData());
		OBSCanvasAutoRelease canvas = canvasUuid.isEmpty() ? nullptr : obs_get_canvas_by_uuid(canvasUuid.toUtf8().constData());
		return fiji::app::openProjector(source ? nullptr : canvas.Get(), source, monitor, std::move(deleteProjector));
	});
	static fiji::controller::MultiviewController multiview_controller;
	multiview_controller.canvases = [] {
		QList<fiji::controller::MultiviewCanvas> list;
		auto add = [&list](obs_canvas_t *canvas, const QString &dockName, bool main, CanvasDock *dock) {
			fiji::controller::MultiviewCanvas c;
			c.id = QString::fromUtf8(obs_canvas_get_uuid(canvas));
			c.name = QString::fromUtf8(obs_canvas_get_name(canvas));
			c.dockName = dockName;
			c.main = main;
			c.baseSize = [id = c.id] {
				QSize size;
				if (obs_canvas_t *found = obs_get_canvas_by_uuid(id.toUtf8().constData())) {
					obs_video_info ovi = {};
					if (!obs_canvas_removed(found) && obs_canvas_get_video_info(found, &ovi)) {
						size = QSize(int(ovi.base_width), int(ovi.base_height));
					}
					obs_canvas_release(found);
				}
				return size;
			};
			if (dock) {
				c.studioMode = [guard = QPointer<CanvasDock>(dock)] { return guard && guard->IsStudioMode(); };
			}
			list.append(c);
		};
		if (obs_canvas_t *main = obs_get_main_canvas()) {
			add(main, QString(), true, nullptr);
			obs_canvas_release(main);
		}
		for (const auto &dock : canvas_docks) {
			if (dock->GetCanvas() && dock->parentWidget()) {
				add(dock->GetCanvas(), dock->parentWidget()->objectName(), false, dock);
			}
		}
		for (const auto &dock : canvas_clone_docks) {
			if (dock->GetCanvas() && dock->parentWidget()) {
				add(dock->GetCanvas(), dock->parentWidget()->objectName(), false, nullptr);
			}
		}
		return list;
	};
	multiview_controller.outputs = [] {
		QList<fiji::model::MultiviewOutput> states;
		if (!fiji_outputs()) {
			return states;
		}
		const auto now = QDateTime::currentDateTime();
		for (const auto &s : fiji_outputs()->states()) {
			states.append({s.name, s.type, s.server, s.canvas, s.main, s.active, s.reconnecting,
				       s.startTime.isValid() ? s.startTime.secsTo(now) : 0, s.totalBytes, s.totalFrames,
				       s.droppedFrames});
		}
		return states;
	};
	multiview_controller.previewEnabled = [] { return obs_frontend_preview_enabled(); };
	multiview_controller.setPreviewEnabled = [](bool enabled) { obs_frontend_set_preview_enabled(enabled); };
	MultiviewDock::SetController(&multiview_controller);
	multiview_dock = new MultiviewDock(main_window);
	obs_frontend_add_dock_by_id("FijiSuiteMultiview", obs_module_text("FijiSuiteMultiview"), multiview_dock);
	return true;
}

static void save_load(obs_data_t *save_data, bool saving, void *private_data)
{
	UNUSED_PARAMETER(save_data);
	UNUSED_PARAMETER(private_data);
	if (saving) {
		save_current_profile_config(!scene_collection_changing);
	}
}

void load_obs_websocket();

void obs_module_post_load()
{
	obs_frontend_add_save_callback(save_load, nullptr);

	// The vendor requests and events only exist when remote control is allowed.
	auto user_config = obs_frontend_get_user_config();
	if (!user_config || config_get_bool(user_config, "FijiSuite", "RemoteControl")) {
		load_obs_websocket();
	}
}

void unload_obs_websocket();

void obs_module_unload()
{
	stop_core();
	fiji::app::DeckServerHost::stop();
	unload_obs_websocket();
	obs_frontend_remove_save_callback(save_load, nullptr);
	obs_frontend_remove_event_callback(frontend_event, nullptr);
	if (live_scenes) {
		live_scenes->sync.reset();
	}
	if (current_profile_config) {
		obs_data_release(current_profile_config);
		current_profile_config = nullptr;
	}

	obs_frontend_remove_dock("FijiSuiteOutput");
	obs_frontend_remove_dock("FijiSuiteProperties");
	properties_dock = nullptr;
	delete properties;
	properties = nullptr;
	obs_frontend_remove_dock("FijiSuiteFilters");
	filters_dock = nullptr;
	delete filters;
	filters = nullptr;
	obs_frontend_remove_dock("FijiSuiteTransform");
	transform_dock = nullptr;
	delete transform;
	transform = nullptr;
	obs_frontend_remove_dock("FijiSuiteLiveScenes");
	live_scenes_dock = nullptr;
	delete live_scenes;
	live_scenes = nullptr;
	obs_frontend_remove_dock("FijiSuiteCapture");
	delete captures;
	captures = nullptr;
	obs_frontend_remove_dock("FijiSuiteReactions");
	reactions_dock = nullptr;
	obs_frontend_remove_dock("FijiSuiteStats");
	stats_dock = nullptr;
	delete stats;
	stats = nullptr;
	obs_frontend_remove_dock("FijiSuiteScenes");
	obs_frontend_remove_dock("FijiSuiteSources");
	obs_frontend_remove_dock("FijiSuiteTransitions");
	transitions_dock = nullptr;
	delete transitions;
	transitions = nullptr;
	MultiviewDock::CloseWindows();
	obs_frontend_remove_dock("FijiSuiteMultiview");
	if (multiview_over_preview_hotkey != OBS_INVALID_HOTKEY_ID) {
		obs_hotkey_unregister(multiview_over_preview_hotkey);
	}

	// OBS has deleted the output dock with its main window (deleting it here as well crashed OBS on exit, 0.12.0);
	// only its controller is ours.
	output_dock = nullptr;
	delete outputs;
	outputs = nullptr;
	delete modesTabBar;
	modesTabBar = nullptr;
}

MODULE_EXPORT const char *obs_module_description(void)
{
	return obs_module_text("FijiSuite");
}

MODULE_EXPORT const char *obs_module_name(void)
{
	return obs_module_text("FijiSuite");
}

extern "C" void show_component_editor(const char *name);

void show_component_editor(const char *name)
{
	if (!component_dock) {
		return;
	}
	QMetaObject::invokeMethod(component_dock, "SwitchScene", Q_ARG(QString, QString::fromUtf8(name)));
	QMetaObject::invokeMethod(component_dock, [] {
		auto window = QApplication::activeWindow();
		if (window->objectName() == "OBSBasicProperties") {
			window->close();
		}
		component_dock->parentWidget()->show();
		component_dock->parentWidget()->raise();
		component_dock->parentWidget()->setFocus();
	});
}
