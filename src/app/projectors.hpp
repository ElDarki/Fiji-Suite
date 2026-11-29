#pragma once

// APP layer: opens a view::Projector on an OBS canvas or source, and tells it when the source is renamed or
// removed. Canvas docks call it; the projector itself knows nothing of OBS.

#include "../view/projector.hpp"

#include <functional>

struct obs_canvas;
struct obs_source;

namespace fiji::app {

// `source` null: the canvas's program. `monitor` -1: a window.
view::Projector *openProjector(obs_canvas *canvas, obs_source *source, int monitor,
			       std::function<void(view::Projector *projector)> deleteProjector);

} // namespace fiji::app
