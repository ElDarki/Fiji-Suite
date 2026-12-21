#include "canvas-controller.hpp"
#include "../obs/canvas-scenes.hpp"

namespace fiji::controller {

CanvasController::CanvasController(obs::CanvasScenes &engine, QObject *parent) : QObject(parent), engine_(engine)
{
	connect(&engine_, &obs::CanvasScenes::sceneAdded, this, &CanvasController::sceneAdded);
	connect(&engine_, &obs::CanvasScenes::sceneRemoved, this, &CanvasController::sceneRemoved);
	connect(&engine_, &obs::CanvasScenes::sceneRenamed, this, &CanvasController::sceneRenamed);
	connect(&engine_, &obs::CanvasScenes::previewChanged, this, &CanvasController::previewChanged);
	connect(&engine_, &obs::CanvasScenes::studioModeChanged, this, &CanvasController::studioModeChanged);
	connect(&engine_, &obs::CanvasScenes::linksChanged, this, &CanvasController::linksChanged);
	connect(&engine_, &obs::CanvasScenes::transitionsChanged, this, &CanvasController::transitionsChanged);
	connect(&engine_, &obs::CanvasScenes::currentTransitionChanged, this, &CanvasController::currentTransitionChanged);
	connect(&engine_, &obs::CanvasScenes::reloaded, this, &CanvasController::reloaded);
}

obs_canvas *CanvasController::canvas() const
{
	return engine_.canvas();
}

bool CanvasController::addScene(const QString &name, const QString &duplicateOf)
{
	return engine_.addScene(name, duplicateOf);
}

void CanvasController::saveCollection()
{
	engine_.saveCollection();
}

obs::TransitionSet *CanvasController::engineTransitionSet()
{
	return engine_.transitionSet();
}

void CanvasController::updateEngineSettings(obs_data *settings)
{
	engine_.updateSettings(settings);
}

bool &CanvasController::engineEditorLocked()
{
	return engine_.editorState().locked;
}

void CanvasController::setSceneOrder(std::function<QStringList()> order)
{
	engine_.setSceneOrder(std::move(order));
}

bool CanvasController::hasSettings() const
{
	return engine_.hasSettings();
}

QString CanvasController::name() const
{
	return engine_.name();
}

QString CanvasController::uuid() const
{
	return engine_.uuid();
}

uint32_t CanvasController::width() const
{
	return engine_.width();
}

uint32_t CanvasController::height() const
{
	return engine_.height();
}

long long CanvasController::color() const
{
	return engine_.color();
}

QSize CanvasController::shownSize() const
{
	return engine_.shownSize();
}

QSize CanvasController::shownBaseSize() const
{
	return engine_.shownBaseSize();
}

QVector<model::CanvasScene> CanvasController::loadScenes()
{
	return engine_.loadScenes();
}

QString CanvasController::programSceneName() const
{
	return engine_.programSceneName();
}

QString CanvasController::previewSceneName() const
{
	return engine_.previewSceneName();
}

bool CanvasController::studioMode() const
{
	return engine_.studioMode();
}

bool CanvasController::studioSwap() const
{
	return engine_.studioSwap();
}

void CanvasController::setStudioSwap(bool swap)
{
	engine_.setStudioSwap(swap);
}

void CanvasController::setStudioMode(bool enabled)
{
	engine_.setStudioMode(enabled);
}

void CanvasController::switchScene(const QString &name, bool transition)
{
	engine_.switchScene(name, transition);
}

void CanvasController::selectScene(const QString &name)
{
	engine_.selectScene(name);
}

void CanvasController::transitionToProgram()
{
	engine_.transitionToProgram();
}

QString CanvasController::freeSceneName(const QString &base) const
{
	return engine_.freeSceneName(base);
}

bool CanvasController::sceneExists(const QString &name) const
{
	return engine_.sceneExists(name);
}

bool CanvasController::removeScene(const QString &name)
{
	return engine_.removeScene(name);
}

CanvasController::RenameResult CanvasController::renameScene(const QString &oldName, const QString &newName, bool alsoGlobal)
{
	return RenameResult(int(engine_.renameScene(oldName, newName, alsoGlobal)));
}

void CanvasController::logScenes(const QStringList &order)
{
	engine_.logScenes(order);
}

QStringList CanvasController::linkedSceneNames()
{
	return engine_.linkedSceneNames();
}

QVector<model::LinkCandidate> CanvasController::linkCandidates(const QString &sceneName)
{
	return engine_.linkCandidates(sceneName);
}

void CanvasController::setLinkedScene(const QString &mainSceneUuid, const QString &linkedScene)
{
	engine_.setLinkedScene(mainSceneUuid, linkedScene);
}

void CanvasController::mainSceneChanged()
{
	engine_.mainSceneChanged();
}

void CanvasController::showOnMain(const QString &name)
{
	engine_.showOnMain(name);
}

void CanvasController::screenshotScene(const QString &name)
{
	engine_.screenshotScene(name);
}

void CanvasController::openSceneFilters(const QString &name)
{
	engine_.openSceneFilters(name);
}

void CanvasController::openSceneProperties(const QString &name)
{
	engine_.openSceneProperties(name);
}

void CanvasController::screenshotProgram()
{
	engine_.screenshotProgram();
}

model::SceneOverride CanvasController::sceneOverride(const QString &name)
{
	return engine_.sceneOverride(name);
}

void CanvasController::setOverrideTransition(const QString &name, const QString &transition)
{
	engine_.setOverrideTransition(name, transition);
}

void CanvasController::setOverrideDuration(const QString &name, int ms)
{
	engine_.setOverrideDuration(name, ms);
}

void CanvasController::setShowInMultiview(const QString &name, bool show)
{
	engine_.setShowInMultiview(name, show);
}

QStringList CanvasController::transitionNames() const
{
	return engine_.transitionNames();
}

QString CanvasController::currentTransition() const
{
	return engine_.currentTransition();
}

bool CanvasController::transitionConfigurable(const QString &name) const
{
	return engine_.transitionConfigurable(name);
}

void CanvasController::setCurrentTransition(const QString &name)
{
	engine_.setCurrentTransition(name);
}

QVector<model::TransitionChoice> CanvasController::obsTransitionsToCopy() const
{
	return engine_.obsTransitionsToCopy();
}

QVector<model::TransitionChoice> CanvasController::transitionTypes() const
{
	return engine_.transitionTypes();
}

QString CanvasController::copyObsTransition(const QString &name)
{
	return engine_.copyObsTransition(name);
}

bool CanvasController::transitionNameTaken(const QString &name) const
{
	return engine_.transitionNameTaken(name);
}

QString CanvasController::addTransition(const QString &typeId, const QString &name)
{
	return engine_.addTransition(typeId, name);
}

QString CanvasController::defaultTransitionName(const QString &typeId) const
{
	return engine_.defaultTransitionName(typeId);
}

bool CanvasController::removeTransition(const QString &name)
{
	return engine_.removeTransition(name);
}

bool CanvasController::renameTransition(const QString &oldName, const QString &newName)
{
	return engine_.renameTransition(oldName, newName);
}

void CanvasController::openTransitionProperties(const QString &name)
{
	engine_.openTransitionProperties(name);
}

QString CanvasController::storedString(const QString &key) const
{
	return engine_.storedString(key);
}

bool CanvasController::suspended() const
{
	return engine_.suspended();
}

bool CanvasController::setSuspended(bool on, QString *problem)
{
	return engine_.setSuspended(on, problem);
}

bool CanvasController::storedBool(const QString &key, bool fallback) const
{
	return engine_.storedBool(key, fallback);
}

void CanvasController::setStoredString(const QString &key, const QString &value)
{
	engine_.setStoredString(key, value);
}

void CanvasController::setStoredBool(const QString &key, bool value)
{
	engine_.setStoredBool(key, value);
}

QVector<model::SavedProjector> CanvasController::savedProjectors() const
{
	return engine_.savedProjectors();
}

void CanvasController::setSavedProjectors(const QVector<model::SavedProjector> &projectors)
{
	engine_.setSavedProjectors(projectors);
}

void CanvasController::saveTransitionsAndHotkeys()
{
	engine_.saveTransitionsAndHotkeys();
}

void CanvasController::addDroppedFile(const QString &file)
{
	engine_.addDroppedFile(file);
}

void CanvasController::addDroppedText(const QString &text)
{
	engine_.addDroppedText(text);
}

void CanvasController::addDroppedUrl(const QUrl &url)
{
	engine_.addDroppedUrl(url);
}

void CanvasController::addSourceByUuid(const QString &uuid)
{
	engine_.addSourceByUuid(uuid);
}

} // namespace fiji::controller
