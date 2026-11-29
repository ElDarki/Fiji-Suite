#include "update-offer.hpp"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QStyle>
#include <QUrl>
#include <QVBoxLayout>

namespace fiji::view {

UpdateOffer::UpdateOffer(QWidget *parent, UpdateOfferTexts texts, QString releasesPage, bool canInstall,
			 UpdateOfferActions actions)
	: QDialog(parent),
	  texts_(std::move(texts)),
	  page_(std::move(releasesPage)),
	  actions_(std::move(actions))
{
	setAttribute(Qt::WA_DeleteOnClose);
	setWindowModality(Qt::NonModal);
	setWindowTitle(texts_.title);

	auto icon = new QLabel;
	icon->setPixmap(style()->standardIcon(QStyle::SP_MessageBoxInformation).pixmap(48, 48));
	icon->setAlignment(Qt::AlignTop);
	text_ = new QLabel(texts_.text);
	text_->setWordWrap(true);
	QFont bold = text_->font();
	bold.setBold(true);
	text_->setFont(bold);
	info_ = new QLabel(texts_.info);
	info_->setWordWrap(true);
	bar_ = new QProgressBar;
	bar_->setRange(0, 100);
	bar_->setVisible(false);
	command_ = new QLineEdit;
	command_->setReadOnly(true);
	command_->setVisible(false);

	auto words = new QVBoxLayout;
	words->addWidget(text_);
	words->addWidget(info_);
	words->addWidget(bar_);
	words->addWidget(command_);
	auto top = new QHBoxLayout;
	top->addWidget(icon);
	top->addLayout(words, 1);

	primary_ = new QPushButton(canInstall ? texts_.install : texts_.download);
	primary_->setDefault(true);
	secondary_ = new QPushButton(texts_.copy);
	secondary_->setVisible(false);
	skip_ = new QPushButton(texts_.skip);
	later_ = new QPushButton(texts_.later);
	auto buttons = new QHBoxLayout;
	buttons->addStretch(1);
	buttons->addWidget(primary_);
	buttons->addWidget(secondary_);
	buttons->addWidget(skip_);
	buttons->addWidget(later_);

	auto layout = new QVBoxLayout(this);
	layout->addLayout(top);
	layout->addLayout(buttons);
	setMinimumWidth(420);

	connect(primary_, &QPushButton::clicked, this, [this, canInstall] {
		if (!canInstall) {
			openPage();
			close();
			return;
		}
		primary_->setEnabled(false);
		skip_->setEnabled(false);
		info_->setText(texts_.downloading);
		bar_->setValue(0);
		bar_->setVisible(true);
		if (actions_.install)
			actions_.install();
	});
	connect(secondary_, &QPushButton::clicked, this, [this] { QApplication::clipboard()->setText(command_->text()); });
	connect(skip_, &QPushButton::clicked, this, [this] {
		if (actions_.skip)
			actions_.skip();
		close();
	});
	connect(later_, &QPushButton::clicked, this, &QDialog::close);
}

void UpdateOffer::openPage()
{
	QDesktopServices::openUrl(QUrl(page_)); // a fixed address: nothing from the answer is opened
}

void UpdateOffer::setProgress(int percent)
{
	bar_->setValue(percent);
}

void UpdateOffer::showInstalled()
{
	bar_->setVisible(false);
	info_->setText(texts_.installed);
	skip_->setVisible(false);
	primary_->disconnect(this);
	primary_->setText(texts_.restartNow);
	primary_->setEnabled(true);
	connect(primary_, &QPushButton::clicked, this, [this] {
		if (actions_.restart)
			actions_.restart();
		close();
	});
}

void UpdateOffer::showDownloaded(const QString &, const QString &command)
{
	bar_->setVisible(false);
	info_->setText(texts_.flatpakReady);
	command_->setText(command);
	command_->setVisible(true);
	skip_->setVisible(false);
	primary_->setVisible(false);
	secondary_->setVisible(true);
	secondary_->setDefault(true);
	later_->setText(texts_.close);
}

void UpdateOffer::showFailed(const QString &reason)
{
	bar_->setVisible(false);
	info_->setText(texts_.failed ? texts_.failed(reason) : reason);
	skip_->setEnabled(true);
	primary_->disconnect(this);
	primary_->setText(texts_.download);
	primary_->setEnabled(true);
	connect(primary_, &QPushButton::clicked, this, [this] {
		openPage();
		close();
	});
}

UpdateOffer *showUpdateOffer(QWidget *parent, const UpdateOfferTexts &texts, const QString &releasesPage, bool canInstall,
			     UpdateOfferActions actions)
{
	auto offer = new UpdateOffer(parent, texts, releasesPage, canInstall, std::move(actions));
	offer->show();
	return offer;
}

} // namespace fiji::view
