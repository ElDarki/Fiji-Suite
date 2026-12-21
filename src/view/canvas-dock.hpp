#pragma once

// VIEW layer: a canvas dock: the canvas's preview (and in studio mode the program beside it), its scenes, its
// sources (view::SourcesPanel) and its transitions, in splitters whose layout is saved per mode. The canvas itself
// is controller::CanvasController (obs::CanvasScenes behind it); the preview is a widget the app makes with the
// canvas editor on it.

#include "../model/scene-items.hpp"

#include <QFrame>
#include <QPointer>

#include <functional>
#include <list>
#include <vector>

class QComboBox;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class SourceTree;
class SwitchingSplitter;
struct obs_canvas;
struct obs_data;

namespace fiji::controller {
class CanvasController;
}
namespace fiji::obs {
class CanvasScenes;
class TransitionSet;
} // namespace fiji::obs
namespace fiji::view {
class Projector;
class SourcesPanel;
} // namespace fiji::view

class CanvasDock : public QFrame {
	Q_OBJECT

public:
	// `preview` is the app's preview widget (app::CanvasPreview); the dock takes it, and `programView` with it.
	CanvasDock(fiji::controller::CanvasController *canvas, fiji::model::SceneItemsPort *items, QWidget *preview,
		   QWidget *programView, QWidget *parent = nullptr);
	~CanvasDock() override;

	// The current mode's name (the modes tab bar), for the per-mode layout; set by the app.
	static void SetModeSource(std::function<QString()> mode);
	static QString CurrentMode();

	fiji::obs::CanvasScenes &Engine() const;
	fiji::controller::CanvasController *Controller() const { return canvas; }
	obs_canvas *GetCanvas() const;
	bool IsStudioMode() const;
	QString GetProgramSceneName() const;
	QString GetPreviewSceneName() const;
	void UpdateSettings(obs_data *settings);
	uint32_t GetCanvasWidth();
	uint32_t GetCanvasHeight();
	void reset_live_state();
	void reset_build_state();
	void SetPanelVisible(const QString &panel_name, bool visible);
	void SetSelectedTransition(const QString &transition_name);
	fiji::obs::TransitionSet *GetTransitionSet();
	QStringList SceneNames() const; // in the list's order
	void ChangeSceneIndex(bool relative, int offset, int invalidIdx);

public slots:
	void SwitchScene(const QString &scene_name, bool transition = true);
	void SelectScene(const QString &scene_name);
	void SetStudioMode(bool enabled);
	void TransitionToProgram();
	void MainSceneChanged();
	void LoadMode(QString mode);
	void SaveSettings(bool closing = false, QString mode = "");
	void OpenPreviewProjector();
	void OpenSourceProjector();

private slots:
	void ShowPreviewMenu();
	void DeleteSelected();

private:
	fiji::controller::CanvasController *canvas;
	fiji::model::SceneItemsPort *items;
	QPointer<QWidget> preview;
	QWidget *programView;

	SwitchingSplitter *canvas_split = nullptr;
	SwitchingSplitter *panel_split = nullptr;
	fiji::view::SourcesPanel *sourcesPanel = nullptr;
	SourceTree *sourceList = nullptr;
	QListWidget *sceneList = nullptr;
	QComboBox *sceneCombo = nullptr;
	QComboBox *transition = nullptr;
	QPushButton *transitionRemove = nullptr;
	QPushButton *transitionProperties = nullptr;
	std::vector<fiji::view::Projector *> projectors;

	bool preview_disabled = false;
	void SetSuspended(bool on);
	QFrame *previewDisabledWidget = nullptr;
	QWidget *programPanel = nullptr;
	QWidget *studioTransitionPanel = nullptr;
	QLabel *previewLabel = nullptr;
	QPushButton *studioModeButton = nullptr;

	void LoadUI();
	void BuildSceneCombo(class QVBoxLayout *layout);
	void BuildSceneList(class QGroupBox *group);
	void BuildTransitions(class QGroupBox *group);
	void LoadScenes();
	void LoadTransitions();
	void LoadProjectors();
	void UpdateLinkedScenes();
	void ShowScenesContextMenu(QListWidgetItem *widget_item);
	void SetGridMode(bool checked);
	bool IsGridMode();
	void SetPreviewDisabled(bool disabled);
	void AddScene(QString duplicate = "", bool ask_name = true);
	void RemoveScene(const QString &sceneName);
	void RenameScene(const QString &sceneName, bool alsoGlobal);
	void OnPreviewChanged(const QString &name);
	void OnSceneAdded(const QString &name);
	void OnSceneRemoved(const QString &name);
	void OnSceneRenamed(const QString &oldName, const QString &newName);
	void OnStudioModeChanged(bool enabled);
	void DeleteProjector(fiji::view::Projector *projector);
	fiji::view::Projector *OpenProjector(int monitor);
	void ConfirmDropUrl(const QString &url);

	void dragEnterEvent(QDragEnterEvent *event) override;
	void dragLeaveEvent(QDragLeaveEvent *event) override;
	void dragMoveEvent(QDragMoveEvent *event) override;
	void dropEvent(QDropEvent *event) override;
};

// Every canvas dock (the app keeps this list).
extern std::list<CanvasDock *> canvas_docks;
