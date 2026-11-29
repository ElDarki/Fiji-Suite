#pragma once

// OBS adapter: what is selected in OBS, for the Properties, Filters and Transform docks. It follows every canvas's
// program scene (through its transitions), the scene items selected, deselected, moved or locked in it and in its
// groups, and reports them through hooks the app sets, on the UI thread. The pointers given to a hook are valid
// for the call. Free of obs.h.

#include <QObject>
#include <functional>

struct obs_source;
struct obs_scene_item;
struct obs_weak_source;
struct calldata;

namespace fiji::obs {

class SceneSelection : public QObject {
	Q_OBJECT

public:
	explicit SceneSelection(QObject *parent = nullptr);
	~SceneSelection() override;

	// A source to show (a scene item's source, or the scene itself when the scene changes); null: nothing.
	std::function<void(obs_source *)> sourceShown;
	// The Filters dock follows the same choice, except for the items already selected when a scene comes in.
	std::function<void(obs_source *)> filtersShown;
	std::function<void(obs_source *)> filtersDeselected;
	std::function<void(obs_scene_item *)> itemSelected;
	std::function<void(obs_scene_item *)> itemDeselected; // also when it is removed
	std::function<void(obs_scene_item *)> itemTransformed;
	std::function<void(obs_scene_item *)> itemLocked;

	obs_source *current() const; // the shown source, a new reference, or null
	void exiting() { exiting_ = true; }
	// A scene came on program (or OBS finished loading one): follow it and show what is selected in it.
	void sceneChanged(obs_source *scene);

private:
	void transitionChanged(obs_source *transition);
	void show(obs_source *source);
	void watchGroup(obs_source *group);

	static void canvas_create(void *data, calldata *cd);
	static void canvas_channel_change(void *data, calldata *cd);
	static void transition_start(void *data, calldata *cd);
	static void scene_item_select(void *data, calldata *cd);
	static void scene_item_deselect(void *data, calldata *cd);
	static void scene_item_remove(void *data, calldata *cd);
	static void scene_item_add(void *data, calldata *cd);
	static void scene_item_transform(void *data, calldata *cd);
	static void scene_item_locked(void *data, calldata *cd);
	static void source_remove(void *data, calldata *cd);

	obs_weak_source *current_ = nullptr;
	bool exiting_ = false;
};

} // namespace fiji::obs
