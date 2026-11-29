#pragma once

// VIEW layer: offers a newer Fiji Suite in a small, non-blocking window. Where it can install (canInstall) the offer has
// Install, which shows a progress bar and then what is left to do: restart OBS (Windows) or run one command (the
// Flatpak, with Copy); otherwise, or when installing fails, it opens the releases page. Skip this version and Later as
// before. Texts come from the caller (the plugin's locale); the actions go back through the callbacks.

#include <QDialog>
#include <QString>
#include <functional>

class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;

namespace fiji::view {

struct UpdateOfferTexts {
	QString title, text, info, download, skip, later;
	QString install, downloading, installed, restartNow, flatpakReady, copy, close;
	std::function<QString(const QString &reason)> failed; // why installing failed, as a sentence
};

struct UpdateOfferActions {
	std::function<void()> skip;
	std::function<void()> install;
	std::function<void()> restart;
};

class UpdateOffer : public QDialog {
	Q_OBJECT

public:
	UpdateOffer(QWidget *parent, UpdateOfferTexts texts, QString releasesPage, bool canInstall, UpdateOfferActions actions);

public slots:
	void setProgress(int percent);
	void showInstalled();
	void showDownloaded(const QString &file, const QString &command);
	void showFailed(const QString &reason);

private:
	void openPage();

	UpdateOfferTexts texts_;
	QString page_;
	UpdateOfferActions actions_;
	QLabel *text_;
	QLabel *info_;
	QProgressBar *bar_;
	QLineEdit *command_;
	QPushButton *primary_;   // Install / Open download page / Restart OBS now
	QPushButton *secondary_; // Copy, shown with the Flatpak command
	QPushButton *skip_;
	QPushButton *later_;
};

// Shows the offer and returns it (it deletes itself when closed).
UpdateOffer *showUpdateOffer(QWidget *parent, const UpdateOfferTexts &texts, const QString &releasesPage, bool canInstall,
			     UpdateOfferActions actions);

} // namespace fiji::view
