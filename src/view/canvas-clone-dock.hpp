#pragma once

// VIEW layer: a clone canvas's dock: its preview and the five source replacements, in a splitter whose layout is
// saved per mode. The clone is controller::CloneController (obs::CanvasClone behind it); the preview is a widget
// the app makes.

#include <QFrame>

#include <list>
#include <utility>
#include <vector>

class QComboBox;
class SwitchingSplitter;
struct obs_canvas;
struct obs_data;

namespace fiji::controller {
class CloneController;
}
namespace fiji::view {
class Projector;
}

class CanvasCloneDock : public QFrame {
	Q_OBJECT

public:
	CanvasCloneDock(fiji::controller::CloneController *clone, QWidget *preview, QWidget *parent = nullptr);
	~CanvasCloneDock() override;

	obs_canvas *GetCanvas() const;
	void UpdateSettings(obs_data *settings);
	uint32_t GetCanvasWidth();
	uint32_t GetCanvasHeight();
	void reset_live_state();
	void reset_build_state();
	void SetPanelVisible(const QString &panel_name, bool visible);

public slots:
	void LoadMode(QString mode);
	void SaveSettings(bool closing = false, QString mode = "");

private slots:
	void OpenPreviewProjector();

private:
	fiji::controller::CloneController *clone;
	QWidget *preview;
	SwitchingSplitter *canvas_split = nullptr;
	std::vector<std::pair<QComboBox *, QComboBox *>> replaceCombos;
	std::vector<fiji::view::Projector *> projectors;

	void FillCombos();
	void ShowReplacements();
	void DeleteProjector(fiji::view::Projector *projector);
	fiji::view::Projector *OpenProjector(int monitor);
};

extern std::list<CanvasCloneDock *> canvas_clone_docks;
