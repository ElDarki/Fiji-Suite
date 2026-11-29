#include "release-version.hpp"

namespace fiji::model {

ReleaseVersion parseVersion(const QString &text)
{
	ReleaseVersion v;
	int i = 0;
	if (i < text.size() && (text[i] == QLatin1Char('v') || text[i] == QLatin1Char('V'))) {
		i++;
	}
	for (int k = 0; k < 3; k++) {
		if (i >= text.size() || !text[i].isDigit()) {
			return v;
		}
		int n = 0;
		while (i < text.size() && text[i].isDigit()) {
			n = n * 10 + text[i].digitValue();
			if (n > 1000000) {
				return v;
			}
			i++;
		}
		v.part[k] = n;
		if (k < 2) {
			if (i >= text.size() || text[i] != QLatin1Char('.')) {
				return v;
			}
			i++;
		}
	}
	if (i < text.size()) {
		if (text[i] != QLatin1Char('-') && text[i] != QLatin1Char('+')) {
			return v;
		}
		v.prerelease = text[i] == QLatin1Char('-'); // "+..." is build metadata and does not change the version
	}
	v.valid = true;
	return v;
}

bool isNewer(const QString &latest, const QString &current)
{
	const auto a = parseVersion(latest);
	const auto b = parseVersion(current);
	if (!a.valid || !b.valid) {
		return false;
	}
	for (int k = 0; k < 3; k++) {
		if (a.part[k] != b.part[k]) {
			return a.part[k] > b.part[k];
		}
	}
	return b.prerelease && !a.prerelease;
}

QString bareVersion(const QString &tag)
{
	return tag.startsWith(QLatin1Char('v')) || tag.startsWith(QLatin1Char('V')) ? tag.mid(1) : tag;
}

ReleaseAsset pickAsset(const Release &release, UpdatePlatform platform)
{
	const QString stem = QStringLiteral("fiji-suite-") + bareVersion(release.tag);
	QString wanted;
	if (platform == UpdatePlatform::Windows) {
		wanted = stem + QStringLiteral("-windows-x64.zip");
	} else if (platform == UpdatePlatform::Flatpak) {
		wanted = stem + QStringLiteral("-linux-flatpak.flatpak");
	}
	for (const auto &asset : release.assets) {
		if (!wanted.isEmpty() && asset.name == wanted) {
			return asset;
		}
	}
	return {};
}

static bool isSha256(const QString &text)
{
	if (text.size() != 64) {
		return false;
	}
	for (const QChar c : text) {
		if (!((c >= QLatin1Char('0') && c <= QLatin1Char('9')) || (c >= QLatin1Char('a') && c <= QLatin1Char('f')))) {
			return false;
		}
	}
	return true;
}

QString sha256Of(const Release &release, const ReleaseAsset &asset)
{
	QString digest = asset.sha256.trimmed().toLower();
	if (digest.startsWith(QStringLiteral("sha256:"))) {
		digest = digest.mid(7);
	}
	if (isSha256(digest)) {
		return digest;
	}
	for (const auto &line : release.notes.split(QLatin1Char('\n'))) {
		const auto parts = line.simplified().split(QLatin1Char(' '));
		if (parts.size() == 2 && QString(parts[1]).remove(QLatin1Char('*')) == asset.name && isSha256(parts[0].toLower())) {
			return parts[0].toLower();
		}
	}
	return {};
}

bool trustedDownload(const QString &url, const QString &prefix)
{
	return !prefix.isEmpty() && url.startsWith(prefix) && !url.contains(QStringLiteral("..")) &&
	       !url.contains(QLatin1Char('?')) && !url.contains(QLatin1Char('#'));
}

QString flatpakInstallCommand(const QString &path)
{
	QString quoted = path;
	quoted.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
	return QStringLiteral("flatpak install --user '") + quoted + QLatin1Char('\'');
}

} // namespace fiji::model
