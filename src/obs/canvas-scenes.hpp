#pragma once

// OBS layer: one canvas as a canvas dock shows it — the engine behind view::CanvasDock. It owns the OBS side: the
// canvas (made, adopted or reset to the canvas's size), its scenes (each with OBS's "select scene" hotkey and
// watched for renames and removal), what is live and what the preview edits (studio mode), the canvas's
// transitions and per-scene transition overrides, scenes linked to the main canvas's scenes, the canvas's saved
// settings (layout, projectors, hotkeys, transitions), dropped files and URLs, and the scene log. Everything
// that changes is announced with a signal; the view never touches libobs. Free of obs.h.
//
// Two kinds: a Fiji canvas (made from its settings in the profile) and a named canvas without settings (the
// components canvas), which has a scene picker instead of a scene list and keeps its layout in the profile.

#include "canvas-editor.hpp"

#include <QObject>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVector>

#include <functional>
#include <memory>

struct obs_canvas;
struct obs_data;
struct obs_scene;
struct obs_source;
struct obs_weak_source;

namespace fiji::obs {

class TransitionSet;

class CanvasScenes : public QObject {
	Q_OBJECT

public:
	struct Scene {
		QString name;
		QString uuid;
		bool active = false; // the scene the canvas showed when it was last saved
	};
	struct SceneOverride {
		QString transition; // a transition of this canvas; empty: none
		int duration = 300;
		bool showInMultiview = true;
	};
	struct LinkCandidate {
		QString name; // a main canvas scene
		QString uuid;
		bool linked = false; // links to the asked scene
	};
	struct SavedProjector {
		QString sourceUuid; // empty: the canvas
		int monitor = -1;
		QByteArray geometry;
		bool alwaysOnTop = false;
		bool alwaysOnTopOverridden = false;
	};
	enum class RenameResult { Renamed, Same, Taken };

	// A Fiji canvas; takes the reference to `settings` (the canvas's entry in the profile).
	explicit CanvasScenes(obs_data *settings, QObject *parent = nullptr);
	// A named canvas without settings (the components canvas).
	explicit CanvasScenes(const QString &canvasName, QObject *parent = nullptr);
	~CanvasScenes() override;

	// Every engine alive, for code without a dock (the request table, multiview, the composition).
	static QVector<CanvasScenes *> all();
	static CanvasScenes *named(const QString &name); // case-insensitive

	// ---- identity
	bool hasSettings() const;
	obs_canvas *canvas() const;
	obs_data *settings() const;
	QString name() const;
	QString uuid() const;
	uint32_t width() const;
	uint32_t height() const;
	long long color() const; // the dock's border colour, as OBS stores colours
	CanvasEditorShared &editorState();
	obs_weak_source *shown() const; // what the canvas outputs: a scene, or the transition in front of it
	QSize shownSize() const;
	QSize shownBaseSize() const;
	void updateSettings(obs_data *settings); // new settings (may be null: re-read); resizes the canvas

	// ---- scenes
	// Registers hotkeys and signals for every scene and returns them by saved order (once, at load).
	QVector<Scene> loadScenes();
	QString programSceneName() const;
	QString previewSceneName() const; // the scene the preview edits
	obs_scene *editScene() const;
	bool studioMode() const;
	bool studioSwap() const;
	void setStudioSwap(bool swap);
	void setStudioMode(bool enabled);
	void switchScene(const QString &name, bool transition = true); // live (and the preview outside studio mode)
	void selectScene(const QString &name);                          // picked in the UI
	void transitionToProgram();
	QString freeSceneName(const QString &base) const; // base, or "Scene N"
	bool sceneExists(const QString &name) const;
	bool addScene(const QString &name, const QString &duplicateOf = QString());
	bool removeScene(const QString &name);
	// alsoGlobal: a name a global source has counts as taken too
	RenameResult renameScene(const QString &oldName, const QString &newName, bool alsoGlobal);
	// The list's order, asked for when OBS saves (stores "order" and "canvas_active" in each scene).
	void setSceneOrder(std::function<QStringList()> order);
	void logScenes(const QStringList &order);

	QStringList linkedSceneNames(); // this canvas's scenes a main canvas scene links to
	QVector<LinkCandidate> linkCandidates(const QString &sceneName);
	void setLinkedScene(const QString &mainSceneUuid, const QString &linkedScene); // empty: unlink
	void mainSceneChanged(); // follows the main canvas's scene to its linked scene

	void showOnMain(const QString &name);
	void screenshotScene(const QString &name);
	void openSceneFilters(const QString &name);
	void openSceneProperties(const QString &name);
	void screenshotProgram();
	SceneOverride sceneOverride(const QString &name);
	void setOverrideTransition(const QString &name, const QString &transition);
	void setOverrideDuration(const QString &name, int ms);
	void setShowInMultiview(const QString &name, bool show);

	// ---- transitions
	QStringList transitionNames() const;
	QString currentTransition() const;
	bool transitionConfigurable(const QString &name) const;
	void setCurrentTransition(const QString &name);
	struct TransitionChoice {
		QString id; // a type id, or for OBS's own transitions its name
		QString name;
		bool enabled = true;
	};
	QVector<TransitionChoice> obsTransitionsToCopy() const; // OBS's transitions this canvas can copy
	QVector<TransitionChoice> transitionTypes() const;      // types with settings, for a new one
	QString copyObsTransition(const QString &name);         // returns the copy's name, or empty
	bool transitionNameTaken(const QString &name) const;
	QString addTransition(const QString &typeId, const QString &name); // opens its properties
	QString defaultTransitionName(const QString &typeId) const;
	bool removeTransition(const QString &name);
	bool renameTransition(const QString &oldName, const QString &newName);
	void openTransitionProperties(const QString &name);
	void addTransitionFromData(const char *type, const char *name, obs_data *settings); // the request table
	TransitionSet *transitionSet();

	// ---- saved state
	QString storedString(const QString &key) const; // layout values, prefixed for the components canvas
	bool storedBool(const QString &key, bool fallback) const;
	void setStoredString(const QString &key, const QString &value);
	void setStoredBool(const QString &key, bool value);
	QVector<SavedProjector> savedProjectors() const;
	void setSavedProjectors(const QVector<SavedProjector> &projectors);
	void saveTransitionsAndHotkeys(); // writes the canvas's transitions, the current one and the hotkeys

	// ---- drops
	void addDroppedFile(const QString &file);
	void addDroppedText(const QString &text);
	void addDroppedUrl(const QUrl &url);
	void addSourceByUuid(const QString &uuid);

signals:
	void sceneAdded(const QString &name);
	void sceneRemoved(const QString &name);
	void sceneRenamed(const QString &oldName, const QString &newName);
	void previewChanged(const QString &name); // the edited scene changed (select it in the list)
	void editSceneChanged(obs_source *scene); // for the sources list to follow
	void studioModeChanged(bool enabled);
	void linksChanged();
	void transitionsChanged();
	void currentTransitionChanged(const QString &name);
	void reloaded(); // the canvas came back after a scene collection change (components canvas)

public:
	struct Impl; // public so the .cpp's helpers can reach it

private:
	std::unique_ptr<Impl> d;
};

} // namespace fiji::obs
