#pragma once

// APP: the "Fiji Canvas" source. It draws another canvas (the main one by default) inside any scene, so what an extra
// canvas shows can be placed on the main canvas and mixed with other sources. Settings are on the source's own
// Properties; OBS saves them with the scene collection.

namespace fiji::app {

// Registers the source type. Call once from obs_module_load, UI thread.
void registerCanvasView();

} // namespace fiji::app
