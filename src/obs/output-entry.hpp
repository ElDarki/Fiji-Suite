#pragma once

// OBS adapter: one of the plugin's outputs. Owns its saved settings, the obs::OutputRunner that runs it, and its
// hotkeys (start/stop; pause, split and chapter for recordings; save for replay buffers), and sends the plugin's
// events about it. The Outputs dock shows it through controller::OutputsController. UI thread; free of obs.h.

#include "../model/output-info.hpp"

#include <QObject>
#include <functional>

struct obs_data;
struct obs_output;

namespace fiji::obs {

class OutputRunner;

class OutputEntry : public QObject {
	Q_OBJECT

public:
	explicit OutputEntry(obs_data *settings, QObject *parent = nullptr);
	~OutputEntry() override;

	QString name() const;
	model::OutputInfo info() const;
	void updateSettings(obs_data *settings); // the profile was reloaded
	void saveHotkeys();                       // into its settings, before the profile is saved
	void setGroup(const QString &group);

	// Starts it; false when it could not (problem(): a locale key to show, see OutputRunner::problem).
	bool start();
	QString problem() const;
	// For the output sequencer: onLive runs once it is live, or gave up.
	bool start(std::function<void()> onLive);
	void stop();      // gently when it has a delay
	void stopSoon();  // as the dock's button does: on OBS's graphics thread
	void saveReplay();
	bool addChapter(const QString &name);

	bool active() const;
	bool reconnecting() const;
	quint64 totalBytes() const;
	int totalFrames() const;
	int droppedFrames() const;
	QDateTime startTime() const { return startTime_; }
	void setStartTime(const QDateTime &t) { startTime_ = t; }

signals:
	void started();
	void stopped();
	void replaySaved();
	void startPressed(); // its start hotkey (the dock decides, as for a click)
	void stopPressed();

private:
	void registerHotkeys();
	void unregisterHotkeys();
	void emitEvent(const char *event, const QString &lastError = QString(), long long code = 0);

	obs_data *settings_;
	OutputRunner *runner_;
	QDateTime startTime_;
	size_t startStop_ = size_t(-1), pause_ = size_t(-1), save_ = size_t(-1), split_ = size_t(-1), chapter_ = size_t(-1);
};

} // namespace fiji::obs
