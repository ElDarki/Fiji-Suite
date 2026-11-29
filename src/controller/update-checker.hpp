#pragma once

// CONTROLLER layer: once per OBS start (when the user allows it), asks for the newest release and, when it is newer
// than this plugin and not one the user skipped, says so through offerUpdate (the view shows the offer). Where the
// platform allows it (Windows, the Flatpak) the offer can install it: install() downloads the release file, checks its
// SHA-256 and puts it in place (Windows) or leaves it in Downloads with the command that installs it (Flatpak).

#include "../model/release-version.hpp"

#include <QObject>
#include <QString>

namespace fiji::obs {
class ReleaseFeed;
class UpdateSettings;
class UpdateInstaller;
} // namespace fiji::obs

namespace fiji::controller {

class UpdateChecker : public QObject {
	Q_OBJECT

public:
	UpdateChecker(obs::ReleaseFeed &feed, obs::UpdateSettings &settings, obs::UpdateInstaller &installer, QString current,
		      QObject *parent = nullptr);

	void start(); // once per start, however often it is called
	void stop();
	void skip(const QString &version);
	void install();    // the offered release
	void restartObs(); // after a Windows install

	// What happened last, for the log and tests: "off", "up to date", "skipped", "offered", "failed", "downloading",
	// "installed", "downloaded", "install failed".
	QString outcome() const { return outcome_; }

signals:
	// canInstall: the offer may install it here (a release file for this platform with a SHA-256 to check)
	void offerUpdate(const QString &latest, const QString &current, bool canInstall);
	void installProgress(int percent);
	void installed();                                             // Windows: restart OBS to use it
	void downloaded(const QString &file, const QString &command); // Flatpak: run the command
	// reason: "no checksum", "untrusted", "download", "checksum", "unzip", "permission", "unsupported"
	void installFailed(const QString &reason);

private:
	void found(const model::Release &release);

	obs::ReleaseFeed &feed_;
	obs::UpdateSettings &settings_;
	obs::UpdateInstaller &installer_;
	QString current_;
	QString outcome_;
	model::Release release_;
	bool started_ = false;
	bool busy_ = false;
};

} // namespace fiji::controller
