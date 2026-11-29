#include "output-info.hpp"

#include <QSet>
#include <QTime>

namespace fiji::model {

bool isStreamOutput(const OutputInfo &output)
{
	if (output.type == QStringLiteral("ffmpeg")) {
		return !output.saveFile;
	}
	return output.type == QStringLiteral("stream");
}

bool isRecordOutput(const OutputInfo &output)
{
	if (output.type == QStringLiteral("ffmpeg")) {
		return output.saveFile;
	}
	return output.type == QStringLiteral("record") || output.type == QStringLiteral("backtrack");
}

QString canvasLabel(const OutputInfo &output, const QString &mainCanvas)
{
	if (!output.encoderCanvases.isEmpty()) {
		QStringList names;
		for (const auto &c : output.encoderCanvases) {
			const QString name = c.isEmpty() ? mainCanvas : c;
			if (!names.contains(name)) {
				names.append(name);
			}
		}
		return names.join(", ");
	}
	return output.canvas.isEmpty() ? mainCanvas : output.canvas;
}

QString elapsedLabel(qint64 ms)
{
	const auto t = QTime::fromMSecsSinceStartOfDay(int(ms));
	return t.toString(t.hour() ? QStringLiteral("hh:mm:ss") : QStringLiteral("mm:ss"));
}

} // namespace fiji::model
