#pragma once

// APP: the "Fiji Reactive Image" source. An avatar that listens to an OBS audio source and shows an idle / talking /
// loud picture (or .gif), bouncing and glowing with the voice. Every setting is on the source's own Properties
// (OBS saves them with the scene collection); the settings struct is model::ReactionSettings, the voice level comes
// from an obs::AudioLevelPort and the states from state::ReactionStateMachine.

namespace fiji::app {

// Registers the source type. Call once from obs_module_load, UI thread.
void registerReactiveImage();

} // namespace fiji::app
