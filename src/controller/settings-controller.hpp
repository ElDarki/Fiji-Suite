#pragma once

// CONTROLLER layer: what the plugin's settings dialogs ask of OBS (through obs/settings-catalog), and the plugin-wide
// actions they trigger (the bot address, the deck server). The dialogs edit the profile as model::Data; the app
// turns it back into the profile when they are accepted.

#include "../model/data.hpp"
#include "../model/encoding.hpp"
#include "../model/property-form.hpp"

#include <QObject>
#include <QPair>
#include <QStringList>
#include <functional>

namespace fiji::obs {
class EncoderForm;
}
namespace fiji::state {
class LinkStateMachine;
}

namespace fiji::controller {

class SettingsController : public QObject {
	Q_OBJECT

public:
	explicit SettingsController(QObject *parent = nullptr);

	// set by the app
	std::function<fiji::state::LinkStateMachine *()> link;  // null while the core is not up
	std::function<void(const QString &)> setBotAddress;
	std::function<QString(bool network)> deckAddress;      // empty when the deck server is off
	std::function<void()> restartDeckServer;
	std::function<void()> resetDeckToken;
	QString pluginVersion;

	QString mainCanvasName() const;
	QList<model::CanvasInfo> canvases() const;
	model::CanvasInfo canvasNamed(const QString &name) const;
	model::MainVideo mainVideo() const;
	QStringList sourceNames() const;
	QList<model::EncoderType> encoderTypes(bool video) const;
	model::Data encoderDefaults(const QString &id) const;
	bool multitrackVideo() const;
	bool customServerVodTrack() const;
	QString audioTrackName(int track) const;
	bool userBool(const char *key) const;
	void setUserBool(const char *key, bool value);
	QString userString(const char *key) const;
	void setUserString(const char *key, const QString &value);
	model::DataArray streamServices() const;
	QList<QPair<QString, QString>> twitchIngests() const;
	QList<model::FfmpegFormat> ffmpegFormats() const;
	QList<model::FfmpegCodec> ffmpegEncoders(const QString &format, bool ignoreCompatibility) const;
};

// One encoder settings form, kept in step with OBS's property callbacks.
class EncoderFormController : public QObject {
	Q_OBJECT

public:
	explicit EncoderFormController(QObject *parent = nullptr);

	model::PropertyForm build(const QString &encoder, model::Data settings);
	void setValue(const QString &field, const QVariant &value);

signals:
	void visibilityChanged(const QHash<QString, bool> &changes);

private:
	obs::EncoderForm *form_;
};

} // namespace fiji::controller
