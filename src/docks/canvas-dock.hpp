
#pragma once
#include "../view/event-filter.hpp"
#include "../obs/transition-port.hpp"
#include <memory>
#include "../view/projector.hpp"
#include "../app/obs-display-widget.hpp"
#include "../obs/canvas-editor.hpp"
#include "../view/source-tree.hpp"
#include "../obs/obs-scene-items.hpp"
#include <obs.hpp>
#include <obs-frontend-api.h>
#include "../view/widgets/switching-splitter.hpp"
#include <graphics/matrix4.h>
#include <graphics/vec2.h>
#include <mutex>
#include <obs.h>
#include <QComboBox>
#include <QFrame>
#include <QKeyEvent>
#include <QLabel>
#include <QLayout>
#include <QListWidget>
#include <QMouseEvent>
#include <QSplitter>
#include <QWheelEvent>
#include <util/config-file.h>

using OBSProjector = fiji::view::Projector;
class QPushButton;

class CanvasDock : public QFrame {
	Q_OBJECT
private:
	friend class CanvasCloneDock;
	friend class CanvasDockTransitions;
	std::unique_ptr<fiji::obs::TransitionSet> transitionSet;
	friend class ScenesDock;
	friend class SourcesDock;
	friend class TransitionsDock;
	std::string canvas_name;
	// what the dock and its editor share (the editor reads it while drawing and editing)
	fiji::obs::CanvasEditorShared editorState_;
	obs_data_t *&settings = editorState_.settings;
	obs_scene_t *&scene = editorState_.scene;
	obs_canvas_t *&canvas = editorState_.canvas;
	bool &locked = editorState_.locked;
	bool &drawSpacingHelpers = editorState_.drawSpacingHelpers;
	uint32_t &canvas_width = editorState_.canvas_width;
	uint32_t &canvas_height = editorState_.canvas_height;
	float &zoom = editorState_.zoom;
	float &scrollX = editorState_.scrollX;
	float &scrollY = editorState_.scrollY;
	float &previewScale = editorState_.previewScale;
	bool &scrollMode = editorState_.scrollMode;
	bool &fixedScaling = editorState_.fixedScaling;
	bool &studioMode = editorState_.studioMode;
	std::unique_ptr<fiji::obs::CanvasEditor> editor_;
	void ShowPreviewMenu();
	using CenterType = fiji::obs::CanvasEditor::CenterType;
	using MoveDir = fiji::obs::CanvasEditor::MoveDir;
	SwitchingSplitter *canvas_split = nullptr;
	SwitchingSplitter *panel_split = nullptr;
	fiji::app::ObsDisplayWidget *preview;

	//obs_view_t *view = nullptr;

	SourceTree *sourceList = nullptr;
	fiji::obs::ObsSceneItems *sceneItems_ = nullptr;
	QListWidget *sceneList = nullptr;
	QComboBox *sceneCombo = nullptr;
	bool hideScenes = true;
	QString currentSceneName;
	OBSWeakSource source;
	std::vector<OBSSource> transitions;
	QComboBox *transition = nullptr;
	std::vector<OBSProjector *> projectors;

	bool preview_disabled = false;
	QFrame *previewDisabledWidget;

	// Studio mode: `scene` is what the preview shows and edits, `programScene` is what the
	// canvas outputs. Outside studio mode the two are always the same scene.
	obs_scene_t *programScene = nullptr;
	OBSWeakSource previewShowing;
	fiji::app::ObsDisplayWidget *programDisplay = nullptr;
	QWidget *programPanel = nullptr;
	QWidget *studioTransitionPanel = nullptr;
	QLabel *previewLabel = nullptr;
	QPushButton *studioModeButton = nullptr;
	bool studioSwap = false;
	obs_hotkey_id transitionHotkey = OBS_INVALID_HOTKEY_ID;
	obs_hotkey_id studioModeHotkey = OBS_INVALID_HOTKEY_ID;
	void EmitSceneEvent(const char *event, const QString &oldName, const QString &newName);
	void SetProgramScene(obs_source_t *s, bool transition);
	void SetEditScene(obs_source_t *s, const QString &scene_name);
	void UpdatePreviewShowing();

	std::unique_ptr<OBSEventFilter> eventFilter;
	OBSEventFilter *BuildEventFilter();
	void LoadUI();
	void LoadProjectors(obs_data_array_t *pa);

	obs_sceneitem_t *GetCurrentSceneItem();
	int GetTopSelectedSourceItem();
	void ChangeSceneIndex(bool relative, int offset, int invalidIdx);
	QListWidget *GetGlobalScenesList();
	void LoadScenes();
	void LoadTransitions();
	void UpdateLinkedScenes();
	void AddScene(QString duplicate = "", bool ask_name = true);
	void RemoveScene(const QString &sceneName);
	void SetLinkedScene(obs_source_t *scene, const QString &linkedScene);
	obs_source_t *GetTransition(const char *transition_name);
	bool SwapTransition(obs_source_t *transition);
	void ShowSourcesContextMenu(obs_sceneitem_t *item);
	static void AddSceneItemMenuItems(QMenu *popup, OBSSceneItem sceneItem);
	static void AddCopyPasteMenuItems(QMenu *popup, OBSSceneItem sceneItem, OBSScene scene);
	static void AddGroupMenuItems(SourceTree *sl, QMenu *popup);
	static QMenu *CreateVisibilityTransitionMenu(bool visible, obs_sceneitem_t *sceneItem);

	static QMenu *CreateAddSourcePopupMenu(QWidget *parent);
	static void LoadSourceTypeMenu(QMenu *menu, const char *type);
	static void AddSourceTypeToMenu(QMenu *popup, const char *source_type, const char *name);
	void ShowScenesContextMenu(QListWidgetItem *widget_item);
	void SetGridMode(bool checked);
	bool IsGridMode();

	void LogScenes();

	void AddDropSource(obs_data_t *settings, const char *type, const QString &name = QString());
	void AddDropURL(QUrl url);
	void ConfirmDropUrl(const QString &url);
	void dragEnterEvent(QDragEnterEvent *event) override;
	void dragLeaveEvent(QDragLeaveEvent *event) override;
	void dragMoveEvent(QDragMoveEvent *event) override;
	void dropEvent(QDropEvent *event) override;

	void DeleteProjector(OBSProjector *projector);
	OBSProjector *OpenProjector(int monitor);

	static void SceneItemAdded(void *data, calldata_t *params);
	static void SceneReordered(void *data, calldata_t *params);
	static void SceneRefreshed(void *data, calldata_t *params);
	static void transition_override_stop(void *data, calldata_t *);
	static bool add_sources_of_type_to_menu(void *param, obs_source_t *source);
	static bool selected_items(obs_scene_t *scene, obs_sceneitem_t *item, void *param);

	static void source_add(void *p, calldata_t *calldata);
	static void source_rename(void *p, calldata_t *calldata);
	static void source_remove(void *p, calldata_t *calldata);
	static bool select_one(obs_scene_t *scene, obs_sceneitem_t *item, void *param);

	static void save_load(obs_data_t *save_data, bool saving, void *private_data);

	static bool LogSceneItem(obs_scene_t *, obs_sceneitem_t *item, void *v_val);
	static void LogFilter(obs_source_t *, obs_source_t *filter, void *v_val);
	static void check_descendant(obs_source_t *parent, obs_source_t *child, void *param);

	static bool save_undo_source_enum(obs_scene_t *, obs_sceneitem_t *item, void *p);
	static void undo_redo_scene(const char *json);
	static std::string backup_scene(obs_scene_t *scene);
private slots:
	void AddSourceFromAction();
	void AddSourceToScene(OBSSource source);
	void SceneAdded(const QString name);
	void SceneRemoved(const QString name);
	void AddSceneItem(OBSSceneItem item, bool no_select = false);
	void RefreshSources(OBSScene scene);
	void ReorderSources(OBSScene scene);
	void SwitchBackToSelectedTransition();
	void SwitchScene(const QString &scene_name, bool transition = true);
	void SelectScene(const QString &scene_name);
	void SetStudioMode(bool enabled);
	void TransitionToProgram();
	void MainSceneChanged();
	void LoadMode(QString mode);
	void SaveSettings(bool closing = false, QString mode = "");
	void OpenPreviewProjector();
	void OpenSourceProjector();

public:
	CanvasDock(obs_data_t *settings, QWidget *parent = nullptr);
	CanvasDock(const char *canvas_name, QWidget *parent = nullptr);
	~CanvasDock();

	obs_canvas_t *GetCanvas() const { return canvas; }
	bool IsStudioMode() const { return studioMode; }
	QString GetProgramSceneName() const
	{
		return QString::fromUtf8(obs_source_get_name(obs_scene_get_source(programScene)));
	}
	QString GetPreviewSceneName() const { return currentSceneName; }
	void UpdateSettings(obs_data_t *settings);

	uint32_t GetCanvasWidth() { return canvas_width; };
	uint32_t GetCanvasHeight() { return canvas_height; };

	void reset_live_state();
	void reset_build_state();

	void SetPanelVisible(const QString &panel_name, bool visible);
	QList<obs_source_t *> GetTransitions() const
	{
		QList<obs_source_t *> transitionList;
		for (const auto &t : transitions) {
			transitionList.append(t);
		}
		return transitionList;
	}
	void SetSelectedTransition(const QString &transition_name);
	// This canvas's transitions, for the Transitions dock (src/controller/transitions-controller.hpp).
	fiji::obs::TransitionSet *GetTransitionSet();
	void AddTransition(const char *source_type, const char *name, obs_data_t *settings);
	void RemoveTransition(const char *transition_name);
};

struct descendant_info {
	bool exists;
	obs_weak_source_t *target;
	obs_source_t *target2;
};
