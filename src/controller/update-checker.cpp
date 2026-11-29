#include "update-checker.hpp"

#include "../obs/update-port.hpp"

#include <QDir>

namespace fiji::controller {

UpdateChecker::UpdateChecker(obs::ReleaseFeed &feed, obs::UpdateSettings &settings, obs::UpdateInstaller &installer,
			     QString current, QObject *parent)
	: QObject(parent),
	  feed_(feed),
	  settings_(settings),
	  installer_(installer),
	  current_(std::move(current))
{
}

void UpdateChecker::start()
{
	if (started_) {
		return;
	}
	started_ = true;
	if (!settings_.checkOnStart()) {
		outcome_ = QStringLiteral("off");
		return;
	}
	feed_.fetchLatest([this](const model::Release &release) { found(release); });
}

void UpdateChecker::stop()
{
	feed_.stop();
	installer_.stop();
}

void UpdateChecker::found(const model::Release &release)
{
	const QString &tag = release.tag;
	if (!model::parseVersion(tag).valid) {
		outcome_ = QStringLiteral("failed");
		return;
	}
	if (!model::isNewer(tag, current_)) {
		outcome_ = QStringLiteral("up to date");
		return;
	}
	const QString latest = model::bareVersion(tag);
	if (latest == settings_.skippedVersion()) {
		outcome_ = QStringLiteral("skipped");
		return;
	}
	release_ = release;
	const auto asset = model::pickAsset(release_, installer_.platform());
	const bool canInstall = !asset.name.isEmpty() && !model::sha256Of(release_, asset).isEmpty() &&
				model::trustedDownload(asset.url, feed_.downloadPrefix());
	outcome_ = QStringLiteral("offered");
	emit offerUpdate(latest, current_, canInstall);
}

void UpdateChecker::skip(const QString &version)
{
	settings_.skipVersion(version);
}

void UpdateChecker::install()
{
	if (busy_) {
		return;
	}
	const auto platform = installer_.platform();
	const auto asset = model::pickAsset(release_, platform);
	const QString sha256 = model::sha256Of(release_, asset);
	const auto fail = [this](const QString &reason) {
		busy_ = false;
		outcome_ = QStringLiteral("install failed");
		emit installFailed(reason);
	};
	if (asset.name.isEmpty()) {
		fail(QStringLiteral("unsupported"));
		return;
	}
	if (sha256.isEmpty()) {
		fail(QStringLiteral("no checksum"));
		return;
	}
	if (!model::trustedDownload(asset.url, feed_.downloadPrefix())) {
		fail(QStringLiteral("untrusted"));
		return;
	}
	busy_ = true;
	outcome_ = QStringLiteral("downloading");
	const QString file = QDir(installer_.downloadFolder()).filePath(asset.name);
	installer_.download(
		asset.url, file, sha256, [this](int percent) { emit installProgress(percent); },
		[this, platform, file, fail](const QString &error) {
			if (!error.isEmpty()) {
				fail(error);
				return;
			}
			if (platform == model::UpdatePlatform::Flatpak) {
				busy_ = false;
				outcome_ = QStringLiteral("downloaded");
				emit downloaded(file, model::flatpakInstallCommand(file));
				return;
			}
			const QString problem = installer_.install(file);
			if (!problem.isEmpty()) {
				fail(problem);
				return;
			}
			busy_ = false;
			outcome_ = QStringLiteral("installed");
			emit installed();
		});
}

void UpdateChecker::restartObs()
{
	installer_.restartObs();
}

} // namespace fiji::controller
