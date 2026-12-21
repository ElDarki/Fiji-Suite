#pragma once

// CONTROLLER layer: what view::CanvasDock asks of its canvas: obs::CanvasScenes behind plain model values (scenes,
// studio mode, transitions, links, overrides, saved layout and projectors, drops), with its signals passed on.

#include "../model/canvas.hpp"

#include <QObject>
#include <QSize>
#include <QStringList>
#include <QUrl>
#include <QVector>

#include <functional>

struct obs_canvas;
struct obs_data;

namespace fiji::obs {
class CanvasScenes;
class TransitionSet;
} // namespace fiji::obs

namespace fiji::controller {

class CanvasController : public QObject {
	Q_OBJECT

public:
	enum class RenameResult { Renamed, Same, Taken };

	explicit CanvasController(obs::CanvasScenes &engine, QObject *parent = nullptr);

	obs::CanvasScenes &engine() const { return engine_; }
	obs_canvas *canvas() const; // for the legacy code that still holds the dock
	obs::TransitionSet *engineTransitionSet();     // for the Transitions dock
	void updateEngineSettings(obs_data *settings);
	bool &engineEditorLocked(); // the preview's lock, shared with the editor
	// The scene list's order, for saving it with the scene collection.
	void setSceneOrder(std::function<QStringList()> order);

	bool hasSettings() const;
	QString name() const;
	QString uuid() const;
	uint32_t width() const;
	uint32_t height() const;
	long long color() const;
	QSize shownSize() const;
	QSize shownBaseSize() const;
	QVector<model::CanvasScene> loadScenes();
	QString programSceneName() const;
	QString previewSceneName() const;
	bool studioMode() const;
	bool studioSwap() const;
	void setStudioSwap(bool swap);
	void setStudioMode(bool enabled);
	void switchScene(const QString &name, bool transition = true);
	void selectScene(const QString &name);
	void transitionToProgram();
	QString freeSceneName(const QString &base) const;
	bool sceneExists(const QString &name) const;
	bool removeScene(const QString &name);
	RenameResult renameScene(const QString &oldName, const QString &newName, bool alsoGlobal);
	void logScenes(const QStringList &order);
	void saveCollection();
	bool addScene(const QString &name, const QString &duplicateOf = QString());
	QStringList linkedSceneNames();
	QVector<model::LinkCandidate> linkCandidates(const QString &sceneName);
	void setLinkedScene(const QString &mainSceneUuid, const QString &linkedScene);
	void mainSceneChanged();
	void showOnMain(const QString &name);
	void screenshotScene(const QString &name);
	void openSceneFilters(const QString &name);
	void openSceneProperties(const QString &name);
	void screenshotProgram();
	model::SceneOverride sceneOverride(const QString &name);
	void setOverrideTransition(const QString &name, const QString &transition);
	void setOverrideDuration(const QString &name, int ms);
	void setShowInMultiview(const QString &name, bool show);
	QStringList transitionNames() const;
	QString currentTransition() const;
	bool transitionConfigurable(const QString &name) const;
	void setCurrentTransition(const QString &name);
	QVector<model::TransitionChoice> obsTransitionsToCopy() const;
	QVector<model::TransitionChoice> transitionTypes() const;
	QString copyObsTransition(const QString &name);
	bool transitionNameTaken(const QString &name) const;
	QString addTransition(const QString &typeId, const QString &name);
	QString defaultTransitionName(const QString &typeId) const;
	bool removeTransition(const QString &name);
	bool renameTransition(const QString &oldName, const QString &newName);
	void openTransitionProperties(const QString &name);
	bool suspended() const;
	bool setSuspended(bool on, QString *problem = nullptr);
	QString storedString(const QString &key) const;
	bool storedBool(const QString &key, bool fallback) const;
	void setStoredString(const QString &key, const QString &value);
	void setStoredBool(const QString &key, bool value);
	QVector<model::SavedProjector> savedProjectors() const;
	void setSavedProjectors(const QVector<model::SavedProjector> &projectors);
	void saveTransitionsAndHotkeys();
	void addDroppedFile(const QString &file);
	void addDroppedText(const QString &text);
	void addDroppedUrl(const QUrl &url);
	void addSourceByUuid(const QString &uuid);

signals:
	void sceneAdded(const QString &name);
	void sceneRemoved(const QString &name);
	void sceneRenamed(const QString &oldName, const QString &newName);
	void previewChanged(const QString &name);
	void studioModeChanged(bool enabled);
	void linksChanged();
	void transitionsChanged();
	void currentTransitionChanged(const QString &name);
	void reloaded();

private:
	obs::CanvasScenes &engine_;
};

} // namespace fiji::controller
