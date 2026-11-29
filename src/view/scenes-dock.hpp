#pragma once

// VIEW layer: the Scenes dock: the scenes of the canvas the user is working on — it follows the focused or raised
// canvas dock, or OBS's own preview for the main canvas — with OBS's scene list tools and menu. The canvas is a
// model::ScenesPort; a Fiji canvas's scene switching, order and links go through its canvas dock.

#include "../model/scenes.hpp"

#include <QFrame>
#include <QList>
#include <QPointer>

class CanvasDock;
class QDockWidget;
class QListWidget;
class QListWidgetItem;

class ScenesDock : public QFrame {
	Q_OBJECT

public:
	explicit ScenesDock(fiji::model::ScenesPort *port, QWidget *parent = nullptr);

signals:
	// The followed canvas changed (for the Transitions dock); `dock` is its canvas dock, null for others.
	void canvasFollowed(const QString &canvasUuid, CanvasDock *dock);
	void currentChanged();

public slots:
	void FinishedLoading();
	void UpdateCanvasFromDockList(QList<QDockWidget *> visible_canvas_docks);
	void MainSceneChanged();

private slots:
	void handleFocusChange(QWidget *old, QWidget *now);
	void handleTabifiedDockWidgetActivated(QDockWidget *dockWidget);

private:
	fiji::model::ScenesPort *port;
	QPointer<CanvasDock> canvasDock;
	QListWidget *sceneList;

	void ChangeSceneIndex(bool relative, int offset, int invalidIdx);
	void SwitchToCanvas(const QString &canvasUuid, CanvasDock *dock);
	void SwitchToMainCanvas();
	void ShowScenesContextMenu(QListWidgetItem *widget_item);
	void SetGridMode(bool checked);
	bool IsGridMode();
	void AddScene(QString duplicate = "", bool ask_name = true);
	void RemoveCurrentScene();
	void RenameCurrentScene(bool alsoGlobal);
	void UpdateCurrentScene();
	void UpdateLinkedScenes();
	QString uuidOf(QListWidgetItem *item) const;
};
