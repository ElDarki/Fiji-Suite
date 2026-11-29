#pragma once

// APP layer: a canvas dock's preview: an OBS display with the canvas editor (obs::CanvasEditor) drawing the
// edited scene and taking the mouse and keys, plus the program view studio mode shows. The right-click menu and
// removing the selected item are the view's: the preview asks for them with signals.

#include "obs-display-widget.hpp"

#include <memory>
#include <mutex>
#include <vector>

struct obs_scene_item;

class OBSEventFilter;

namespace fiji::obs {
class CanvasEditor;
class CanvasScenes;
} // namespace fiji::obs

namespace fiji::app {

class CanvasPreview : public ObsDisplayWidget {
	Q_OBJECT

public:
	CanvasPreview(obs::CanvasScenes &engine, QWidget *parent = nullptr);
	~CanvasPreview() override;

	// The program view (studio mode): an OBS display showing what the canvas outputs.
	QWidget *makeProgramView(QWidget *parent);
	// the items under the mouse, which the preview outlines (for the sources list)
	std::mutex *selectMutex();
	std::vector<obs_scene_item *> *hoveredItems();

public slots:
	void setPreviewEnabled(bool enabled);

signals:
	void contextMenuRequested();
	void deleteRequested();

private:
	obs::CanvasScenes &engine_;
	std::unique_ptr<obs::CanvasEditor> editor_;
	std::unique_ptr<OBSEventFilter> filter_;
	ObsDisplayWidget *program_ = nullptr;
};

} // namespace fiji::app
