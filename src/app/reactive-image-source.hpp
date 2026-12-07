#pragma once

// APP: the "Fiji Reactive Image" source. An avatar that listens to an OBS audio source and shows the idle / talking /
// loud picture (or .gif) of a reaction profile, bouncing and glowing with the voice. The profiles come from
// model::ReactionProfiles; the voice level from an obs::AudioLevelPort; the states from state::ReactionStateMachine.

#include <QList>
#include <QString>

#include "../model/reaction-profile.hpp"

namespace fiji::app {

// Registers the source type. Call once from obs_module_load, UI thread.
void registerReactiveImage();
// Hands the sources a copy of the profiles (UI thread, before refreshReactiveImages and whenever they change).
void setReactionProfiles(const QList<model::ReactionProfile> &profiles);
// The profiles changed: every reactive image picks up its profile again (UI thread).
void refreshReactiveImages();
// Pins every image that uses this profile to a state (0 idle, 1 talking, 2 loud), or hands it back to the voice (-1).
void setReactionPreview(const QString &profileId, int state);

} // namespace fiji::app
