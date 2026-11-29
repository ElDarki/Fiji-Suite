#pragma once

// MODEL layer: one of the plugin's outputs as the Outputs dock and its rules see it (from its saved settings), and
// the live state of every output (the plugin's and OBS's own), for the dock, the Multiview and obs-websocket.
// Qt Core only.

#include <QDateTime>
#include <QString>
#include <QStringList>

namespace fiji::model {

struct OutputInfo {
	QString name;
	QString type;    // "stream", "record", "backtrack", "virtual_cam", "ffmpeg" (an empty saved type is "stream")
	QString canvas;  // empty: the main canvas
	QString group;   // trimmed
	QString server;  // stream_server
	bool saveFile = false;          // an FFmpeg output writing a file
	QStringList encoderCanvases;    // the canvases of its video encoders (empty name: the main canvas)
	qint64 canvasColor = -1;        // the colour the user gave its canvas, or -1
};

bool isStreamOutput(const OutputInfo &output); // streams, and FFmpeg outputs that do not write a file
bool isRecordOutput(const OutputInfo &output); // recordings, replay buffers, FFmpeg outputs writing a file
// The canvas line: its encoders' canvases, else its own canvas; mainCanvas names the main one.
QString canvasLabel(const OutputInfo &output, const QString &mainCanvas);

// "mm:ss", or "hh:mm:ss" from an hour on, for the time since a start.
QString elapsedLabel(qint64 ms);

// Which of OBS's own outputs the Outputs dock shows (the profile's main_*_output_show).
struct MainShown {
	bool stream = true, record = true, backtrack = true, virtualCam = true;
};

// The live state of one output.
struct OutputState {
	QString name;
	QString type;
	QString canvas;
	QString group;
	QString server;
	bool main = false; // one of OBS's own
	bool active = false;
	bool reconnecting = false;
	QDateTime startTime;
	quint64 totalBytes = 0;
	int totalFrames = 0;
	int droppedFrames = 0;
};

} // namespace fiji::model
