#include "obs-audio-level.hpp"

#include <obs.h>

#include <algorithm>
#include <limits>
#include <string>

namespace fiji::obs {

namespace {

class VolmeterSubscription final : public AudioLevelSubscription {
public:
	VolmeterSubscription(obs_source_t *source, std::string name, std::function<void(double)> onLevel)
		: source_(source), name_(std::move(name)), onLevel_(std::move(onLevel))
	{
		meter_ = obs_volmeter_create(OBS_FADER_LOG);
		obs_volmeter_attach_source(meter_, source_);
		obs_volmeter_add_callback(meter_, &VolmeterSubscription::updated, this);
	}

	// Order matters: the callback runs on OBS's audio thread and calls onLevel_, which points into the reactive
	// image. Removing the callback first (it waits for one in flight), then detaching and destroying the meter,
	// guarantees nothing calls into the image once this returns, so the image may be freed right after.
	~VolmeterSubscription() override
	{
		obs_volmeter_remove_callback(meter_, &VolmeterSubscription::updated, this);
		obs_volmeter_detach_source(meter_);
		obs_volmeter_destroy(meter_);
		obs_source_release(source_);
	}

	bool stale() const override
	{
		if (obs_source_removed(source_)) {
			return true;
		}
		obs_source_t *current = obs_get_source_by_name(name_.c_str()); // null when nothing has that name
		const bool same = current == source_;
		obs_source_release(current);
		return !same;
	}

private:
	static void updated(void *param, const float magnitude[MAX_AUDIO_CHANNELS], const float[MAX_AUDIO_CHANNELS],
			    const float[MAX_AUDIO_CHANNELS])
	{
		auto *self = static_cast<VolmeterSubscription *>(param);
		int channels = obs_volmeter_get_nr_channels(self->meter_);
		channels = std::min(std::max(channels, 1), static_cast<int>(MAX_AUDIO_CHANNELS));
		float loudest = -std::numeric_limits<float>::infinity();
		for (int i = 0; i < channels; ++i) {
			loudest = std::max(loudest, magnitude[i]);
		}
		self->onLevel_(static_cast<double>(loudest));
	}

	obs_source_t *source_;
	std::string name_;
	obs_volmeter_t *meter_ = nullptr;
	std::function<void(double)> onLevel_;
};

bool collectAudio(void *param, obs_source_t *source)
{
	if ((obs_source_get_output_flags(source) & OBS_SOURCE_AUDIO) != 0) {
		static_cast<QStringList *>(param)->append(QString::fromUtf8(obs_source_get_name(source)));
	}
	return true;
}

} // namespace

std::unique_ptr<AudioLevelSubscription> ObsAudioLevels::listen(const std::string &name,
							       std::function<void(double db)> onLevel)
{
	if (name.empty()) {
		return nullptr;
	}
	obs_source_t *source = obs_get_source_by_name(name.c_str()); // holds a reference, released by the subscription
	if (!source) {
		return nullptr;
	}
	return std::make_unique<VolmeterSubscription>(source, name, std::move(onLevel));
}

QStringList ObsAudioLevels::audioSourceNames()
{
	QStringList names;
	obs_enum_sources(collectAudio, &names);
	names.sort(Qt::CaseInsensitive);
	return names;
}

} // namespace fiji::obs
