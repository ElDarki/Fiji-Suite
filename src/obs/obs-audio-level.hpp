#pragma once

// OBS adapter: AudioLevelPort over obs_volmeter. Header has no libobs.

#include "audio-level-port.hpp"

#include <QStringList>

namespace fiji::obs {

class ObsAudioLevels final : public AudioLevelPort {
public:
	std::unique_ptr<AudioLevelSubscription> listen(const std::string &name, std::function<void(double db)> onLevel) override;

	// The names of every OBS source that has audio, sorted (for the profile editor's picker). UI thread.
	static QStringList audioSourceNames();
};

} // namespace fiji::obs
