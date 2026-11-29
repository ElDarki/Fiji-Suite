#pragma once

// OBS adapter: model::ScenesPort for the Scenes dock: follows one canvas — OBS's main canvas through the frontend,
// a Fiji canvas (its obs::CanvasScenes), or another canvas through its channel 0 — and forwards its scenes being
// added, removed, renamed and switched. Free of obs.h.

#include "../model/scenes.hpp"

#include <functional>
#include <memory>

struct obs_source;

namespace fiji::obs {

class FollowedScenes : public model::ScenesPort {
	Q_OBJECT

public:
	explicit FollowedScenes(QObject *parent = nullptr);
	// Told the canvas's current scene whenever it is looked up (the Sources dock follows it).
	void setCurrentFollower(std::function<void(obs_source *)> follower);
	~FollowedScenes() override;

	bool follow(const QString &canvasUuid) override;
	bool followMain() override;
	QString canvasUuid() const override;
	bool following() const override;
	bool mainCanvas() const override;
	bool fijiCanvas() const override;
	QVector<model::SceneEntry> scenes() override;
	QString current() override;
	void select(const QString &name, const QString &uuid) override;
	QStringList linkedSceneNames() override;
	QString freeSceneName(const QString &base) override;
	bool sceneExists(const QString &name) override;
	void addScene(const QString &name, const QString &duplicateOf) override;
	void removeScene(const QString &uuid, const QString &name) override;
	QString sceneName(const QString &uuid, const QString &name) override;
	RenameResult rename(const QString &uuid, const QString &name, const QString &newName, bool alsoGlobal) override;
	void screenshot(const QString &uuid, const QString &name) override;
	void openFilters(const QString &uuid, const QString &name) override;
	model::SceneOverride sceneOverride(const QString &uuid, const QString &name) override;
	QStringList overrideChoices(const QString &current) override;
	void setOverrideTransition(const QString &uuid, const QString &name, const QString &transition) override;
	void setOverrideDuration(const QString &uuid, const QString &name, int ms) override;
	void setShowInMultiview(const QString &uuid, const QString &name, bool show) override;
	QVector<model::LinkCandidate> linkCandidates(const QString &sceneName) override;
	void setLinkedScene(const QString &mainSceneUuid, const QString &linkedScene) override;
	void showOnMain(const QString &uuid, const QString &name) override;

	struct Impl;

private:
	std::unique_ptr<Impl> d;
};

} // namespace fiji::obs
