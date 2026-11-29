#include "output-catalog.hpp"

#include "output-entry.hpp"

#include <obs-module.h>
#include <obs.hpp>

#include <QJsonObject>
#include <QMetaObject>

#include <algorithm>
#include <string>

obs_data_t *fiji_profile_config();

namespace fiji::obs {

OutputCatalog::OutputCatalog(QObject *parent) : QObject(parent) {}

OutputCatalog::~OutputCatalog()
{
	clear();
}

void OutputCatalog::clear()
{
	for (auto entry : entries_) {
		delete entry;
	}
	entries_.clear();
}

OutputEntry *OutputCatalog::find(const QString &name) const
{
	for (auto entry : entries_) {
		if (entry->name() == name) {
			return entry;
		}
	}
	return nullptr;
}

void OutputCatalog::load()
{
	obs_data_t *config = fiji_profile_config();
	if (!config) {
		return;
	}
	shown_.stream = obs_data_get_bool(config, "main_stream_output_show");
	shown_.record = obs_data_get_bool(config, "main_record_output_show");
	shown_.backtrack = obs_data_get_bool(config, "main_backtrack_output_show");
	shown_.virtualCam = obs_data_get_bool(config, "main_virtual_cam_output_show");

	OBSDataArrayAutoRelease outputs = obs_data_get_array(config, "outputs");
	const size_t count = obs_data_array_count(outputs);
	std::vector<OutputEntry *> ordered;
	for (size_t i = 0; i < count; i++) {
		OBSDataAutoRelease data = obs_data_array_item(outputs, i);
		const QString name = QString::fromUtf8(obs_data_get_string(data, "name"));
		auto it = std::find_if(entries_.begin(), entries_.end(), [&name](OutputEntry *e) { return e->name() == name; });
		if (it != entries_.end()) {
			(*it)->updateSettings(data);
			ordered.push_back(*it);
			entries_.erase(it);
		} else {
			ordered.push_back(new OutputEntry(data, this));
		}
	}
	for (auto gone : entries_) {
		delete gone;
	}
	entries_ = ordered;
	emit changed();
}

void OutputCatalog::saveHotkeys()
{
	for (auto entry : entries_) {
		entry->saveHotkeys();
	}
}

QJsonArray OutputCatalog::outputsJson() const
{
	QJsonArray list;
	for (auto entry : entries_) {
		const auto info = entry->info();
		list.append(QJsonObject{{"name", info.name},
					{"type", info.type},
					{"canvas", info.canvas},
					{"group", info.group},
					{"active", entry->active()},
					{"reconnecting", entry->reconnecting()},
					{"total_frames", entry->totalFrames()},
					{"dropped_frames", entry->droppedFrames()},
					{"total_bytes", qint64(entry->totalBytes())}});
	}
	return list;
}

// ---- the dock's hotkeys -------------------------------------------------------------------------------------
struct OutputHotkeys::Group {
	OutputHotkeys *owner;
	QString name;
	obs_hotkey_pair_id hotkey = OBS_INVALID_HOTKEY_PAIR_ID;
};

OutputHotkeys::OutputHotkeys(QObject *parent) : QObject(parent)
{
	startStop_ = obs_hotkey_pair_register_frontend(
		"FijiSuiteStartAllOutputs", obs_module_text("StartAllOutputs"), "FijiSuiteStopAllOutputs",
		obs_module_text("StopAllOutputs"),
		[](void *data, obs_hotkey_pair_id, obs_hotkey_t *, bool pressed) {
			if (!pressed) {
				return false;
			}
			auto self = static_cast<OutputHotkeys *>(data);
			QMetaObject::invokeMethod(self, [self] { emit self->startAll(false, false); });
			return true;
		},
		[](void *data, obs_hotkey_pair_id, obs_hotkey_t *, bool pressed) {
			if (!pressed) {
				return false;
			}
			auto self = static_cast<OutputHotkeys *>(data);
			QMetaObject::invokeMethod(self, [self] { emit self->stopAll(false, false); });
			return true;
		},
		this, this);
	startStreams_ = obs_hotkey_register_frontend(
		"FijiSuiteStartAllStreams", obs_module_text("StartAllStreams"),
		[](void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed) {
			if (pressed) {
				auto self = static_cast<OutputHotkeys *>(data);
				QMetaObject::invokeMethod(self, [self] { emit self->startAll(true, false); });
			}
		},
		this);
	startRecordings_ = obs_hotkey_register_frontend(
		"FijiSuiteStartAllRecordings", obs_module_text("StartAllRecordings"),
		[](void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed) {
			if (pressed) {
				auto self = static_cast<OutputHotkeys *>(data);
				QMetaObject::invokeMethod(self, [self] { emit self->startAll(false, true); });
			}
		},
		this);
}

OutputHotkeys::~OutputHotkeys()
{
	clearGroups();
	obs_hotkey_pair_unregister(startStop_);
	obs_hotkey_unregister(startStreams_);
	obs_hotkey_unregister(startRecordings_);
}

void OutputHotkeys::load()
{
	obs_data_t *config = fiji_profile_config();
	if (!config) {
		return;
	}
	OBSDataArrayAutoRelease start = obs_data_get_array(config, "start_all_outputs_hotkey");
	OBSDataArrayAutoRelease stop = obs_data_get_array(config, "stop_all_outputs_hotkey");
	obs_hotkey_pair_load(startStop_, start, stop);
	OBSDataArrayAutoRelease streams = obs_data_get_array(config, "start_all_streams_hotkey");
	obs_hotkey_load(startStreams_, streams);
	OBSDataArrayAutoRelease recordings = obs_data_get_array(config, "start_all_recordings_hotkey");
	obs_hotkey_load(startRecordings_, recordings);
}

void OutputHotkeys::save()
{
	obs_data_t *config = fiji_profile_config();
	if (!config) {
		return;
	}
	saveGroups();
	obs_data_array_t *start = nullptr;
	obs_data_array_t *stop = nullptr;
	obs_hotkey_pair_save(startStop_, &start, &stop);
	obs_data_set_array(config, "start_all_outputs_hotkey", start);
	obs_data_set_array(config, "stop_all_outputs_hotkey", stop);
	obs_data_array_release(start);
	obs_data_array_release(stop);
	OBSDataArrayAutoRelease streams = obs_hotkey_save(startStreams_);
	obs_data_set_array(config, "start_all_streams_hotkey", streams);
	OBSDataArrayAutoRelease recordings = obs_hotkey_save(startRecordings_);
	obs_data_set_array(config, "start_all_recordings_hotkey", recordings);
}

void OutputHotkeys::saveGroups()
{
	obs_data_t *config = fiji_profile_config();
	if (!config || groups_.empty()) {
		return;
	}
	OBSDataAutoRelease hotkeys = obs_data_get_obj(config, "group_hotkeys");
	if (!hotkeys) {
		hotkeys = obs_data_create();
		obs_data_set_obj(config, "group_hotkeys", hotkeys);
	}
	for (auto g : groups_) {
		obs_data_array_t *start = nullptr;
		obs_data_array_t *stop = nullptr;
		obs_hotkey_pair_save(g->hotkey, &start, &stop);
		OBSDataAutoRelease h = obs_data_create();
		obs_data_set_array(h, "start", start);
		obs_data_set_array(h, "stop", stop);
		obs_data_set_obj(hotkeys, g->name.toUtf8().constData(), h);
		obs_data_array_release(start);
		obs_data_array_release(stop);
	}
}

void OutputHotkeys::clearGroups()
{
	for (auto g : groups_) {
		obs_hotkey_pair_unregister(g->hotkey);
		delete g;
	}
	groups_.clear();
}

void OutputHotkeys::setGroups(const QStringList &groups)
{
	saveGroups();
	clearGroups();
	obs_data_t *config = fiji_profile_config();
	OBSDataAutoRelease hotkeys = config ? obs_data_get_obj(config, "group_hotkeys") : nullptr;
	for (const auto &name : groups) {
		auto g = new Group{this, name};
		groups_.push_back(g);
		const std::string n = name.toUtf8().constData();
		const std::string startText = QString::fromUtf8(obs_module_text("StartGroup")).arg(name).toUtf8().constData();
		const std::string stopText = QString::fromUtf8(obs_module_text("StopGroup")).arg(name).toUtf8().constData();
		g->hotkey = obs_hotkey_pair_register_frontend(
			("FijiSuiteStartGroup" + n).c_str(), startText.c_str(), ("FijiSuiteStopGroup" + n).c_str(), stopText.c_str(),
			[](void *data, obs_hotkey_pair_id, obs_hotkey_t *, bool pressed) {
				if (!pressed) {
					return false;
				}
				auto g = static_cast<Group *>(data);
				const QString group = g->name;
				auto owner = g->owner;
				QMetaObject::invokeMethod(owner, [owner, group] { emit owner->startGroup(group); });
				return true;
			},
			[](void *data, obs_hotkey_pair_id, obs_hotkey_t *, bool pressed) {
				if (!pressed) {
					return false;
				}
				auto g = static_cast<Group *>(data);
				const QString group = g->name;
				auto owner = g->owner;
				QMetaObject::invokeMethod(owner, [owner, group] { emit owner->stopGroup(group); });
				return true;
			},
			g, g);
		OBSDataAutoRelease h = hotkeys ? obs_data_get_obj(hotkeys, n.c_str()) : nullptr;
		if (h) {
			OBSDataArrayAutoRelease startKeys = obs_data_get_array(h, "start");
			OBSDataArrayAutoRelease stopKeys = obs_data_get_array(h, "stop");
			obs_hotkey_pair_load(g->hotkey, startKeys, stopKeys);
		}
	}
}

} // namespace fiji::obs
