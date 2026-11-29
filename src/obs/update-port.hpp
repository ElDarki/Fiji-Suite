#pragma once

// The outside world, as the update check and the update installer need it. Free of obs.h and curl.

#include "../model/release-version.hpp"

#include <QString>
#include <functional>

namespace fiji::obs {

// The newest published release (not a draft, not a pre-release).
class ReleaseFeed {
public:
	virtual ~ReleaseFeed() = default;
	// Asks once, in the background. `done` runs on the UI thread with the release, or one with an empty tag when the
	// answer could not be had (offline, GitHub refused, an odd answer); it never runs after stop().
	virtual void fetchLatest(std::function<void(const model::Release &release)> done) = 0;
	virtual void stop() = 0;
	// Where this project's release files are downloaded from (model::trustedDownload).
	virtual QString downloadPrefix() const = 0;
};

// The user's choices about update checks (OBS's user config).
class UpdateSettings {
public:
	virtual ~UpdateSettings() = default;
	virtual bool checkOnStart() const = 0;
	virtual QString skippedVersion() const = 0;
	virtual void skipVersion(const QString &version) = 0;
};

// Downloading and putting a release in place.
class UpdateInstaller {
public:
	virtual ~UpdateInstaller() = default;
	virtual model::UpdatePlatform platform() const = 0;
	// Where a download goes: a temporary folder on Windows, the Downloads folder for the Flatpak.
	virtual QString downloadFolder() const = 0;
	// Downloads `url` into `file` in the background and checks its SHA-256. `progress` (0-100) and `done` run on the
	// UI thread; `done` gets an empty string when the file is there and matches, else "download" or "checksum".
	virtual void download(const QString &url, const QString &file, const QString &sha256,
			      std::function<void(int percent)> progress, std::function<void(const QString &error)> done) = 0;
	// Puts a downloaded Windows zip in place of the plugin's files (they take effect when OBS restarts). Empty when it
	// worked, else "unzip", "permission" or "unsupported"; nothing is left half replaced.
	virtual QString install(const QString &zip) = 0;
	// Closes OBS and starts it again once it has gone.
	virtual void restartObs() = 0;
	// Removes what an earlier install left behind (the replaced DLL, the unpacked files).
	virtual void cleanUp() = 0;
	virtual void stop() = 0;
};

} // namespace fiji::obs
