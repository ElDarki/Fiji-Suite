#pragma once

// MODEL layer: the scenes of the canvas the Scenes dock follows (OBS's main canvas, a Fiji canvas or another
// canvas), as the dock sees them; implemented over libobs by obs::FollowedScenes. QtCore only.

#include "canvas.hpp"

#include <QObject>
#include <QStringList>
#include <QVector>

namespace fiji::model {

struct SceneEntry {
	QString name;
	QString uuid;
	enum class Link { None, Unlinked, Linked } link = Link::None; // Fiji canvases show whether a main scene links here
};

class ScenesPort : public QObject {
	Q_OBJECT

public:
	enum class RenameResult { Renamed, Same, Taken };

	using QObject::QObject;

	// Follows another canvas (by uuid); false when it already does.
	virtual bool follow(const QString &canvasUuid) = 0;
	virtual bool followMain() = 0;
	virtual QString canvasUuid() const = 0;
	virtual bool following() const = 0;
	virtual bool mainCanvas() const = 0;
	virtual bool fijiCanvas() const = 0; // a Fiji canvas: its dock switches scenes and owns links and transitions
	virtual QVector<SceneEntry> scenes() = 0;
	virtual QString current() = 0; // the scene on the canvas (or OBS's preview in studio mode)
	virtual void select(const QString &name, const QString &uuid) = 0; // main and other canvases
	virtual QStringList linkedSceneNames() = 0;

	virtual QString freeSceneName(const QString &base) = 0;
	virtual bool sceneExists(const QString &name) = 0;
	virtual void addScene(const QString &name, const QString &duplicateOf) = 0;
	virtual void removeScene(const QString &uuid, const QString &name) = 0; // asks nothing
	virtual QString sceneName(const QString &uuid, const QString &name) = 0; // its current name, empty if gone
	virtual RenameResult rename(const QString &uuid, const QString &name, const QString &newName, bool alsoGlobal) = 0;
	virtual void screenshot(const QString &uuid, const QString &name) = 0;
	virtual void openFilters(const QString &uuid, const QString &name) = 0;
	virtual SceneOverride sceneOverride(const QString &uuid, const QString &name) = 0;
	virtual QStringList overrideChoices(const QString &current) = 0; // the canvas's transitions
	virtual void setOverrideTransition(const QString &uuid, const QString &name, const QString &transition) = 0;
	virtual void setOverrideDuration(const QString &uuid, const QString &name, int ms) = 0;
	virtual void setShowInMultiview(const QString &uuid, const QString &name, bool show) = 0;
	virtual QVector<LinkCandidate> linkCandidates(const QString &sceneName) = 0;
	virtual void setLinkedScene(const QString &mainSceneUuid, const QString &linkedScene) = 0;
	virtual void showOnMain(const QString &uuid, const QString &name) = 0;

signals:
	void sceneAdded(const fiji::model::SceneEntry &scene);
	void sceneRemoved(const QString &name);
	void sceneRenamed(const QString &oldName, const QString &newName, const QString &uuid);
	void currentChanged(); // the canvas's scene (or a transition on it) changed
};

} // namespace fiji::model
