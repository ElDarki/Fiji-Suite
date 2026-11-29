#pragma once

// MODEL layer: release versions. "X.Y.Z" with an optional leading "v" and an optional "-suffix" (a pre-release, older
// than the same version without one) or "+metadata" (ignored). Qt Core only.

#include <QList>
#include <QString>

namespace fiji::model {

struct ReleaseVersion {
	int part[3] = {0, 0, 0};
	bool prerelease = false;
	bool valid = false;
};

ReleaseVersion parseVersion(const QString &text);
// True when `latest` is newer than `current`; false when either is not a version.
bool isNewer(const QString &latest, const QString &current);
// "v1.2.3" -> "1.2.3"
QString bareVersion(const QString &tag);

// ---- installing a release ---------------------------------------------------------------------------------------
// Where an update can be installed from the update offer: Windows (the plugin folder is replaced, OBS restarts) or the
// Flatpak (the bundle is downloaded and the user runs one command). Anything else opens the releases page.
enum class UpdatePlatform { None, Windows, Flatpak };

struct ReleaseAsset {
	QString name;
	QString url;
	QString sha256; // lowercase hex; empty when the release does not say
};

struct Release {
	QString tag;
	QList<ReleaseAsset> assets;
	QString notes; // the release text, which lists each file's SHA-256 too
};

// The file this platform installs: fiji-suite-<version>-windows-x64.zip or fiji-suite-<version>-linux-flatpak.flatpak.
// An empty name when there is none.
ReleaseAsset pickAsset(const Release &release, UpdatePlatform platform);
// The asset's SHA-256: GitHub's digest, else the "<sha256>  <file>" line in the release notes; empty when neither.
QString sha256Of(const Release &release, const ReleaseAsset &asset);
// Whether a download address is one of this project's release files (`prefix`: where they live).
bool trustedDownload(const QString &url, const QString &prefix);
// The command that installs a downloaded Flatpak bundle.
QString flatpakInstallCommand(const QString &path);

} // namespace fiji::model
