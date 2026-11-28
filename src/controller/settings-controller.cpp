#include "settings-controller.hpp"

#include "../obs/settings-catalog.hpp"

namespace fiji::controller {

SettingsController::SettingsController(QObject *parent) : QObject(parent) {}

QString SettingsController::mainCanvasName() const { return obs::mainCanvasName(); }
QList<model::CanvasInfo> SettingsController::canvases() const { return obs::canvases(); }
model::CanvasInfo SettingsController::canvasNamed(const QString &name) const { return obs::canvasNamed(name); }
model::MainVideo SettingsController::mainVideo() const { return obs::mainVideo(); }
QStringList SettingsController::sourceNames() const { return obs::sourceNames(); }
QList<model::EncoderType> SettingsController::encoderTypes(bool video) const { return obs::encoderTypes(video); }
model::Data SettingsController::encoderDefaults(const QString &id) const { return obs::encoderDefaults(id); }
bool SettingsController::multitrackVideo() const { return obs::multitrackVideo(); }
bool SettingsController::customServerVodTrack() const { return obs::customServerVodTrack(); }
QString SettingsController::audioTrackName(int track) const { return obs::audioTrackName(track); }
bool SettingsController::userBool(const char *key) const { return obs::userBool(key); }
void SettingsController::setUserBool(const char *key, bool value) { obs::setUserBool(key, value); }
QString SettingsController::userString(const char *key) const { return obs::userString(key); }
void SettingsController::setUserString(const char *key, const QString &value) { obs::setUserString(key, value); }
model::DataArray SettingsController::streamServices() const { return obs::streamServices(); }
QList<QPair<QString, QString>> SettingsController::twitchIngests() const { return obs::twitchIngests(); }
QList<model::FfmpegFormat> SettingsController::ffmpegFormats() const { return obs::ffmpegFormats(); }
QList<model::FfmpegCodec> SettingsController::ffmpegEncoders(const QString &format, bool ignoreCompatibility) const
{
	return obs::ffmpegEncoders(format, ignoreCompatibility);
}

EncoderFormController::EncoderFormController(QObject *parent) : QObject(parent), form_(new obs::EncoderForm(this))
{
	connect(form_, &obs::EncoderForm::visibilityChanged, this, &EncoderFormController::visibilityChanged);
}

model::PropertyForm EncoderFormController::build(const QString &encoder, model::Data settings)
{
	return form_->build(encoder, settings);
}

void EncoderFormController::setValue(const QString &field, const QVariant &value)
{
	form_->setValue(field, value);
}

} // namespace fiji::controller
