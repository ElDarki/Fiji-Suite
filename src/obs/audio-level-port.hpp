#pragma once

// OBS PORT: where a reactive image gets its voice level from. The real one listens to an OBS audio source through an
// obs_volmeter (obs-audio-level.cpp); a later provider (Discord voice activity, say) implements the same interface and
// the source does not change. No libobs here, so tests can fake it.
//
// The callback runs on the provider's own thread (OBS's audio thread for the real one): it must only store the value.

#include <functional>
#include <memory>
#include <string>

namespace fiji::obs {

// Keeps a listener alive; destroying it stops the callbacks and waits for any in flight.
class AudioLevelSubscription {
public:
	virtual ~AudioLevelSubscription() = default;
	// True when what it listens to is gone: removed, renamed, or replaced by another source of the same name. The
	// owner then drops it and listens again. Never called from the audio thread.
	virtual bool stale() const { return false; }
};

class AudioLevelPort {
public:
	virtual ~AudioLevelPort() = default;
	// Listens to the audio source called `name`; db is the loudest channel in dB (0 is full scale, very quiet is
	// far below -60). Returns null when there is no such source (yet): the caller retries later.
	virtual std::unique_ptr<AudioLevelSubscription> listen(const std::string &name,
							       std::function<void(double db)> onLevel) = 0;
};

} // namespace fiji::obs
