#pragma once

// OBS adapter: OBS's own outputs (the stream, the recording, the replay buffer, the virtual camera) as the Outputs
// dock shows and starts them, through the frontend API. Free of obs.h.

#include "../model/output-info.hpp"

#include <QDateTime>
#include <QList>
#include <QObject>
#include <QStringList>
#include <functional>

namespace fiji::obs {

class MainOutputs : public QObject {
	Q_OBJECT

public:
	enum Kind { Stream, Record, Backtrack, VirtualCam };

	explicit MainOutputs(QObject *parent = nullptr);
	~MainOutputs() override;

	bool active(Kind kind) const;
	void start(Kind kind);
	void stop(Kind kind);
	void saveReplay();
	void toggleRecording(); // OBS's own record button, with its own confirmation
	// For the output sequencer: onLive runs once it is live (or did not start, or is not set up).
	bool start(Kind kind, std::function<void()> onLive);

	QString platformUrl() const; // the stream service's server, for its platform icon
	QDateTime startTime(Kind kind) const { return startTimes_[kind]; }
	void setStartTime(Kind kind, const QDateTime &t) { startTimes_[kind] = t; }

	// OBS said one of them started or stopped (the app forwards frontend events).
	void statusChanged(Kind kind, bool active);

	// Their live state, for the shown ones (names in the plugin's locale).
	QList<model::OutputState> states(const bool shown[4]) const;

	void handleFrontendEvent(int event); // from OBS's frontend events (main-outputs.cpp)

signals:
	void changed(fiji::obs::MainOutputs::Kind kind, bool active);
	void streamCanvases(const QStringList &canvases); // the canvases the stream encodes (when it starts)

private:
	void live(Kind kind);

	bool ready_ = false; // OBS creates its own outputs after plugins load; asking earlier crashes inside OBS
	bool exiting_ = false;
	QDateTime startTimes_[4];
	std::function<void()> onLive_[4];
};

} // namespace fiji::obs
