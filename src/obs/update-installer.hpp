#pragma once

// UpdateInstaller for the plugin as OBS loaded it: downloads with libcurl (checking the SHA-256 as it goes), and on
// Windows replaces the plugin folder in place (the loaded DLL is renamed aside, which Windows allows) and restarts
// OBS. In the Flatpak the bundle goes to Downloads; OBS's sandbox cannot install it. Free of obs.h and curl.

#include "update-port.hpp"

#include <QObject>
#include <atomic>
#include <thread>

namespace fiji::obs {

class ObsUpdateInstaller final : public QObject, public UpdateInstaller {
	Q_OBJECT

public:
	explicit ObsUpdateInstaller(QString userAgent, QObject *parent = nullptr);
	~ObsUpdateInstaller() override;

	model::UpdatePlatform platform() const override;
	QString downloadFolder() const override;
	void download(const QString &url, const QString &file, const QString &sha256, std::function<void(int percent)> progress,
		      std::function<void(const QString &error)> done) override;
	QString install(const QString &zip) override;
	void restartObs() override;
	void cleanUp() override;
	void stop() override;

private:
	QString pluginFolder() const; // the folder holding bin/ and data/
	QString workFolder() const;   // where downloads are unpacked

	QString userAgent_;
	std::thread worker_;
	std::atomic<bool> stopping_{false};
};

} // namespace fiji::obs
