#include "outputs-controller.hpp"

#include "../model/output-sequence.hpp"
#include "../obs/frontend-settings.hpp"
#include "../obs/main-outputs.hpp"
#include "../obs/output-catalog.hpp"
#include "../obs/output-entry.hpp"

namespace fiji::controller {

namespace {
obs::MainOutputs::Kind kindOf(OutputsController::Main main)
{
	return obs::MainOutputs::Kind(int(main));
}
} // namespace

OutputsController::OutputsController(obs::OutputCatalog &catalog, obs::MainOutputs &main, obs::OutputHotkeys &hotkeys,
				     QObject *parent)
	: QObject(parent),
	  catalog_(catalog),
	  main_(main),
	  hotkeys_(hotkeys)
{
	connect(&catalog_, &obs::OutputCatalog::changed, this, [this] {
		watchEntries();
		hotkeys_.setGroups(groups());
		emit listChanged();
	});
	connect(&main_, &obs::MainOutputs::changed, this,
		[this](obs::MainOutputs::Kind kind, bool active) { emit mainChanged(int(kind), active); });
	connect(&main_, &obs::MainOutputs::streamCanvases, this, &OutputsController::streamCanvases);
	connect(&hotkeys_, &obs::OutputHotkeys::startAll, this, &OutputsController::startAllPressed);
	connect(&hotkeys_, &obs::OutputHotkeys::stopAll, this, &OutputsController::stopAllPressed);
	connect(&hotkeys_, &obs::OutputHotkeys::startGroup, this, &OutputsController::startGroupPressed);
	connect(&hotkeys_, &obs::OutputHotkeys::stopGroup, this, &OutputsController::stopGroupPressed);
}

void OutputsController::watchEntries()
{
	for (auto entry : catalog_.entries()) {
		disconnect(entry, nullptr, this, nullptr);
		const QString name = entry->name();
		connect(entry, &obs::OutputEntry::startPressed, this, [this, name] { emit startPressed(name); });
		connect(entry, &obs::OutputEntry::stopPressed, this, [this, name] { emit stopPressed(name); });
	}
}

void OutputsController::load()
{
	catalog_.load();
	hotkeys_.load();
}

void OutputsController::save()
{
	hotkeys_.save();
	catalog_.saveHotkeys();
}

void OutputsController::poll()
{
	for (auto entry : catalog_.entries()) {
		const QString name = entry->name();
		const bool active = entry->active();
		if (active && !wasActive_.value(name)) {
			entry->setStartTime(QDateTime::currentDateTime());
		}
		wasActive_.insert(name, active);
	}
}

QStringList OutputsController::names() const
{
	QStringList names;
	for (auto entry : catalog_.entries()) {
		names.append(entry->name());
	}
	return names;
}

model::OutputInfo OutputsController::info(const QString &name) const
{
	auto entry = catalog_.find(name);
	return entry ? entry->info() : model::OutputInfo();
}

bool OutputsController::active(const QString &name) const
{
	auto entry = catalog_.find(name);
	return entry && entry->active();
}

QDateTime OutputsController::startTime(const QString &name) const
{
	auto entry = catalog_.find(name);
	return entry ? entry->startTime() : QDateTime();
}

bool OutputsController::start(const QString &name)
{
	auto entry = catalog_.find(name);
	return entry && entry->start();
}

QString OutputsController::problem(const QString &name) const
{
	auto entry = catalog_.find(name);
	return entry ? entry->problem() : QString();
}

void OutputsController::stop(const QString &name)
{
	if (auto entry = catalog_.find(name)) {
		entry->stopSoon();
	}
}

void OutputsController::saveReplay(const QString &name)
{
	if (auto entry = catalog_.find(name)) {
		entry->saveReplay();
	}
}

void OutputsController::setGroup(const QString &name, const QString &group)
{
	if (auto entry = catalog_.find(name)) {
		entry->setGroup(group);
		hotkeys_.setGroups(groups());
		emit listChanged();
	}
}

bool OutputsController::addChapter(const QString &name, const QString &chapter)
{
	auto entry = catalog_.find(name);
	return entry && entry->addChapter(chapter);
}

model::MainShown OutputsController::mainShown() const
{
	return catalog_.mainShown();
}

bool OutputsController::mainActive(Main kind) const
{
	return main_.active(kindOf(kind));
}

QDateTime OutputsController::mainStartTime(Main kind) const
{
	return main_.startTime(kindOf(kind));
}

QString OutputsController::mainPlatformUrl() const
{
	return main_.platformUrl();
}

void OutputsController::mainStart(Main kind)
{
	main_.start(kindOf(kind));
}

void OutputsController::mainStop(Main kind)
{
	main_.stop(kindOf(kind));
}

void OutputsController::mainSaveReplay()
{
	main_.saveReplay();
}

void OutputsController::mainToggleRecording()
{
	main_.toggleRecording();
}

void OutputsController::mainStatusChanged(Main kind, bool active)
{
	main_.statusChanged(kindOf(kind), active);
}

void OutputsController::startAll(bool streamOnly, bool recordOnly)
{
	const auto shown = catalog_.mainShown();
	QStringList ids;
	if (shown.stream && !recordOnly) {
		ids.append(QStringLiteral("main:stream"));
	}
	if (shown.record && !streamOnly) {
		ids.append(QStringLiteral("main:record"));
	}
	if (shown.backtrack && !streamOnly) {
		ids.append(QStringLiteral("main:backtrack"));
	}
	if (shown.virtualCam && !streamOnly && !recordOnly) {
		ids.append(QStringLiteral("main:virtual_cam"));
	}
	for (auto entry : catalog_.entries()) {
		const auto info = entry->info();
		if ((streamOnly && !model::isStreamOutput(info)) || (recordOnly && !model::isRecordOutput(info))) {
			continue;
		}
		ids.append(QStringLiteral("output:") + info.name);
	}
	if (!ids.isEmpty()) {
		sequencer_.start(ids);
	}
}

void OutputsController::stopAll(bool streamOnly, bool recordOnly)
{
	sequencer_.stop();
	const auto shown = catalog_.mainShown();
	if (shown.stream && !recordOnly && main_.active(obs::MainOutputs::Stream)) {
		main_.stop(obs::MainOutputs::Stream);
	}
	if (shown.record && !streamOnly && main_.active(obs::MainOutputs::Record)) {
		main_.stop(obs::MainOutputs::Record);
	}
	if (shown.backtrack && !streamOnly && main_.active(obs::MainOutputs::Backtrack)) {
		main_.stop(obs::MainOutputs::Backtrack);
	}
	if (shown.virtualCam && !streamOnly && !recordOnly && main_.active(obs::MainOutputs::VirtualCam)) {
		main_.stop(obs::MainOutputs::VirtualCam);
	}
	for (auto entry : catalog_.entries()) {
		const auto info = entry->info();
		if ((streamOnly && !model::isStreamOutput(info)) || (recordOnly && !model::isRecordOutput(info))) {
			continue;
		}
		entry->stop();
	}
}

void OutputsController::startGroup(const QString &group)
{
	QStringList ids;
	for (auto entry : catalog_.entries()) {
		if (entry->info().group == group) {
			ids.append(QStringLiteral("output:") + entry->name());
		}
	}
	if (!ids.isEmpty()) {
		sequencer_.start(ids);
	}
}

void OutputsController::stopGroup(const QString &group)
{
	sequencer_.stop();
	for (auto entry : catalog_.entries()) {
		if (entry->info().group == group) {
			entry->stop();
		}
	}
}

QStringList OutputsController::groups() const
{
	QStringList groups;
	for (auto entry : catalog_.entries()) {
		groups.append(entry->info().group);
	}
	return model::groupsOf(groups);
}

bool OutputsController::warnBeforeStartingStream() const
{
	return obs::warnBeforeStartingStream();
}

bool OutputsController::warnBeforeStoppingStream() const
{
	return obs::warnBeforeStoppingStream();
}

bool OutputsController::warnBeforeStoppingRecord() const
{
	return obs::warnBeforeStoppingRecord();
}

QList<model::OutputState> OutputsController::states() const
{
	const auto shown = catalog_.mainShown();
	const bool flags[4] = {shown.stream, shown.record, shown.backtrack, shown.virtualCam};
	auto states = main_.states(flags);
	for (auto entry : catalog_.entries()) {
		const auto info = entry->info();
		model::OutputState s;
		s.name = info.name;
		s.type = info.type;
		s.canvas = info.canvas;
		s.group = info.group;
		s.server = info.server;
		s.startTime = entry->startTime();
		s.active = entry->active();
		s.reconnecting = entry->reconnecting();
		s.totalBytes = entry->totalBytes();
		s.totalFrames = entry->totalFrames();
		s.droppedFrames = entry->droppedFrames();
		states.append(s);
	}
	return states;
}

QJsonArray OutputsController::outputsJson() const
{
	return catalog_.outputsJson();
}

// One output, for the sequencer. OBS's own report "live" through their frontend events (obs::MainOutputs).
bool OutputsController::startOutput(const QString &id, std::function<void()> onLive)
{
	if (id.startsWith(QStringLiteral("output:"))) {
		auto entry = catalog_.find(id.mid(7));
		return entry && entry->start(onLive);
	}
	const QString kind = id.mid(5);
	if (kind == QStringLiteral("stream")) {
		return main_.start(obs::MainOutputs::Stream, onLive);
	}
	if (kind == QStringLiteral("record")) {
		return main_.start(obs::MainOutputs::Record, onLive);
	}
	if (kind == QStringLiteral("backtrack")) {
		return main_.start(obs::MainOutputs::Backtrack, onLive);
	}
	if (kind == QStringLiteral("virtual_cam")) {
		return main_.start(obs::MainOutputs::VirtualCam, onLive);
	}
	return false;
}

} // namespace fiji::controller
