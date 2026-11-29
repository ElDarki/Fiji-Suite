#pragma once

// APP layer: builds a canvas dock: the canvas engine (obs::CanvasScenes), its preview with the canvas editor
// (app::CanvasPreview), the sources list's port following the edited scene, and the controller the view uses.

#include "../view/canvas-dock.hpp"
#include "../view/canvas-clone-dock.hpp"

struct obs_data;

namespace fiji::app {

// A Fiji canvas from its settings in the profile (takes the reference).
CanvasDock *makeCanvasDock(obs_data *settings, QWidget *parent);
// A named canvas without settings (the components canvas).
CanvasDock *makeCanvasDock(const QString &canvasName, QWidget *parent);
// A clone canvas from its settings in the profile (takes the reference).
CanvasCloneDock *makeCanvasCloneDock(obs_data *settings, QWidget *parent);

} // namespace fiji::app
