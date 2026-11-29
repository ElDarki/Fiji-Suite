#pragma once

// CONTROLLER layer: the outputs, as the Outputs dock, the Multiview and obs-websocket use them: the plugin's (each
// an obs::OutputEntry, listed by obs::OutputCatalog) and OBS's own (obs::MainOutputs). Starting many goes through
// the OutputSequencer, one after another; this controller carries each start out for it.

#include "../model/output-info.hpp"
#include "../obs/startable-port.hpp"
#include "output-sequencer.hpp"

#include <QHash>
#include <QJsonArray>
#include <QObject>

namespace fiji::obs {
class OutputCatalog;
class OutputHotkeys;
class MainOutputs;
} // namespace fiji::obs

namespace fiji::controller {

class OutputsController : public QObject, public obs::StartableOutputs {
	Q_OBJECT

public:
	enum Main { Stream = 0, Record, Backtrack, VirtualCam };

	OutputsController(obs::OutputCatalog &catalog, obs::MainOutputs &main, obs::OutputHotkeys &hotkeys,
			  QObject *parent = nullptr);

	void load(); // the profile was (re)loaded
	void save(); // the profile is about to be saved
	void poll(); // twice a second: start times follow what went live

	// the plugin's outputs
	QStringList names() const;
	model::OutputInfo info(const QString &name) const;
	bool active(const QString &name) const;
	QDateTime startTime(const QString &name) const;
	bool start(const QString &name); // false: problem(name) says why (a locale key, may be empty)
	QString problem(const QString &name) const;
	void stop(const QString &name); // as the dock's button does
	void saveReplay(const QString &name);
	void setGroup(const QString &name, const QString &group);
	bool addChapter(const QString &name, const QString &chapter);

	// OBS's own
	model::MainShown mainShown() const;
	bool mainActive(Main kind) const;
	QDateTime mainStartTime(Main kind) const;
	QString mainPlatformUrl() const;
	void mainStart(Main kind);
	void mainStop(Main kind);
	void mainSaveReplay();
	void mainToggleRecording();
	void mainStatusChanged(Main kind, bool active); // from OBS's frontend events

	// many at once (the confirmations are the caller's)
	void startAll(bool streamOnly, bool recordOnly);
	void stopAll(bool streamOnly, bool recordOnly);
	void startGroup(const QString &group);
	void stopGroup(const QString &group);
	QStringList groups() const;
	bool warnBeforeStartingStream() const;
	bool warnBeforeStoppingStream() const;
	bool warnBeforeStoppingRecord() const;

	QList<model::OutputState> states() const;
	QJsonArray outputsJson() const;

	// obs::StartableOutputs, for the sequencer
	bool startOutput(const QString &id, std::function<void()> onLive) override;

signals:
	void listChanged();                     // outputs added, removed, reordered or regrouped
	void mainChanged(int kind, bool active);
	void streamCanvases(const QStringList &canvases);
	void startPressed(const QString &name); // an output's start hotkey: the dock decides, as for its button
	void stopPressed(const QString &name);
	// the dock's own hotkeys (start/stop all, streams, recordings, groups), for the dock to confirm and run
	void startAllPressed(bool streamOnly, bool recordOnly);
	void stopAllPressed(bool streamOnly, bool recordOnly);
	void startGroupPressed(const QString &group);
	void stopGroupPressed(const QString &group);

private:
	void watchEntries();

	obs::OutputCatalog &catalog_;
	obs::MainOutputs &main_;
	obs::OutputHotkeys &hotkeys_;
	OutputSequencer sequencer_{*this};
	QHash<QString, bool> wasActive_;
};

} // namespace fiji::controller
