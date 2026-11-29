#include "main-outputs.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <obs.hpp>

#include <QMetaObject>

#include <map>
#include <string>

// The profile's settings (src/app/plugin.cpp).
obs_data_t *fiji_profile_config();

namespace fiji::obs {

namespace {
const char *const kWhat[] = {"stream", "recording", "replay buffer", "virtual camera"};

void onFrontendEvent(enum obs_frontend_event event, void *data)
{
	static_cast<MainOutputs *>(data)->handleFrontendEvent(int(event));
}
} // namespace

MainOutputs::MainOutputs(QObject *parent) : QObject(parent)
{
	obs_frontend_add_event_callback(onFrontendEvent, this);
}

MainOutputs::~MainOutputs()
{
	obs_frontend_remove_event_callback(onFrontendEvent, this);
}

bool MainOutputs::active(Kind kind) const
{
	switch (kind) {
	case Stream:
		return obs_frontend_streaming_active();
	case Record:
		return obs_frontend_recording_active();
	case Backtrack:
		return obs_frontend_replay_buffer_active();
	case VirtualCam:
		return obs_frontend_virtualcam_active();
	}
	return false;
}

void MainOutputs::start(Kind kind)
{
	switch (kind) {
	case Stream:
		obs_frontend_streaming_start();
		break;
	case Record:
		obs_frontend_recording_start();
		break;
	case Backtrack:
		obs_frontend_replay_buffer_start();
		break;
	case VirtualCam:
		obs_frontend_start_virtualcam();
		break;
	}
}

void MainOutputs::stop(Kind kind)
{
	switch (kind) {
	case Stream:
		obs_frontend_streaming_stop();
		break;
	case Record:
		obs_frontend_recording_stop();
		break;
	case Backtrack:
		obs_frontend_replay_buffer_stop();
		break;
	case VirtualCam:
		obs_frontend_stop_virtualcam();
		break;
	}
}

void MainOutputs::saveReplay()
{
	obs_frontend_replay_buffer_save();
	startTimes_[Backtrack] = QDateTime::currentDateTime();
}

void MainOutputs::toggleRecording()
{
	if (auto main_window = static_cast<QObject *>(obs_frontend_get_main_window())) {
		QMetaObject::invokeMethod(main_window, "RecordActionTriggered");
	}
}

bool MainOutputs::start(Kind kind, std::function<void()> onLive)
{
	if (active(kind)) {
		blog(LOG_INFO, "[Fiji Suite] Skipped starting main %s, already active", kWhat[kind]);
		onLive();
		return true;
	}
	onLive_[kind] = onLive;
	start(kind);
	if (kind == Stream) {
		return true;
	}
	// recording, replay buffer and virtual camera may have no output at all (not set up): then nothing waits
	OBSOutputAutoRelease output = kind == Record      ? obs_frontend_get_recording_output()
				      : kind == Backtrack ? obs_frontend_get_replay_buffer_output()
							  : obs_frontend_get_virtualcam_output();
	if (!output) {
		blog(LOG_INFO, "[Fiji Suite] No main %s output found", kWhat[kind]);
		onLive_[kind] = nullptr;
		onLive();
	}
	return true;
}

QString MainOutputs::platformUrl() const
{
	auto service = obs_frontend_get_streaming_service();
	return QString::fromUtf8(service ? obs_service_get_connect_info(service, OBS_SERVICE_CONNECT_INFO_SERVER_URL) : "");
}

void MainOutputs::live(Kind kind)
{
	if (onLive_[kind]) {
		blog(LOG_INFO, "[Fiji Suite] Main %s started or stopped, starting next output", kWhat[kind]);
		auto next = std::move(onLive_[kind]);
		onLive_[kind] = nullptr;
		next();
	}
}

void MainOutputs::handleFrontendEvent(int event)
{
	auto self = this;
	switch (static_cast<obs_frontend_event>(event)) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
		self->ready_ = true;
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		self->ready_ = false;
		self->exiting_ = true;
		break;
	case OBS_FRONTEND_EVENT_STREAMING_STARTED:
	case OBS_FRONTEND_EVENT_STREAMING_STOPPED:
		self->live(Stream);
		break;
	case OBS_FRONTEND_EVENT_RECORDING_STARTED:
	case OBS_FRONTEND_EVENT_RECORDING_STOPPED:
		self->live(Record);
		break;
	case OBS_FRONTEND_EVENT_REPLAY_BUFFER_STARTED:
	case OBS_FRONTEND_EVENT_REPLAY_BUFFER_STOPPED:
		self->live(Backtrack);
		break;
	case OBS_FRONTEND_EVENT_VIRTUALCAM_STARTED:
	case OBS_FRONTEND_EVENT_VIRTUALCAM_STOPPED:
		self->live(VirtualCam);
		break;
	default:
		break;
	}
}

void MainOutputs::statusChanged(Kind kind, bool isActive)
{
	if (isActive) {
		startTimes_[kind] = QDateTime::currentDateTime();
	}
	emit changed(kind, isActive);
	if (kind != Stream || !isActive) {
		return;
	}
	obs_data_t *config = fiji_profile_config();
	if (!config) {
		return;
	}
	// The stream's video encoders, described for the settings ("Main 1920x1080 60fps 6000Kbps"), and its canvases.
	std::map<video_t *, std::string> canvasNames;
	obs_enum_canvases(
		[](void *param, obs_canvas_t *c) {
			if (auto v = obs_canvas_get_video(c)) {
				(*static_cast<std::map<video_t *, std::string> *>(param))[v] = obs_canvas_get_name(c);
			}
			return true;
		},
		&canvasNames);
	obs_video_info ovi = {0};
	obs_get_video_info(&ovi);
	const double fps = ovi.fps_den > 0 ? double(ovi.fps_num) / double(ovi.fps_den) : 0.0;
	OBSOutputAutoRelease output = obs_frontend_get_streaming_output();
	QStringList canvases;
	bool found = false;
	for (int i = 0; i < MAX_OUTPUT_VIDEO_ENCODERS; i++) {
		auto encoder = obs_output_get_video_encoder2(output, i);
		const QByteArray settingName = (QStringLiteral("video_encoder_description") + QString::number(i)).toUtf8();
		if (encoder) {
			found = true;
			QString description;
			auto f = canvasNames.find(obs_encoder_parent_video(encoder));
			if (f != canvasNames.end()) {
				description = QString::fromUtf8(f->second.c_str());
				if (!canvases.contains(description)) {
					canvases.append(description);
				}
			}
			if (!description.isEmpty()) {
				description += QStringLiteral(" ");
			}
			description += QString::number(obs_encoder_get_width(encoder)) + "x" + QString::number(obs_encoder_get_height(encoder));
			const auto divisor = obs_encoder_get_frame_rate_divisor(encoder);
			if (divisor > 0) {
				description += QStringLiteral(" ") + QString::number(fps / divisor, 'g', 4) + QStringLiteral("fps");
			}
			OBSDataAutoRelease settings = obs_encoder_get_settings(encoder);
			const auto bitrate = settings ? obs_data_get_int(settings, "bitrate") : 0;
			if (bitrate > 0) {
				description += QStringLiteral(" ") + QString::number(bitrate) + QStringLiteral("Kbps");
			}
			obs_data_set_string(config, settingName.constData(), description.toUtf8().constData());
		} else if (found && obs_data_has_user_value(config, settingName.constData())) {
			obs_data_unset_user_value(config, settingName.constData());
		}
	}
	emit streamCanvases(canvases);
}

QList<model::OutputState> MainOutputs::states(const bool shown[4]) const
{
	QList<model::OutputState> states;
	if (!ready_ || exiting_) {
		return states;
	}
	const char *const types[] = {"stream", "record", "backtrack", "virtual_cam"};
	const char *const labels[] = {"Stream", "Record", "Backtrack", "VirtualCamera"};
	for (int k = 0; k < 4; k++) {
		OBSOutputAutoRelease o = k == Stream    ? obs_frontend_get_streaming_output()
					 : k == Record    ? obs_frontend_get_recording_output()
					 : k == Backtrack ? obs_frontend_get_replay_buffer_output()
							  : obs_frontend_get_virtualcam_output();
		if (!shown[k]) {
			continue;
		}
		model::OutputState s;
		s.name = QString::fromUtf8(obs_module_text(labels[k]));
		s.type = QString::fromUtf8(types[k]);
		s.main = true;
		s.startTime = startTimes_[k];
		s.active = o && obs_output_active(o);
		s.reconnecting = o && obs_output_reconnecting(o);
		s.totalBytes = o ? obs_output_get_total_bytes(o) : 0;
		s.totalFrames = o ? obs_output_get_total_frames(o) : 0;
		s.droppedFrames = o ? obs_output_get_frames_dropped(o) : 0;
		if (k == Stream) {
			s.server = platformUrl();
		}
		states.append(s);
	}
	return states;
}

} // namespace fiji::obs
