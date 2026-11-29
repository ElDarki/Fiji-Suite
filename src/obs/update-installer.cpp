#include "update-installer.hpp"

#include <curl/curl.h>
#include <obs-frontend-api.h>
#include <obs-module.h>

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QMetaObject>
#include <QPointer>
#include <QProcess>
#include <QStandardPaths>


namespace fiji::obs {

namespace {

// A release file is tens of megabytes; anything far bigger is not what we asked for.
const qint64 kMaxDownload = 300LL * 1024 * 1024;

struct Transfer {
	QFile *file = nullptr;
	QCryptographicHash *hash = nullptr;
	qint64 written = 0;
	bool failed = false;
	std::atomic<bool> *stopping = nullptr;
	std::function<void(int)> progress; // called on the worker thread, throttled
	int lastPercent = -1;
};

size_t write_file(char *data, size_t size, size_t count, void *user)
{
	auto t = static_cast<Transfer *>(user);
	const size_t n = size * count;
	t->written += qint64(n);
	if (t->written > kMaxDownload || t->file->write(data, qint64(n)) != qint64(n)) {
		t->failed = true;
		return 0; // makes curl stop with an error
	}
	t->hash->addData(QByteArrayView(data, qsizetype(n)));
	return n;
}

int on_progress(void *user, curl_off_t total, curl_off_t now, curl_off_t, curl_off_t)
{
	auto t = static_cast<Transfer *>(user);
	if (t->stopping->load()) {
		return 1;
	}
	if (total > 0) {
		const int percent = int(now * 100 / total);
		if (percent != t->lastPercent) {
			t->lastPercent = percent;
			t->progress(percent);
		}
	}
	return 0;
}

// Copies every file under `from` into `to`, making folders as needed; false at the first file it cannot write.
bool copyTree(const QString &from, const QString &to, QStringList &written)
{
	QDirIterator it(from, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		const QString source = it.next();
		const QString target = QDir(to).filePath(QDir(from).relativeFilePath(source));
		if (!QDir().mkpath(QFileInfo(target).absolutePath())) {
			return false;
		}
		if (QFile::exists(target) && !QFile::remove(target)) {
			return false;
		}
		if (!QFile::copy(source, target)) {
			return false;
		}
		written.append(target);
	}
	return true;
}

QString quotedForPowerShell(const QString &text)
{
	QString q = text;
	q.replace(QLatin1Char('\''), QStringLiteral("''"));
	return QLatin1Char('\'') + q + QLatin1Char('\'');
}

} // namespace

ObsUpdateInstaller::ObsUpdateInstaller(QString userAgent, QObject *parent)
	: QObject(parent),
	  userAgent_(std::move(userAgent))
{
}

ObsUpdateInstaller::~ObsUpdateInstaller()
{
	stop();
}

model::UpdatePlatform ObsUpdateInstaller::platform() const
{
#ifdef _WIN32
	return model::UpdatePlatform::Windows;
#else
	if (QFile::exists(QStringLiteral("/.flatpak-info")) || qEnvironmentVariableIsSet("FLATPAK_ID")) {
		return model::UpdatePlatform::Flatpak;
	}
	return model::UpdatePlatform::None;
#endif
}

QString ObsUpdateInstaller::workFolder() const
{
	return QDir(QDir::tempPath()).filePath(QStringLiteral("fiji-suite-update"));
}

QString ObsUpdateInstaller::downloadFolder() const
{
	if (platform() == model::UpdatePlatform::Flatpak) {
		const QString downloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
		if (!downloads.isEmpty()) {
			return downloads;
		}
	}
	return workFolder();
}

QString ObsUpdateInstaller::pluginFolder() const
{
	// .../fiji-suite/bin/64bit/fiji-suite.dll -> .../fiji-suite; any other layout (an old obs-plugins/64bit install)
	// is not one the release zip can be copied over
	const char *binary = obs_get_module_binary_path(obs_current_module());
	if (!binary) {
		return QString();
	}
	QDir dir = QFileInfo(QString::fromUtf8(binary)).absoluteDir();
	if (dir.dirName() != QStringLiteral("64bit") || !dir.cdUp() || dir.dirName() != QStringLiteral("bin") || !dir.cdUp() ||
	    dir.dirName().compare(QStringLiteral("fiji-suite"), Qt::CaseInsensitive) != 0) {
		return QString();
	}
	return dir.absolutePath();
}

void ObsUpdateInstaller::download(const QString &url, const QString &file, const QString &sha256,
				  std::function<void(int percent)> progress, std::function<void(const QString &error)> done)
{
	stop();
	stopping_ = false;
	QPointer<ObsUpdateInstaller> self(this);
	auto report = [self, progress](int percent) {
		if (!self) {
			return;
		}
		QMetaObject::invokeMethod(
			self.data(),
			[self, progress, percent] {
				if (self && !self->stopping_)
					progress(percent);
			},
			Qt::QueuedConnection);
	};
	worker_ = std::thread([this, self, url, file, sha256, report, done, agent = userAgent_.toStdString()] {
		QString error;
		QDir().mkpath(QFileInfo(file).absolutePath());
		QFile out(file + QStringLiteral(".part"));
		QCryptographicHash hash(QCryptographicHash::Sha256);
		if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
			error = QStringLiteral("download");
		} else if (CURL *curl = curl_easy_init()) {
			Transfer t;
			t.file = &out;
			t.hash = &hash;
			t.stopping = &stopping_;
			t.progress = report;
			const QByteArray address = url.toUtf8();
			curl_easy_setopt(curl, CURLOPT_URL, address.constData());
			curl_easy_setopt(curl, CURLOPT_USERAGENT, agent.c_str());
			curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L); // GitHub hands release files out from another host
			curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
			curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
			curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L); // a stalled download fails after a minute
			curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 60L);
			curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
			curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
			curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_file);
			curl_easy_setopt(curl, CURLOPT_WRITEDATA, &t);
			curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
			curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, on_progress);
			curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &t);
			const CURLcode res = curl_easy_perform(curl);
			curl_easy_cleanup(curl);
			out.close();
			if (res != CURLE_OK || t.failed) {
				blog(LOG_INFO, "[Fiji Suite] Update download failed: %s", curl_easy_strerror(res));
				error = QStringLiteral("download");
			} else if (QString::fromLatin1(hash.result().toHex()) != sha256) {
				blog(LOG_WARNING, "[Fiji Suite] Update download did not match its SHA-256; not installing it");
				error = QStringLiteral("checksum");
			}
		} else {
			error = QStringLiteral("download");
		}
		if (error.isEmpty()) {
			QFile::remove(file);
			if (!QFile::rename(out.fileName(), file)) {
				error = QStringLiteral("download");
			}
		}
		if (!error.isEmpty()) {
			QFile::remove(out.fileName());
		}
		if (stopping_) {
			return;
		}
		QMetaObject::invokeMethod(
			this,
			[self, done, error] {
				if (self && !self->stopping_)
					done(error);
			},
			Qt::QueuedConnection);
	});
}

QString ObsUpdateInstaller::install(const QString &zip)
{
#ifdef _WIN32
	const QString root = pluginFolder();
	if (root.isEmpty()) {
		return QStringLiteral("unsupported");
	}
	// unpack with the tar.exe Windows 10 and later ship (it reads zip files)
	const QString unpacked = QDir(workFolder()).filePath(QStringLiteral("unpacked"));
	QDir(unpacked).removeRecursively();
	QDir().mkpath(unpacked);
	// System32's bsdtar by its path: another tar on PATH (Git's) cannot read zip files
	const QString windows = qEnvironmentVariable("SystemRoot", QStringLiteral("C:\\Windows"));
	QProcess tar;
	tar.start(QDir(windows).filePath(QStringLiteral("System32/tar.exe")), {QStringLiteral("-xf"), QDir::toNativeSeparators(zip), QStringLiteral("-C"),
					   QDir::toNativeSeparators(unpacked)});
	const QString fresh = QDir(unpacked).filePath(QStringLiteral("fiji-suite"));
	if (!tar.waitForFinished(120000) || tar.exitCode() != 0 ||
	    !QFile::exists(QDir(fresh).filePath(QStringLiteral("bin/64bit/fiji-suite.dll")))) {
		blog(LOG_WARNING, "[Fiji Suite] Update: could not unpack %s", zip.toUtf8().constData());
		return QStringLiteral("unzip");
	}
	// the loaded DLL (and its symbols) cannot be overwritten but can be renamed; it goes when OBS next starts
	QStringList aside;
	const QString bin = QDir(root).filePath(QStringLiteral("bin/64bit"));
	for (const QString &name : {QStringLiteral("fiji-suite.dll"), QStringLiteral("fiji-suite.pdb")}) {
		const QString current = QDir(bin).filePath(name);
		if (!QFile::exists(current)) {
			continue;
		}
		QFile::remove(current + QStringLiteral(".old"));
		if (!QFile::rename(current, current + QStringLiteral(".old"))) {
			for (const auto &moved : aside) {
				QFile::rename(moved + QStringLiteral(".old"), moved);
			}
			blog(LOG_WARNING, "[Fiji Suite] Update: cannot write to %s", root.toUtf8().constData());
			return QStringLiteral("permission");
		}
		aside.append(current);
	}
	QStringList written;
	if (!copyTree(fresh, root, written)) {
		// put the old plugin back as it was (its data files are as good as the new ones for the old DLL)
		for (const auto &moved : aside) {
			QFile::remove(moved);
			QFile::rename(moved + QStringLiteral(".old"), moved);
		}
		blog(LOG_WARNING, "[Fiji Suite] Update: cannot write to %s", root.toUtf8().constData());
		return QStringLiteral("permission");
	}
	QDir(unpacked).removeRecursively();
	QFile::remove(zip);
	blog(LOG_INFO, "[Fiji Suite] Update installed into %s; it takes effect when OBS restarts", root.toUtf8().constData());
	return QString();
#else
	Q_UNUSED(zip);
	return QStringLiteral("unsupported");
#endif
}

void ObsUpdateInstaller::restartObs()
{
#ifdef _WIN32
	// wait for this OBS to close, then start it again from its own folder (OBS needs that as its working directory)
	const QString exe = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
	const QString dir = QDir::toNativeSeparators(QCoreApplication::applicationDirPath());
	const QString script = QStringLiteral("Wait-Process -Id %1 -ErrorAction SilentlyContinue; Start-Process -FilePath %2 -WorkingDirectory %3")
				       .arg(QCoreApplication::applicationPid())
				       .arg(quotedForPowerShell(exe), quotedForPowerShell(dir));
	QProcess::startDetached(QStringLiteral("powershell"),
				{QStringLiteral("-NoProfile"), QStringLiteral("-WindowStyle"), QStringLiteral("Hidden"),
				 QStringLiteral("-Command"), script});
	if (auto main = static_cast<QObject *>(obs_frontend_get_main_window())) {
		QMetaObject::invokeMethod(main, "close", Qt::QueuedConnection);
	}
#endif
}

void ObsUpdateInstaller::cleanUp()
{
	const QString root = pluginFolder();
	if (!root.isEmpty()) {
		const QString bin = QDir(root).filePath(QStringLiteral("bin/64bit"));
		for (const QString &name : {QStringLiteral("fiji-suite.dll.old"), QStringLiteral("fiji-suite.pdb.old")}) {
			QFile::remove(QDir(bin).filePath(name));
		}
	}
	QDir(workFolder()).removeRecursively();
}

void ObsUpdateInstaller::stop()
{
	stopping_ = true;
	if (worker_.joinable()) {
		worker_.join();
	}
}

} // namespace fiji::obs
