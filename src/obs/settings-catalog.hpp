#pragma once

// OBS adapter: what the plugin's settings dialogs need to know from OBS: canvases, sources, encoders (and their
// defaults and settings forms), OBS's own settings they follow, the plugin's own user settings, the streaming
// services OBS knows, and the FFmpeg output's formats and encoders. Plus the bridge from obs_data to model::Data.
// Free of obs.h.

#include "../model/data.hpp"
#include "../model/encoding.hpp"
#include "../model/property-form.hpp"

#include <QObject>
#include <QPair>
#include <QStringList>
#include <memory>

struct obs_data;

namespace fiji::obs {

// obs_data <-> model::Data (deep copies, through JSON).
model::Data toModel(obs_data *data);
obs_data *toObs(const model::Data &data); // a new reference

QString mainCanvasName();
QList<model::CanvasInfo> canvases(); // OBS's live canvases (not the "Components" one), main first
model::CanvasInfo canvasNamed(const QString &name);
model::MainVideo mainVideo();
QStringList sourceNames();          // the public sources
QList<model::EncoderType> encoderTypes(bool video);
model::Data encoderDefaults(const QString &id);

bool multitrackVideo();             // OBS's Settings → Stream: multitrack video
bool customServerVodTrack();        // OBS's Settings → Advanced: VOD track on custom servers
QString audioTrackName(int track);  // OBS's advanced audio track names (1-based), empty when unnamed

bool userBool(const char *key);     // the plugin's [FijiSuite] user settings
void setUserBool(const char *key, bool value);
QString userString(const char *key);
void setUserString(const char *key, const QString &value);

model::DataArray streamServices();  // OBS's rtmp-services services.json "services"
QList<QPair<QString, QString>> twitchIngests(); // name -> rtmp url, from rtmp-services' Twitch cache

QList<model::FfmpegFormat> ffmpegFormats();
QList<model::FfmpegCodec> ffmpegEncoders(const QString &format, bool ignoreCompatibility);

// One encoder's settings as a form: built from the encoder's properties over settings (shared with the output's
// settings), and kept in step as fields change (running the properties' "modified" callbacks).
class EncoderForm : public QObject {
	Q_OBJECT

public:
	explicit EncoderForm(QObject *parent = nullptr);
	~EncoderForm() override;

	model::PropertyForm build(const QString &encoder, model::Data settings);
	void setValue(const QString &field, const QVariant &value);

signals:
	void visibilityChanged(const QHash<QString, bool> &changes);

private:
	struct Impl;
	std::unique_ptr<Impl> d;
};

} // namespace fiji::obs
