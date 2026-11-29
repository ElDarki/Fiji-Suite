#include "output-entry.hpp"

#include "output-runner.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <obs.hpp>

#include <QMetaObject>

#include <string>

// The plugin's events (src/app/obs-websocket.cpp) and the canvas colours (src/app/plugin.cpp).
void fiji_emit_event(const char *event, obs_data_t *data);
bool fiji_events_wanted();
long long fiji_canvas_color(const char *canvas_name);

namespace fiji::obs {

namespace {

void call(obs_output_t *output, const char *what, const char *chapter = nullptr)
{
	if (!output) {
		return;
	}
	calldata_t cd = {0};
	if (chapter) {
		calldata_set_string(&cd, "chapter_name", chapter);
	}
	proc_handler_call(obs_output_get_proc_handler(output), what, &cd);
	calldata_free(&cd);
}

} // namespace

OutputEntry::OutputEntry(obs_data_t *settings, QObject *parent)
	: QObject(parent),
	  settings_(settings),
	  runner_(new OutputRunner(this))
{
	obs_data_addref(settings_);
	connect(runner_, &OutputRunner::started, this, &OutputEntry::started);
	connect(runner_, &OutputRunner::stopped, this, [this](const QString &lastError, long long code, bool hadOutput) {
		emit stopped();
		if (hadOutput) {
			emitEvent("stop_output", lastError, code);
		}
	});
	connect(runner_, &OutputRunner::reconnecting, this, [this] { emitEvent("output_reconnecting"); });
	connect(runner_, &OutputRunner::reconnected, this, [this] { emitEvent("output_reconnected"); });
	connect(runner_, &OutputRunner::replaySaved, this, [this] {
		startTime_ = QDateTime::currentDateTime();
		proc_handler_t *ph = runner_->output() ? obs_output_get_proc_handler(runner_->output()) : nullptr;
		if (ph) {
			QString path;
			calldata_t cd = {0};
			if (proc_handler_call(ph, "get_last_replay", &cd)) {
				if (const char *p = calldata_string(&cd, "path")) {
					path = QString::fromUtf8(p);
				}
			}
			calldata_free(&cd);
			if (!path.isEmpty()) {
				if (auto main_window = static_cast<QObject *>(obs_frontend_get_main_window())) {
					QMetaObject::invokeMethod(main_window, "RecordingFileChanged", Q_ARG(QString, path));
				}
			}
		}
		emit replaySaved();
	});
	registerHotkeys();
}

OutputEntry::~OutputEntry()
{
	unregisterHotkeys();
	runner_->release();
	obs_data_release(settings_);
}

QString OutputEntry::name() const
{
	return QString::fromUtf8(obs_data_get_string(settings_, "name"));
}

model::OutputInfo OutputEntry::info() const
{
	model::OutputInfo info;
	info.name = name();
	const char *type = obs_data_get_string(settings_, "type");
	info.type = type[0] ? QString::fromUtf8(type) : QStringLiteral("stream");
	info.canvas = QString::fromUtf8(obs_data_get_string(settings_, "canvas"));
	info.group = QString::fromUtf8(obs_data_get_string(settings_, "group")).trimmed();
	info.server = QString::fromUtf8(obs_data_get_string(settings_, "stream_server"));
	info.saveFile = obs_data_get_bool(settings_, "save_file");
	OBSDataArrayAutoRelease encoders = obs_data_get_array(settings_, "video_encoders");
	const size_t count = obs_data_array_count(encoders);
	for (size_t i = 0; i < count; i++) {
		if (OBSDataAutoRelease item = obs_data_array_item(encoders, i)) {
			info.encoderCanvases.append(QString::fromUtf8(obs_data_get_string(item, "canvas")));
		}
	}
	if (!info.canvas.isEmpty()) {
		info.canvasColor = fiji_canvas_color(info.canvas.toUtf8().constData());
	}
	return info;
}

void OutputEntry::updateSettings(obs_data_t *settings)
{
	obs_data_addref(settings);
	obs_data_release(settings_);
	settings_ = settings;
}

void OutputEntry::setGroup(const QString &group)
{
	obs_data_set_string(settings_, "group", group.toUtf8().constData());
}

bool OutputEntry::start()
{
	if (!runner_->start(settings_)) {
		return false;
	}
	emitEvent("start_output");
	return true;
}

QString OutputEntry::problem() const
{
	return runner_->problem();
}

bool OutputEntry::start(std::function<void()> onLive)
{
	if (runner_->active()) {
		onLive();
		return true;
	}
	runner_->setOnStarted(onLive);
	const bool starting = start();
	if (!starting) {
		runner_->setOnStarted(nullptr);
	}
	return starting;
}

void OutputEntry::stop()
{
	runner_->stop();
}

void OutputEntry::stopSoon()
{
	blog(LOG_INFO, "[Fiji Suite] stop %s output clicked '%s'", obs_data_get_string(settings_, "type"),
	     obs_data_get_string(settings_, "name"));
	if (obs_output_t *output = runner_->output()) {
		obs_queue_task(OBS_TASK_GRAPHICS, [](void *param) { obs_output_stop(static_cast<obs_output_t *>(param)); },
			       output, false);
	}
}

void OutputEntry::saveReplay()
{
	call(runner_->output(), "save");
}

bool OutputEntry::addChapter(const QString &name)
{
	obs_output_t *output = runner_->output();
	if (!output) {
		return false;
	}
	calldata cd;
	calldata_init(&cd);
	calldata_set_string(&cd, "chapter_name", name.toUtf8().constData());
	const bool result = proc_handler_call(obs_output_get_proc_handler(output), "add_chapter", &cd);
	calldata_free(&cd);
	return result;
}

bool OutputEntry::active() const
{
	return runner_->active();
}

bool OutputEntry::reconnecting() const
{
	return runner_->output() && obs_output_reconnecting(runner_->output());
}

quint64 OutputEntry::totalBytes() const
{
	return runner_->output() ? obs_output_get_total_bytes(runner_->output()) : 0;
}

int OutputEntry::totalFrames() const
{
	return runner_->output() ? obs_output_get_total_frames(runner_->output()) : 0;
}

int OutputEntry::droppedFrames() const
{
	return runner_->output() ? obs_output_get_frames_dropped(runner_->output()) : 0;
}

// The plugin's events about this output (obs-websocket, the deck pages, the core's state machines).
void OutputEntry::emitEvent(const char *event, const QString &lastError, long long code)
{
	if (!fiji_events_wanted()) {
		return;
	}
	OBSDataAutoRelease d = obs_data_create();
	obs_data_set_string(d, "output", name().toUtf8().constData());
	if (!lastError.isEmpty()) {
		obs_data_set_string(d, "last_error", lastError.toUtf8().constData());
	}
	if (strcmp(event, "stop_output") == 0) {
		obs_data_set_int(d, "code", code);
	}
	const QString canvas = runner_->virtualCamCanvas();
	if (strcmp(event, "start_output") == 0 && !canvas.isEmpty()) {
		obs_data_set_string(d, "canvas", canvas.toUtf8().constData());
	}
	fiji_emit_event(event, d);
}

// ---- hotkeys ------------------------------------------------------------------------------------------------
void OutputEntry::registerHotkeys()
{
	const std::string n = obs_data_get_string(settings_, "name");
	const char *type = obs_data_get_string(settings_, "type");
	auto text = [](const char *key) { return std::string(obs_frontend_get_locale_string(key)); };

	if (strcmp(type, "record") == 0) {
		split_ = obs_hotkey_register_frontend(
			("FijiSuiteSplit" + n).c_str(), (text("Basic.Main.SplitFile") + " " + n).c_str(),
			[](void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed) {
				if (pressed) {
					call(static_cast<OutputEntry *>(data)->runner_->output(), "split");
				}
			},
			this);
		chapter_ = obs_hotkey_register_frontend(
			("FijiSuiteChapter" + n).c_str(), (text("Basic.Main.AddChapterMarker") + " " + n).c_str(),
			[](void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed) {
				if (pressed) {
					call(static_cast<OutputEntry *>(data)->runner_->output(), "add_chapter");
				}
			},
			this);
		pause_ = obs_hotkey_pair_register_frontend(
			("FijiSuitePause" + n).c_str(), (text("Basic.Main.PauseRecording") + " " + n).c_str(),
			("FijiSuiteUnpause" + n).c_str(), (text("Basic.Main.UnpauseRecording") + " " + n).c_str(),
			[](void *data, obs_hotkey_pair_id, obs_hotkey_t *, bool pressed) {
				obs_output_t *output = static_cast<OutputEntry *>(data)->runner_->output();
				return pressed && output && !obs_output_paused(output) && obs_output_pause(output, true);
			},
			[](void *data, obs_hotkey_pair_id, obs_hotkey_t *, bool pressed) {
				obs_output_t *output = static_cast<OutputEntry *>(data)->runner_->output();
				return pressed && output && obs_output_paused(output) && obs_output_pause(output, false);
			},
			this, this);
		OBSDataArrayAutoRelease splitKeys = obs_data_get_array(settings_, "split_hotkey");
		obs_hotkey_load(split_, splitKeys);
		OBSDataArrayAutoRelease chapterKeys = obs_data_get_array(settings_, "chapter_hotkey");
		obs_hotkey_load(chapter_, chapterKeys);
		OBSDataArrayAutoRelease pauseKeys = obs_data_get_array(settings_, "pause_hotkey");
		OBSDataArrayAutoRelease unpauseKeys = obs_data_get_array(settings_, "unpause_hotkey");
		obs_hotkey_pair_load(pause_, pauseKeys, unpauseKeys);
	} else if (strcmp(type, "backtrack") == 0) {
		save_ = obs_hotkey_register_frontend(
			("FijiSuiteSaveBacktrack" + n).c_str(), (std::string(obs_module_text("SaveBacktrack")) + " " + n).c_str(),
			[](void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed) {
				if (pressed) {
					auto self = static_cast<OutputEntry *>(data);
					QMetaObject::invokeMethod(self, [self] { self->saveReplay(); });
				}
			},
			this);
		OBSDataArrayAutoRelease saveKeys = obs_data_get_array(settings_, "extra_hotkey");
		obs_hotkey_load(save_, saveKeys);
	}
	startStop_ = obs_hotkey_pair_register_frontend(
		("FijiSuiteStartOutput" + n).c_str(), (std::string(obs_module_text("StartHotkey")) + " " + n).c_str(),
		("FijiSuiteStopOutput" + n).c_str(), (std::string(obs_module_text("StopHotkey")) + " " + n).c_str(),
		[](void *data, obs_hotkey_pair_id, obs_hotkey_t *, bool pressed) {
			auto self = static_cast<OutputEntry *>(data);
			if (!pressed || self->runner_->active()) {
				return false;
			}
			QMetaObject::invokeMethod(self, [self] { emit self->startPressed(); });
			return true;
		},
		[](void *data, obs_hotkey_pair_id, obs_hotkey_t *, bool pressed) {
			auto self = static_cast<OutputEntry *>(data);
			if (!pressed || !self->runner_->active()) {
				return false;
			}
			QMetaObject::invokeMethod(self, [self] { emit self->stopPressed(); });
			return true;
		},
		this, this);
	{
		OBSDataArrayAutoRelease start = obs_data_get_array(settings_, "start_hotkey");
		OBSDataArrayAutoRelease stop = obs_data_get_array(settings_, "stop_hotkey");
		obs_hotkey_pair_load(startStop_, start, stop);
	}
}

void OutputEntry::unregisterHotkeys()
{
	if (startStop_ != OBS_INVALID_HOTKEY_PAIR_ID) {
		obs_hotkey_pair_unregister(startStop_);
	}
	if (pause_ != OBS_INVALID_HOTKEY_PAIR_ID) {
		obs_hotkey_pair_unregister(pause_);
	}
	if (save_ != OBS_INVALID_HOTKEY_ID) {
		obs_hotkey_unregister(save_);
	}
	if (split_ != OBS_INVALID_HOTKEY_ID) {
		obs_hotkey_unregister(split_);
	}
	if (chapter_ != OBS_INVALID_HOTKEY_ID) {
		obs_hotkey_unregister(chapter_);
	}
}

void OutputEntry::saveHotkeys()
{
	auto savePair = [this](size_t id, const char *first, const char *second) {
		if (id == OBS_INVALID_HOTKEY_PAIR_ID) {
			return;
		}
		obs_data_array_t *a = nullptr;
		obs_data_array_t *b = nullptr;
		obs_hotkey_pair_save(id, &a, &b);
		obs_data_set_array(settings_, first, a);
		obs_data_set_array(settings_, second, b);
		obs_data_array_release(a);
		obs_data_array_release(b);
	};
	auto saveOne = [this](size_t id, const char *key) {
		if (id == OBS_INVALID_HOTKEY_ID) {
			return;
		}
		obs_data_array_t *a = obs_hotkey_save(id);
		obs_data_set_array(settings_, key, a);
		obs_data_array_release(a);
	};
	savePair(startStop_, "start_hotkey", "stop_hotkey");
	savePair(pause_, "pause_hotkey", "unpause_hotkey");
	saveOne(save_, "extra_hotkey");
	saveOne(split_, "split_hotkey");
	saveOne(chapter_, "chapter_hotkey");
}

} // namespace fiji::obs
