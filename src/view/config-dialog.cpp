#include "text.hpp"
#include "property-form-widget.hpp"
#include "icons.hpp"
#include "../model/stream-platforms.hpp"
#include "../state/link-state.hpp"
#include <QLineEdit>
#include <QTimer>
#include "config-dialog.hpp"
#include "ffmpeg-output-dialog.hpp"
#include "record-output-dialog.hpp"
#include "stream-output-dialog.hpp"
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QCompleter>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTextEdit>
#include <QUrl>
#include <QSignalBlocker>
#include "color.hpp"
#include "widgets/focus-scroll-spinbox.hpp"
#include <sstream>

#ifndef _WIN32
#include <dlfcn.h>
#endif
#include "name-dialog.hpp"


template<typename T> std::string to_string_with_precision(const T a_value, const int n = 6)
{
	std::ostringstream out;
	out.precision(n);
	out << std::fixed << a_value;
	return std::move(out).str();
}

void RemoveWidget(QWidget *widget);

void RemoveLayoutItem(QLayoutItem *item)
{
	if (!item) {
		return;
	}
	RemoveWidget(item->widget());
	if (item->layout()) {
		while (QLayoutItem *item2 = item->layout()->takeAt(0)) {
			RemoveLayoutItem(item2);
		}
	}
	delete item;
}

void RemoveWidget(QWidget *widget)
{
	if (!widget) {
		return;
	}
	if (widget->layout()) {
		auto l = widget->layout();
		QLayoutItem *item;
		while (l->count() > 0 && (item = l->takeAt(0))) {
			RemoveLayoutItem(item);
		}
		delete l;
	}
	delete widget;
}

OBSBasicSettings::OBSBasicSettings(fiji::controller::SettingsController &settings, QMainWindow *parent)
	: QDialog(parent),
	  settings_(settings)
{
	setMinimumWidth(983);
	setMinimumHeight(480);
	setWindowTitle(fiji::view::moduleText("FijiSuiteSettings"));
	setSizeGripEnabled(true);


	listWidget = new QListWidget(this);

	listWidget->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Expanding);
	listWidget->setMaximumWidth(180);
	QListWidgetItem *listwidgetitem = new QListWidgetItem(listWidget);
	listwidgetitem->setIcon(QIcon(QString::fromUtf8(":/settings/images/settings/general.svg")));
	//listwidgetitem->setProperty("themeID", QVariant(QString::fromUtf8("configIconSmall")));
	//listwidgetitem->setProperty("class", "icon-gear");
	//cogsIcon
	listwidgetitem->setText(fiji::view::moduleText("General"));

	listwidgetitem = new QListWidgetItem(listWidget);
	listwidgetitem->setIcon(QIcon(QString::fromUtf8(":/settings/images/settings/output.svg")));
	listwidgetitem->setText(fiji::view::moduleText("Canvas"));

	listwidgetitem = new QListWidgetItem(listWidget);
	listwidgetitem->setIcon(QIcon(QString::fromUtf8(":/settings/images/settings/stream.svg")));
	listwidgetitem->setText(fiji::view::moduleText("Output"));

	listwidgetitem = new QListWidgetItem(listWidget);
	listwidgetitem->setIcon(fiji::view::defaultIcon());
	listwidgetitem->setText(fiji::view::moduleText("SetupTroubleshooter"));
	listwidgetitem->setHidden(true);

	listwidgetitem = new QListWidgetItem(listWidget);
	listwidgetitem->setIcon(fiji::view::defaultIcon());
	listwidgetitem->setText(fiji::view::moduleText("Help"));

	listWidget->setCurrentRow(0);
	listWidget->setSpacing(1);

	auto settingsPages = new QStackedWidget;
	settingsPages->setContentsMargins(0, 0, 0, 0);
	settingsPages->setFrameShape(QFrame::NoFrame);
	settingsPages->setLineWidth(0);

	QWidget *generalPage = new QWidget;
	auto generalPageLayout = new QVBoxLayout;
	generalPage->setLayout(generalPageLayout);

	auto infoBox = new QGroupBox(fiji::view::moduleText("WelcomeTitle"));
	infoBox->setStyleSheet("padding-top: 12px");
	auto infoLayout = new QVBoxLayout;
	infoBox->setLayout(infoLayout);

	auto infoLabel = new QLabel(fiji::view::moduleText("WelcomeText"));
	infoLabel->setWordWrap(true);
	infoLayout->addWidget(infoLabel, 1);

	auto buttonGroupBox = new QWidget();
	auto buttonLayout = new QHBoxLayout;
	buttonLayout->setSpacing(8);
	buttonLayout->setAlignment(Qt::AlignCenter);

	generalCanvasButton = new QToolButton();
	generalCanvasButton->setText(fiji::view::moduleText("SettingsCanvasButton"));
	generalCanvasButton->setIcon(QIcon(QString::fromUtf8(":/settings/images/settings/output.svg")));
	//generalCanvasButton->setIconSize(QSize(100, 100));

	generalOutputsButton = new QToolButton();
	generalOutputsButton->setText(fiji::view::moduleText("SettingsOutputsButton"));
	generalOutputsButton->setIcon(QIcon(QString::fromUtf8(":/settings/images/settings/stream.svg")));
	//generalOutputsButton->setIconSize(QSize(100, 100));

	generalHelpButton = new QToolButton();
	generalHelpButton->setText(fiji::view::moduleText("SettingsHelpButton"));
	generalHelpButton->setIcon(fiji::view::defaultIcon());
	//generalHelpButton->setIconSize(QSize(100, 100));

	buttonLayout->addWidget(generalCanvasButton, 0);
	buttonLayout->addWidget(generalOutputsButton, 0);
	buttonLayout->addWidget(generalHelpButton, 0);

	buttonGroupBox->setLayout(buttonLayout);

	generalPageLayout->addWidget(infoBox, 0);
	generalPageLayout->addWidget(buttonGroupBox, 1);

	// Read at startup, so a change applies the next time OBS starts.
	auto remoteControl = new QCheckBox(fiji::view::moduleText("RemoteControl"));
	remoteControl->setChecked(settings_.userBool("RemoteControl"));
	connect(remoteControl, &QCheckBox::toggled, this, [this](bool checked) { settings_.setUserBool("RemoteControl", checked); });
	generalPageLayout->addWidget(remoteControl, 0);

	// One request to GitHub per OBS start; see controller/update-checker.hpp.
	auto checkForUpdates = new QCheckBox(fiji::view::moduleText("CheckForUpdates"));
	checkForUpdates->setChecked(settings_.userBool("CheckForUpdates"));
	connect(checkForUpdates, &QCheckBox::toggled, this, [this](bool checked) { settings_.setUserBool("CheckForUpdates", checked); });
	generalPageLayout->addWidget(checkForUpdates, 0);

	// Optional link to a Fiji-chan bot. The address holds the channel's secret, so it is masked.
	auto botRow = new QHBoxLayout;
	botRow->addWidget(new QLabel(fiji::view::moduleText("BotAddress")));
	auto botAddress = new QLineEdit;
	botAddress->setEchoMode(QLineEdit::Password);
	botAddress->setPlaceholderText(QStringLiteral("wss://"));
	botAddress->setText(settings_.userString("BotAddress"));
	botRow->addWidget(botAddress, 1);
	auto botStatus = new QLabel;
	botRow->addWidget(botStatus);
	connect(botAddress, &QLineEdit::editingFinished, this, [this, botAddress] {
		const QString address = botAddress->text().trimmed();
		if (address == settings_.userString("BotAddress")) {
			return;
		}
		settings_.setUserString("BotAddress", address);
		if (settings_.setBotAddress) {
			settings_.setBotAddress(address);
		}
	});
	// The status follows the link's state machine (STANDALONE / CONNECTING / LINKED) and says why.
	auto showBotStatus = [this, botStatus] {
		auto link = settings_.link ? settings_.link() : nullptr;
		if (!link) {
			botStatus->setText(fiji::view::moduleText("BotOff"));
			return;
		}
		using fiji::state::LinkReason;
		using fiji::state::LinkStateId;
		const char *key = "BotOff";
		switch (link->state()) {
		case LinkStateId::STANDALONE:
			key = link->lastReason() == LinkReason::BadAddress        ? "BotBadAddress"
			      : link->lastReason() == LinkReason::VersionMismatch ? "BotVersionMismatch"
										  : "BotOff";
			break;
		case LinkStateId::CONNECTING:
			key = "BotConnecting";
			break;
		case LinkStateId::LINKED:
			key = "BotConnected";
			break;
		}
		auto text = fiji::view::moduleText(key);
		if (link->state() == LinkStateId::CONNECTING && !link->lastDetail().isEmpty()) {
			text += QStringLiteral(" (") + link->lastDetail() + QStringLiteral(")");
		}
		botStatus->setText(text);
		botStatus->setToolTip(link->twitchFeaturesAvailable() ? QString()
								      : fiji::view::moduleText("BotStandaloneHint"));
	};
	if (auto link = settings_.link ? settings_.link() : nullptr) {
		connect(link, &fiji::state::LinkStateMachine::stateChanged, botStatus, showBotStatus);
		connect(link, &fiji::state::LinkStateMachine::reasonChanged, botStatus, showBotStatus);
	}
	showBotStatus();
	generalPageLayout->addLayout(botRow);

	// Decks: the address of the board served from inside OBS. It contains a secret, so it is masked.
	auto deckRow = new QHBoxLayout;
	deckRow->addWidget(new QLabel(fiji::view::moduleText("DeckAddress")));
	auto deckAddress = new QLineEdit;
	deckAddress->setReadOnly(true);
	deckAddress->setEchoMode(QLineEdit::Password);
	deckRow->addWidget(deckAddress, 1);
	auto deckShow = new QPushButton(fiji::view::moduleText("DeckShow"));
	deckShow->setCheckable(true);
	connect(deckShow, &QPushButton::toggled, [deckAddress](bool on) {
		deckAddress->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password);
	});
	deckRow->addWidget(deckShow);
	auto deckReset = new QPushButton(fiji::view::moduleText("DeckReset"));
	deckRow->addWidget(deckReset);
	auto deckNetwork = new QCheckBox(fiji::view::moduleText("DeckNetwork"));
	auto showDeckAddress = [this, deckAddress, deckNetwork] {
		const QString network = settings_.deckAddress ? settings_.deckAddress(true) : QString();
		const QString local = settings_.deckAddress ? settings_.deckAddress(false) : QString();
		deckAddress->setText(deckNetwork->isChecked() && !network.isEmpty() ? network : local);
	};
	deckNetwork->setChecked(settings_.userBool("DeckNetwork"));
	connect(deckNetwork, &QCheckBox::toggled, this, [this, showDeckAddress](bool checked) {
		settings_.setUserBool("DeckNetwork", checked);
		if (settings_.restartDeckServer) {
			settings_.restartDeckServer(); // listens on the new set of addresses
		}
		showDeckAddress();
	});
	connect(deckReset, &QPushButton::clicked, this, [this, showDeckAddress] {
		if (settings_.resetDeckToken) {
			settings_.resetDeckToken();
		}
		showDeckAddress();
	});
	showDeckAddress();
	generalPageLayout->addLayout(deckRow);
	generalPageLayout->addWidget(deckNetwork, 0);

	QScrollArea *scrollArea = new QScrollArea;
	scrollArea->setWidget(generalPage);
	scrollArea->setWidgetResizable(true);
	scrollArea->setLineWidth(0);
	scrollArea->setFrameShape(QFrame::NoFrame);
	settingsPages->addWidget(scrollArea);

	auto canvasPage = new QGroupBox;
	canvasPage->setProperty("customTitle", QVariant(true));
	canvasPage->setStyleSheet(QString("QGroupBox[customTitle=\"true\"]{ padding-top: 4px;}"));
	canvasPage->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);

	scrollArea = new QScrollArea;
	scrollArea->setWidget(canvasPage);
	scrollArea->setWidgetResizable(true);
	scrollArea->setLineWidth(0);
	scrollArea->setFrameShape(QFrame::NoFrame);
	settingsPages->addWidget(scrollArea);

	auto outputsPage = new QGroupBox;
	outputsPage->setProperty("customTitle", QVariant(true));
	outputsPage->setStyleSheet(QString("QGroupBox[customTitle=\"true\"]{ padding-top: 4px;}"));
	outputsPage->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);

	scrollArea = new QScrollArea;
	scrollArea->setWidget(outputsPage);
	scrollArea->setWidgetResizable(true);
	scrollArea->setLineWidth(0);
	scrollArea->setFrameShape(QFrame::NoFrame);
	settingsPages->addWidget(scrollArea);

	troubleshooterText = new QTextEdit;
	troubleshooterText->setReadOnly(true);

	scrollArea = new QScrollArea;
	scrollArea->setWidget(troubleshooterText);
	scrollArea->setWidgetResizable(true);
	scrollArea->setLineWidth(0);
	scrollArea->setFrameShape(QFrame::NoFrame);
	settingsPages->addWidget(scrollArea);

	// Help page
	auto helpPage = new QWidget;
	auto helpPageLayout = new QVBoxLayout;
	helpPage->setLayout(helpPageLayout);
	scrollArea = new QScrollArea;
	scrollArea->setWidget(helpPage);
	scrollArea->setWidgetResizable(true);
	scrollArea->setLineWidth(0);
	scrollArea->setFrameShape(QFrame::NoFrame);

	auto helpInfoBox = new QGroupBox(fiji::view::moduleText("HelpTitle"));
	helpInfoBox->setStyleSheet("padding-top: 12px");
	auto helpLayout = new QVBoxLayout;
	helpInfoBox->setLayout(helpLayout);

	auto helpLabel = new QLabel(fiji::view::moduleText("HelpText"));
	helpLabel->setStyleSheet("font-size: 14px");
	helpLabel->setWordWrap(true);
	helpLabel->setTextFormat(Qt::RichText);
	helpLabel->setOpenExternalLinks(true);
	helpLayout->addWidget(helpLabel, 1);
	helpPageLayout->addWidget(helpInfoBox, 1, Qt::AlignTop);

	settingsPages->addWidget(scrollArea);

	//canvasPage

	canvasLayout = new QFormLayout;
	canvasLayout->setContentsMargins(9, 2, 9, 9);
	canvasLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	canvasLayout->setLabelAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);

	auto canvas_title_layout = new QHBoxLayout;
	auto canvas_title = new QLabel(fiji::view::moduleText("Canvas"));
	canvas_title->setStyleSheet(QString::fromUtf8("font-weight: bold;"));
	canvas_title_layout->addWidget(canvas_title, 0, Qt::AlignLeft);
	//guide_link->setOpenExternalLinks(true);

	auto addButton = new QPushButton(QIcon(":/res/images/plus.svg"), fiji::view::moduleText("AddCanvas"));
	addButton->setProperty("themeID", QVariant(QString::fromUtf8("addIconSmall")));
	addButton->setProperty("class", "icon-plus");

	connect(addButton, &QPushButton::clicked, [this] { AddCanvas(); });

	//streaming_title_layout->addWidget(guide_link, 0, Qt::AlignRight);
	canvas_title_layout->addWidget(addButton, 0, Qt::AlignRight);

	canvasLayout->addRow(canvas_title_layout);

	auto mainCanvasGroup = new QGroupBox;
	mainCanvasGroup->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
	mainCanvasGroup->setStyleSheet(QString("QGroupBox{background-color: %1; padding-top: 4px;}")
					       .arg(palette().color(QPalette::ColorRole::Mid).name(QColor::HexRgb)));

	auto mainCanvasGroupLayout = new QFormLayout;
	mainCanvasGroupLayout->setContentsMargins(9, 2, 9, 9);
	mainCanvasGroupLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	mainCanvasGroupLayout->setLabelAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);

	auto mainTitle = new QLabel(fiji::view::moduleText("SettingsMainCanvasTitle"));
	mainTitle->setStyleSheet("font-weight: bold;");
	mainCanvasGroupLayout->addRow(mainTitle);

	auto mainDescription = new QLabel(fiji::view::moduleText("SettingsMainCanvasDescription"));
	//	mainTitle->setStyleSheet(QString::fromUtf8("font-weight: bold;"));
	mainCanvasGroupLayout->addRow(mainDescription);

	mainCanvasGroup->setLayout(mainCanvasGroupLayout);

	canvasLayout->addRow(mainCanvasGroup);

	canvasPage->setLayout(canvasLayout);

	outputsLayout = new QFormLayout;
	outputsLayout->setContentsMargins(9, 2, 9, 9);
	outputsLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	outputsLayout->setLabelAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);

	auto output_title_layout = new QHBoxLayout;
	auto output_title = new QLabel(fiji::view::moduleText("Outputs"));
	output_title->setStyleSheet(QString::fromUtf8("font-weight: bold;"));
	output_title_layout->addWidget(output_title, 0, Qt::AlignLeft);
	//guide_link->setOpenExternalLinks(true);
	//	addButton = new QPushButton(QIcon(":/res/images/plus.svg"), fiji::view::moduleText("AddOutput"));
	//	addButton->setProperty("themeID", QVariant(QString::fromUtf8("addIconSmall")));
	// 	addButton->setProperty("class", "icon-plus");
	//	connect(addButton, &QPushButton::clicked, [this] {
	//		if (!vertical_outputs)
	//			return;
	//		auto s = fiji::model::Data();
	//		s.setString("name", fiji::view::moduleText("Unnamed"));
	//		vertical_outputs.append(s);
	//		AddServer(outputsLayout, s);
	//		(void)0;
	//	});

	auto outputAddButton = new QPushButton(QIcon(":/res/images/plus.svg"), fiji::view::moduleText("AddOutput"));
	outputAddButton->setProperty("themeID", QVariant(QString::fromUtf8("addIconSmall")));
	outputAddButton->setProperty("class", "icon-plus");
	connect(outputAddButton, &QPushButton::clicked, [this] {
		QMenu addMenu;

		auto a =
			addMenu.addAction(QIcon(":/fiji/media/stream.svg"), fiji::view::moduleText("AddStreamOutput"));
		connect(a, &QAction::triggered, [this] { AddStream(); });

		a = addMenu.addAction(QIcon(":/fiji/media/record.svg"), fiji::view::moduleText("AddRecordOutput"));
		connect(a, &QAction::triggered, [this] { AddRecord(false); });
		//a->setEnabled(false);
		a = addMenu.addAction(QIcon(":/fiji/media/backtrack_off.svg"),
				      fiji::view::moduleText("AddBacktrackOutput"));
		connect(a, &QAction::triggered, [this] { AddRecord(true); });
		a = addMenu.addAction(QIcon(":/fiji/media/virtual_cam_off.svg"),
				      fiji::view::moduleText("AddVirtualCameraOutput"));
		connect(a, &QAction::triggered, [this] { AddVirtualCam(); });
		a = addMenu.addAction(QIcon(":/fiji/media/ffmpeg_off.svg"), fiji::view::moduleText("AddFfmpegOutput"));
		connect(a, &QAction::triggered, [this] { AddFfmpeg(); });
		addMenu.exec(QCursor::pos());
	});

	output_title_layout->addWidget(outputAddButton, 0, Qt::AlignRight);

	outputsLayout->addRow(output_title_layout);

	auto outputGroup = new QGroupBox;
	outputGroup->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
	outputGroup->setStyleSheet(QString("QGroupBox{background-color: %1; padding-top: 4px;}")
					   .arg(palette().color(QPalette::ColorRole::Mid).name(QColor::HexRgb)));

	auto outputLayout = new QFormLayout;
	outputLayout->setContentsMargins(9, 2, 9, 9);
	outputLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	outputLayout->setLabelAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);

	auto mainTitle2 = new QLabel(fiji::view::moduleText("SettingsMainOutputTitle"));
	mainTitle2->setStyleSheet("font-weight: bold;");
	outputLayout->addRow(mainTitle2);

	auto mainDescription2 = new QLabel(fiji::view::moduleText("SettingsMainOutputDescription"));

	//	mainTitle->setStyleSheet(QString::fromUtf8("font-weight: bold;"));
	outputLayout->addRow(mainDescription2);

	auto mainOutputLayout = new QHBoxLayout;
	mainStream = new QCheckBox(fiji::view::moduleText("Stream"));
	mainStream->setIcon(QIcon(":/fiji/media/stream.svg"));
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
	connect(mainStream, &QCheckBox::checkStateChanged, [this] {
#else
	connect(mainStream, &QCheckBox::stateChanged, [this] {
#endif
		main_settings.setBool("main_stream_output_show", mainStream->isChecked());
	});
	mainOutputLayout->addWidget(mainStream);
	mainRecord = new QCheckBox(fiji::view::moduleText("Record"));
	mainRecord->setIcon(QIcon(":/fiji/media/record.svg"));
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
	connect(mainRecord, &QCheckBox::checkStateChanged, [this] {
#else
	connect(mainRecord, &QCheckBox::stateChanged, [this] {
#endif
		main_settings.setBool("main_record_output_show", mainRecord->isChecked());
	});
	mainOutputLayout->addWidget(mainRecord);
	mainBacktrack = new QCheckBox(fiji::view::moduleText("Backtrack"));
	mainBacktrack->setIcon(QIcon(":/fiji/media/backtrack_off.svg"));
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
	connect(mainBacktrack, &QCheckBox::checkStateChanged, [this] {
#else
	connect(mainBacktrack, &QCheckBox::stateChanged, [this] {
#endif
		main_settings.setBool("main_backtrack_output_show", mainBacktrack->isChecked());
	});
	mainOutputLayout->addWidget(mainBacktrack);
	mainVirtualCam = new QCheckBox(fiji::view::moduleText("VirtualCamera"));
	mainVirtualCam->setIcon(QIcon(":/fiji/media/virtual_cam_off.svg"));
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
	connect(mainVirtualCam, &QCheckBox::checkStateChanged, [this] {
#else
	connect(mainVirtualCam, &QCheckBox::stateChanged, [this] {
#endif
		main_settings.setBool("main_virtual_cam_output_show", mainVirtualCam->isChecked());
	});
	mainOutputLayout->addWidget(mainVirtualCam);
	outputLayout->addRow(fiji::view::moduleText("SettingsMainOutputShow"), mainOutputLayout);

	outputGroup->setLayout(outputLayout);

	outputsLayout->addRow(outputGroup);

	outputsPage->setLayout(outputsLayout);

	///
	const auto version =
		new QLabel(fiji::view::moduleText("Version") + " " + settings_.pluginVersion);
	version->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);

	auto buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);

	connect(buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

	QHBoxLayout *bottomLayout = new QHBoxLayout;
	bottomLayout->addWidget(version, 1, Qt::AlignLeft);
	bottomLayout->addWidget(buttonBox, 0, Qt::AlignRight);

	QHBoxLayout *contentLayout = new QHBoxLayout;
	contentLayout->addWidget(listWidget);

	contentLayout->addWidget(settingsPages, 1);

	listWidget->connect(listWidget, &QListWidget::currentRowChanged, settingsPages, &QStackedWidget::setCurrentIndex);
	listWidget->setCurrentRow(0);

	QVBoxLayout *vlayout = new QVBoxLayout;
	vlayout->setContentsMargins(11, 11, 11, 11);
	vlayout->addLayout(contentLayout);
	vlayout->addLayout(bottomLayout);
	setLayout(vlayout);

	// Button connects for general page, clean this up in the future when we abstract pages
	connect(generalCanvasButton, &QPushButton::clicked, [this] { listWidget->setCurrentRow(1); });

	connect(generalOutputsButton, &QPushButton::clicked, [this] { listWidget->setCurrentRow(2); });

	connect(generalHelpButton, &QPushButton::clicked, [this] { listWidget->setCurrentRow(listWidget->count() - 1); });

}

OBSBasicSettings::~OBSBasicSettings() = default; // the encoder forms are children of the dialog

QIcon OBSBasicSettings::GetGeneralIcon() const
{
	return listWidget->item(0)->icon();
}

QIcon OBSBasicSettings::GetAppearanceIcon() const
{
	return QIcon();
}

QIcon OBSBasicSettings::GetStreamIcon() const
{
	return listWidget->item(2)->icon();
}

QIcon OBSBasicSettings::GetOutputIcon() const
{
	return listWidget->item(1)->icon();
}

QIcon OBSBasicSettings::GetAudioIcon() const
{
	return QIcon();
}

QIcon OBSBasicSettings::GetVideoIcon() const
{
	return QIcon();
}

QIcon OBSBasicSettings::GetHotkeysIcon() const
{
	return QIcon();
}

QIcon OBSBasicSettings::GetAccessibilityIcon() const
{
	return QIcon();
}

QIcon OBSBasicSettings::GetAdvancedIcon() const
{
	return QIcon();
}

QIcon OBSBasicSettings::GetHelpIcon() const
{
	return listWidget->item(4)->icon();
}

QIcon OBSBasicSettings::GetCanvasIcon() const
{
	return listWidget->item(1)->icon();
}

void OBSBasicSettings::SetGeneralIcon(const QIcon &icon)
{
	listWidget->item(0)->setIcon(icon);
}

void OBSBasicSettings::SetAppearanceIcon(const QIcon &icon)
{
	Q_UNUSED(icon);
}

void OBSBasicSettings::SetStreamIcon(const QIcon &icon)
{
	//listWidget->item(1)->setIcon(icon);
	listWidget->item(2)->setIcon(icon);
	generalOutputsButton->setIcon(icon);
}

void OBSBasicSettings::SetOutputIcon(const QIcon &icon)
{
	Q_UNUSED(icon);
	listWidget->item(1)->setIcon(icon);
	generalCanvasButton->setIcon(icon);
}

void OBSBasicSettings::SetAudioIcon(const QIcon &icon)
{
	Q_UNUSED(icon);
}

void OBSBasicSettings::SetVideoIcon(const QIcon &icon)
{
	Q_UNUSED(icon);
}

void OBSBasicSettings::SetHotkeysIcon(const QIcon &icon)
{
	Q_UNUSED(icon);
}

void OBSBasicSettings::SetAccessibilityIcon(const QIcon &icon)
{
	Q_UNUSED(icon);
}

void OBSBasicSettings::SetAdvancedIcon(const QIcon &icon)
{
	Q_UNUSED(icon);
}

void OBSBasicSettings::SetHelpIcon(const QIcon &icon)
{
	listWidget->item(4)->setIcon(icon);
	generalHelpButton->setIcon(icon);
}

void OBSBasicSettings::SetCanvasIcon(const QIcon &icon)
{
	listWidget->item(1)->setIcon(icon);
	generalCanvasButton->setIcon(icon);
}

void OBSBasicSettings::AddCanvas(QFormLayout *canvasesLayout, fiji::model::Data settings, fiji::model::DataArray canvas)
{
	auto canvasGroup = new QGroupBox;
	canvasGroup->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
	canvasGroup->setProperty("altColor", QVariant(true));
	canvasGroup->setProperty("customTitle", QVariant(true));
	canvasGroup->setStyleSheet(
		QString("QGroupBox[altColor=\"true\"]{background-color: %1;} QGroupBox[customTitle=\"true\"]{padding-top: 4px;}")
			.arg(palette().color(QPalette::ColorRole::Mid).name(QColor::HexRgb)));

	auto canvasLayout = new QFormLayout;
	canvasLayout->setContentsMargins(9, 2, 9, 2);

	canvasLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	canvasLayout->setLabelAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);

	// Title
	auto canvas_title_layout = new QHBoxLayout;

	//auto platformIconLabel = new QLabel;
	//auto platformIcon = ConfigUtils::fiji::view::platformIcon(settings.getString("stream_server"));
	//platformIconLabel->setPixmap(platformIcon.pixmap(36, 36));
	//canvas_title_layout->addWidget(platformIconLabel, 0);

	//auto canvas_title = new QLabel(settings.getString("name"));
	auto canvas_title = new QToolButton;
	canvas_title->setText(settings.getString("name"));
	canvas_title->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	canvas_title->setArrowType(Qt::ArrowType::RightArrow);
	canvas_title->setCheckable(true);
	canvas_title->setChecked(false);
	canvas_title->setStyleSheet(QString("QToolButton{background-color: %1;font-weight: bold;border: none;}")
					    .arg(palette().color(QPalette::ColorRole::Mid).name(QColor::HexRgb)));
	canvas_title_layout->addWidget(canvas_title, 1, Qt::AlignLeft);

	auto canvas_color = new QPushButton(QString::fromUtf8("Color"));
	auto c = color_from_int(settings.getInt("color"));
	canvas_color->setStyleSheet(QString("border: 2px solid %1;").arg(c.name(QColor::HexRgb)));
	canvas_title_layout->addWidget(canvas_color, 0, Qt::AlignCenter);
	connect(canvas_color, &QPushButton::clicked, [this, canvas_color, settings] {
		auto currentColor = color_from_int(settings.getInt("color"));
		QColor newColor = QColorDialog::getColor(currentColor, this, fiji::view::moduleText("SelectColor"));
		if (newColor.isValid()) {
			settings.setInt("color", color_to_int(newColor));
			canvas_color->setStyleSheet(QString("border: 2px solid %1;").arg(newColor.name(QColor::HexRgb)));
		}
	});

	const bool expanded = settings.getBool("expanded");
	auto advancedGroup = new QFrame;
	advancedGroup->setContentsMargins(0, 4, 0, 0);

	if (expanded) {
		canvas_title->setArrowType(Qt::ArrowType::DownArrow);
	} else {
		advancedGroup->setVisible(false);
	}

	connect(canvas_title, &QToolButton::toggled, [advancedGroup, canvas_title, settings](bool checked) {
		advancedGroup->setVisible(checked);
		settings.setBool("expanded", checked);
		canvas_title->setArrowType(checked ? Qt::ArrowType::DownArrow : Qt::ArrowType::RightArrow);
	});

	auto advancedGroupLayout = new QFormLayout;
	advancedGroup->setLayout(advancedGroupLayout);

	auto nameEdit = new QLineEdit(settings.getString("name"));
	advancedGroupLayout->addRow(fiji::view::moduleText("CanvasName"), nameEdit);
	connect(nameEdit, &QLineEdit::textChanged, [this, nameEdit, settings, canvas, canvas_title] {
		auto newName = nameEdit->text().trimmed();
		if (newName.isEmpty()) {
			newName = fiji::view::moduleText("Unnamed");
			nameEdit->setText(newName);
		}
		settings.setString("name", newName.toUtf8().constData());
		canvas_title->setText(newName);
	});

	auto colorFormat = new QComboBox;
	colorFormat->addItem(fiji::view::moduleText("CanvasColorFormatMain"), "");
	colorFormat->addItem(fiji::view::obsText("Basic.Settings.Advanced.Video.ColorFormat.NV12"),
			     "NV12");
	colorFormat->addItem(fiji::view::obsText("Basic.Settings.Advanced.Video.ColorFormat.I420"),
			     "I420");
	colorFormat->addItem(fiji::view::obsText("Basic.Settings.Advanced.Video.ColorFormat.I444"),
			     "I444");
	colorFormat->addItem(fiji::view::obsText("Basic.Settings.Advanced.Video.ColorFormat.P010"),
			     "P010");
	colorFormat->addItem(fiji::view::obsText("Basic.Settings.Advanced.Video.ColorFormat.I010"),
			     "I010");
	colorFormat->addItem(fiji::view::obsText("Basic.Settings.Advanced.Video.ColorFormat.P216"),
			     "P216");
	colorFormat->addItem(fiji::view::obsText("Basic.Settings.Advanced.Video.ColorFormat.P416"),
			     "P416");
	colorFormat->addItem(fiji::view::obsText("Basic.Settings.Advanced.Video.ColorFormat.BGRA"),
			     "BGRA");
	auto cf = settings.getString("color_format");
	for (auto i = 0; i < colorFormat->count(); i++) {
		if (colorFormat->itemData(i).toString() == cf) {
			colorFormat->setCurrentIndex(i);
			break;
		}
	}
	if (colorFormat->currentIndex() == -1) {
		colorFormat->setCurrentIndex(0);
	}

	connect(colorFormat, &QComboBox::currentIndexChanged, [this, colorFormat, settings] {
		auto text = colorFormat->currentData().toString();
		settings.setString("color_format", text.toUtf8().constData());
	});

	auto resolution = new QComboBox;
	resolution->setEditable(true);
	resolution->addItem("720x1280");
	resolution->addItem("1080x1920");
	resolution->addItem("1080x1350");
	resolution->addItem("1280x720");
	resolution->addItem("1920x1080");
	resolution->addItem("2560x1440");
	resolution->addItem("3840x2160");
	auto canvas_width = settings.getInt("width");
	if (canvas_width < 1) {
		canvas_width = 1080;
	}
	auto canvas_height = settings.getInt("height");
	if (canvas_height < 1) {
		canvas_height = 1920;
	}
	resolution->setCurrentText(QString::number(canvas_width) + "x" + QString::number(canvas_height));

	connect(resolution, &QComboBox::editTextChanged, [this, resolution, settings] {
		auto text = resolution->currentText().trimmed();
		auto parts = text.split('x');
		if (parts.size() != 2) {
			return;
		}
		bool ok1 = false;
		bool ok2 = false;
		auto width = parts[0].toInt(&ok1);
		auto height = parts[1].toInt(&ok2);
		if (!ok1 || !ok2 || width < 1 || height < 1) {
			return;
		}
		settings.setInt("width", width);
		settings.setInt("height", height);
	});

	auto cloneCombo = new QComboBox;
	for (const auto &canvas : settings_.canvases()) {
		cloneCombo->addItem(canvas.name);
	}
	cloneCombo->setCurrentText(settings.getString("clone"));
	connect(cloneCombo, &QComboBox::currentTextChanged, [this, cloneCombo, settings] {
		auto text = cloneCombo->currentText().trimmed();
		settings.setString("clone", text.toUtf8().constData());
	});

	auto replaceLayout = new QGridLayout;
	auto replaceLabel = new QLabel(fiji::view::moduleText("CanvasCloneReplace"));
	replaceLayout->addWidget(replaceLabel, 0, 0);
	auto replacementLabel = new QLabel(fiji::view::moduleText("CanvasCloneReplacement"));
	replaceLayout->addWidget(replacementLabel, 0, 1);
	auto replace_sources = settings.getArray("replace_sources");
	if (!replace_sources) {
		replace_sources = fiji::model::DataArray();
		settings.setArray("replace_sources", replace_sources);
	}
	for (int i = 0; i < 5; i++) {
		fiji::model::Data item = replace_sources.item(i);
		if (!item) {
			item = fiji::model::Data();
			replace_sources.append(item);
		}
		auto sourceCombo = new QComboBox;
		sourceCombo->setEditable(true);
		sourceCombo->insertItem(0, "");
		connect(sourceCombo, &QComboBox::editTextChanged, [this, sourceCombo, item] {
			auto text = sourceCombo->currentText().trimmed();
			item.setString("source", text.toUtf8().constData());
		});
		sourceCombos.push_back(std::make_pair(sourceCombo, item.getString("source")));

		auto replaceCombo = new QComboBox;
		replaceCombo->setEditable(true);
		replaceCombo->insertItem(0, "");
		connect(replaceCombo, &QComboBox::editTextChanged, [this, replaceCombo, item] {
			auto text = replaceCombo->currentText().trimmed();
			item.setString("replacement", text.toUtf8().constData());
		});
		sourceCombos.push_back(std::make_pair(replaceCombo, item.getString("replacement")));
		replaceLayout->addWidget(sourceCombo, i + 1, 0);
		replaceLayout->addWidget(replaceCombo, i + 1, 1);

	}

	bool clone = (settings.getString("type") == "clone");

	auto canvas_type = new QComboBox;
	canvas_type->addItem(fiji::view::moduleText("ExtraCanvas"), "extra");
	canvas_type->addItem(fiji::view::moduleText("CanvasClone"), "clone");
	if (clone) {
		canvas_type->setCurrentIndex(1);
	} else {
		canvas_type->setCurrentIndex(0);
	}
	advancedGroupLayout->addRow(fiji::view::moduleText("CanvasType"), canvas_type);
	connect(canvas_type, &QComboBox::currentIndexChanged,
		[this, canvas_type, settings, advancedGroupLayout, resolution, cloneCombo, replaceLayout] {
			auto text = canvas_type->currentData().toString();
			settings.setString("type", text.toUtf8().constData());
			bool clone = text == "clone";
			advancedGroupLayout->setRowVisible(resolution, !clone);
			advancedGroupLayout->setRowVisible(cloneCombo, clone);
			advancedGroupLayout->setRowVisible(replaceLayout, clone);
		});

	advancedGroupLayout->addRow(fiji::view::moduleText("CanvasResolution"), resolution);
	advancedGroupLayout->setRowVisible(resolution, !clone);
	advancedGroupLayout->addRow(fiji::view::moduleText("CanvasClone"), cloneCombo);
	advancedGroupLayout->setRowVisible(cloneCombo, clone);
	advancedGroupLayout->addRow(fiji::view::obsText("Basic.Settings.Advanced.Video.ColorFormat"),
				    colorFormat);
	advancedGroupLayout->addRow(replaceLayout);
	advancedGroupLayout->setRowVisible(replaceLayout, clone);

	// Remove button
	auto removeButton =
		new QPushButton(QIcon(":/res/images/minus.svg"), fiji::view::obsText("Remove"));
	removeButton->setProperty("themeID", QVariant(QString::fromUtf8("removeIconSmall")));
	removeButton->setProperty("class", "icon-minus");
	connect(removeButton, &QPushButton::clicked, [this, canvasLayout, canvasGroup, settings, canvas, canvas_title] {
		QMessageBox mb(QMessageBox::Question, fiji::view::obsText("ConfirmRemove.Title"),
			       fiji::view::obsText("ConfirmRemove.Text").arg(canvas_title->text()),
			       QMessageBox::StandardButtons(QMessageBox::Yes | QMessageBox::No));
		mb.setDefaultButton(QMessageBox::NoButton);
		if (mb.exec() != QMessageBox::Yes) {
			return;
		}

		canvasLayout->removeWidget(canvasGroup);
		RemoveWidget(canvasGroup);
		settings.setBool("delete", true);
	});
	canvas_title_layout->addWidget(removeButton, 0, Qt::AlignRight);

	canvasLayout->addRow(canvas_title_layout);

	canvasLayout->addRow(advancedGroup);

	canvasGroup->setLayout(canvasLayout);

	canvasesLayout->addRow(canvasGroup);
}

void OBSBasicSettings::AddUnmanagedCanvas(std::string name)
{
	auto canvasGroup = new QGroupBox();
	canvasGroup->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
	canvasGroup->setProperty("altColor", QVariant(true));
	canvasGroup->setProperty("customTitle", QVariant(true));
	canvasGroup->setStyleSheet(
		QString("QGroupBox[altColor=\"true\"]{background-color: %1;} QGroupBox[customTitle=\"true\"]{padding-top: 4px;}")
			.arg(palette().color(QPalette::ColorRole::Mid).name(QColor::HexRgb)));

	// Title
	auto canvas_title_layout = new QHBoxLayout;

	canvas_title_layout->addWidget(new QLabel(QString::fromStdString(name)), 1, Qt::AlignLeft);

	canvas_title_layout->addWidget(new QLabel(fiji::view::moduleText("UnmanagedCanvas")), 1, Qt::AlignLeft);

	auto addButton = new QPushButton(QIcon(":/res/images/plus.svg"), fiji::view::moduleText("ManageCanvas"));
	addButton->setProperty("themeID", QVariant(QString::fromUtf8("addIconSmall")));
	addButton->setProperty("class", "icon-plus");

	connect(addButton, &QPushButton::clicked, [this, canvasGroup, name] {
		if (!main_settings) {
			return;
		}
		canvasLayout->removeWidget(canvasGroup);
		RemoveWidget(canvasGroup);

		auto canvases = main_settings.getArray("canvas");
		if (!canvases) {
			canvases = fiji::model::DataArray();
			main_settings.setArray("canvas", canvases);
		}
		auto s = fiji::model::Data();
		// Set the info from the output dialog
		s.setString("name", name.c_str());
		s.setInt("color", 0x1F1A17);
		s.setBool("expanded", true);

		const auto info = settings_.canvasNamed(QString::fromStdString(name));
		if (info.width > 0 && info.height > 0) {
			s.setInt("width", info.width);
			s.setInt("height", info.height);
		}
		canvases.append(s);
		AddCanvas(canvasLayout, s, canvases);
		LoadSourceCombos();
	});

	canvas_title_layout->addWidget(addButton, 0, Qt::AlignRight);

	canvasGroup->setLayout(canvas_title_layout);

	canvasLayout->addRow(canvasGroup);
}

void OBSBasicSettings::LoadSettings(fiji::model::Data settings)
{
	while (canvasLayout->rowCount() > 2) {
		auto i = canvasLayout->takeRow(2).fieldItem;
		RemoveLayoutItem(i);
		canvasLayout->removeRow(2);
	}
	hotkeys.clear();
	main_settings = settings;
	auto canvas = settings ? settings.getArray("canvas") : fiji::model::DataArray::null();

	canvas.forEach([param = (void *)(this)](fiji::model::Data data2) {
			if (data2.getBool("delete")) {
				return;
			}
			auto d = (OBSBasicSettings *)param;
			if (!d->main_settings) {
				return;
			}
			auto canvas2 = (d->main_settings).getArray("canvas");
			//auto c = obs_get_canvas_by_name(data2.getString("name"));
			d->AddCanvas(d->canvasLayout, data2, canvas2);
		});

	std::vector<std::string> not_managed_canvases;
	const QString mainCanvas = settings_.mainCanvasName();
	for (const auto &canvas : settings_.canvases()) {
		if (canvas.name != mainCanvas) {
			not_managed_canvases.push_back(canvas.name.toStdString());
		}
	}

	canvas.forEach([param = (void *)(&not_managed_canvases)](fiji::model::Data data2) {
			if (data2.getBool("delete")) {
				return;
			}
			auto canvases = (std::vector<std::string> *)param;
			auto it = std::find(canvases->begin(), canvases->end(), data2.getString("name").toStdString());
			if (it != canvases->end()) {
				canvases->erase(it);
			}
		});

	for (const auto &name : not_managed_canvases) {
		AddUnmanagedCanvas(name);
	}

	while (outputsLayout->rowCount() > 2) {
		auto i = outputsLayout->takeRow(2).fieldItem;
		RemoveLayoutItem(i);
		outputsLayout->removeRow(2);
	}
	mainStream->setChecked(settings ? settings.getBool("main_stream_output_show") : true);
	mainRecord->setChecked(settings ? settings.getBool("main_record_output_show") : true);
	mainBacktrack->setChecked(settings ? settings.getBool("main_backtrack_output_show") : true);
	mainVirtualCam->setChecked(settings ? settings.getBool("main_virtual_cam_output_show") : true);

	extra_outputs = settings ? settings.getArray("outputs") : fiji::model::DataArray::null();
	if (!extra_outputs && settings) {
		extra_outputs = fiji::model::DataArray();
		settings.setArray("outputs", extra_outputs);
	}
	extra_outputs.forEach([param = (void *)(this)](fiji::model::Data data2) {
			auto d = (OBSBasicSettings *)param;
			if (!d->main_settings) {
				return;
			}
			auto outputs2 = (d->main_settings).getArray("outputs");
			d->AddOutput(d->outputsLayout, data2, outputs2);
		});

	LoadSourceCombos();
}

void OBSBasicSettings::LoadSourceCombos()
{
	if (sourceCombos.empty()) {
		return;
	}
	for (auto it : sourceCombos) {
		it.first->blockSignals(true);
	}
	for (const auto &name : settings_.sourceNames()) {
		int index = 0;
		auto fc = sourceCombos.front().first;
		while (index < fc->count() && fc->itemText(index).compare(name, Qt::CaseInsensitive) < 0) {
			index++;
		}
		for (auto it : sourceCombos) {
			it.first->insertItem(index, name);
		}
	}
	for (auto it : sourceCombos) {
		it.first->setCurrentText(it.second);
		it.first->blockSignals(false);
	}
	sourceCombos.clear();
}

// One encoder's settings form, in a row of the layout (removed with the row).
void OBSBasicSettings::AddEncoderForm(std::map<QWidget *, fiji::controller::EncoderFormController *> &forms, QWidget *key,
				      const QString &encoder, fiji::model::Data encoderSettings, QFormLayout *layout)
{
	auto old = forms.find(key);
	if (old != forms.end()) {
		old->second->deleteLater();
		forms.erase(old);
	}
	auto controller = new fiji::controller::EncoderFormController(this);
	forms[key] = controller;
	auto form = new fiji::view::PropertyFormWidget;
	const auto built = controller->build(encoder, encoderSettings);
	form->setFields(built.fields, built.darkTheme);
	connect(form, &fiji::view::PropertyFormWidget::valueChanged, controller, &fiji::controller::EncoderFormController::setValue);
	connect(controller, &fiji::controller::EncoderFormController::visibilityChanged, form,
		&fiji::view::PropertyFormWidget::applyVisibility);
	layout->addRow(form);
}

void OBSBasicSettings::AddCanvas()
{
	QString newName = fiji::view::moduleText("FijiSuiteCanvas");
	QStringList otherNames;
	auto canvases = main_settings.getArray("canvas");
	canvases.forEach([param = (void *)(&otherNames)](fiji::model::Data data2) {
			((QStringList *)param)->append(data2.getString("name"));
		});
	otherNames.removeDuplicates();
	int i = 2;
	while (otherNames.contains(newName)) {
		newName = fiji::view::moduleText("FijiSuiteCanvas") + " " + QString::number(i++);
	}

	if (!canvases) {
		canvases = fiji::model::DataArray();
		main_settings.setArray("canvas", canvases);
	}

	auto s = fiji::model::Data();
	// Set the info from the output dialog
	s.setString("name", newName.toUtf8().constData());
	s.setInt("color", 0x1F1A17);
	s.setBool("expanded", true);
	canvases.append(s);
	AddCanvas(canvasLayout, s, canvases);
	LoadSourceCombos();

	listWidget->setCurrentRow(1);
}

void OBSBasicSettings::ShowTab(int i)
{
	listWidget->setCurrentRow(i);
}

void OBSBasicSettings::SetCreateType(const char *create_type)
{
	if (!create_type) {
		return;
	}
	if ((create_type == "stream")) {
		AddStream();
	} else if ((create_type == "record")) {
		AddRecord(false);
	} else if ((create_type == "backtrack")) {
		AddRecord(true);
	} else if ((create_type == "virtual_cam")) {
		AddVirtualCam();
	} else if ((create_type == "ffmpeg")) {
		AddFfmpeg();
	}
}


void OBSBasicSettings::AddOutput(QFormLayout *outputsLayout, fiji::model::Data settings, fiji::model::DataArray outputs, bool isNew)
{
	auto outputGroup = new QGroupBox;
	outputGroup->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
	outputGroup->setProperty("altColor", QVariant(true));
	outputGroup->setProperty("customTitle", QVariant(true));
	outputGroup->setStyleSheet(
		QString("QGroupBox[altColor=\"true\"]{background-color: %1;} QGroupBox[customTitle=\"true\"]{padding-top: 4px;}")
			.arg(palette().color(QPalette::ColorRole::Mid).name(QColor::HexRgb)));

	auto outputLayout = new QFormLayout;
	outputLayout->setContentsMargins(9, 2, 9, 2);

	outputLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	outputLayout->setLabelAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);

	// Title
	auto output_title_layout = new QHBoxLayout;

	auto iconLabel = new QLabel;
	auto output_type = settings.getString("type");
	if ((output_type == "record")) {
		iconLabel->setPixmap(QIcon(":/fiji/media/record.svg").pixmap(36, 36));
	} else if ((output_type == "backtrack")) {
		iconLabel->setPixmap(QIcon(":/fiji/media/backtrack_off.svg").pixmap(36, 36));
	} else if ((output_type == "virtual_cam")) {
		iconLabel->setPixmap(QIcon(":/fiji/media/virtual_cam_off.svg").pixmap(36, 36));
	} else if ((output_type == "ffmpeg")) {
		iconLabel->setPixmap(QIcon(":/fiji/media/ffmpeg_off.svg").pixmap(36, 36));
	} else {
		auto platformIcon = fiji::view::platformIcon(settings.getString("stream_server"));
		iconLabel->setPixmap(platformIcon.pixmap(36, 36));
	}
	output_title_layout->addWidget(iconLabel, 0);

	const bool expanded = settings.getBool("expanded");

	auto streaming_title = new QToolButton;
	streaming_title->setText(settings.getString("name"));
	streaming_title->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	streaming_title->setArrowType(expanded ? Qt::ArrowType::DownArrow : Qt::ArrowType::RightArrow);
	streaming_title->setCheckable(true);
	streaming_title->setChecked(expanded);
	streaming_title->setStyleSheet(QString::fromUtf8("font-weight: bold;"));

	connect(streaming_title, &QToolButton::toggled,
		[this, streaming_title, settings, outputLayout, outputs, isNew](bool checked) {
			settings.setBool("expanded", checked);
			streaming_title->setArrowType(checked ? Qt::ArrowType::DownArrow : Qt::ArrowType::RightArrow);
			if (outputLayout->rowCount() == 1 && checked) {
				LoadOutputLayout(settings, outputLayout, outputs, streaming_title, isNew);
				return;
			}
			for (auto i = 1; i < outputLayout->rowCount(); ++i) {
				outputLayout->setRowVisible(i, checked);
			}
		});

	output_title_layout->addWidget(streaming_title, 1, Qt::AlignLeft);

	auto moveUpButton = new QToolButton();
	moveUpButton->setIcon(QIcon(":/res/images/up.svg"));
	moveUpButton->setText(fiji::view::moduleText("MoveUp"));
	moveUpButton->setProperty("themeID", QVariant(QString::fromUtf8("upArrowIconSmall")));
	moveUpButton->setProperty("class", "icon-up");
	connect(moveUpButton, &QPushButton::clicked, [this, outputsLayout, outputGroup, outputs, settings] {
		for (int i = 0; i < outputsLayout->rowCount(); i++) {
			auto item = outputsLayout->itemAt(i, QFormLayout::FieldRole);
			if (item && item->widget() == outputGroup) {
				if (i > 2) {
					auto row = outputsLayout->takeRow(i);
					delete row.labelItem;
					delete row.fieldItem;
					outputsLayout->insertRow(i - 1, outputGroup);
				}
				break;
			}
		}
		auto count = outputs.count();
		for (int i = 0; i < int(count); i++) {
			auto item = outputs.item(i);
			if (item == settings) {
				if (i > 0) {
					outputs.erase(i);
					outputs.insert(i - 1, settings);
				}
				break;
			}
		}
	});
	auto moveDownButton = new QToolButton();
	moveDownButton->setIcon(QIcon(":/res/images/down.svg"));
	moveDownButton->setText(fiji::view::moduleText("MoveDown"));
	moveDownButton->setProperty("themeID", QVariant(QString::fromUtf8("downArrowIconSmall")));
	moveDownButton->setProperty("class", "icon-down");

	connect(moveDownButton, &QToolButton::clicked, [this, outputsLayout, outputGroup, outputs, settings] {
		for (int i = 2; i < outputsLayout->rowCount() - 1; i++) {
			auto item = outputsLayout->itemAt(i, QFormLayout::FieldRole);
			if (item && item->widget() == outputGroup) {
				auto row = outputsLayout->takeRow(i);
				delete row.labelItem;
				delete row.fieldItem;
				outputsLayout->insertRow(i + 1, outputGroup);
				break;
			}
		}
		auto count = outputs.count();
		for (int i = 0; i < int(count) - 1; i++) {
			auto item = outputs.item(i);
			if (item == settings) {
				outputs.erase(i);
				outputs.insert(i + 1, settings);
				break;
			}
		}
	});

	// Remove button
	auto removeButton =
		new QPushButton(QIcon(":/res/images/minus.svg"), fiji::view::obsText("Remove"));
	removeButton->setProperty("themeID", QVariant(QString::fromUtf8("removeIconSmall")));
	removeButton->setProperty("class", "icon-minus");
	connect(removeButton, &QPushButton::clicked, [this, outputsLayout, outputGroup, settings, outputs, streaming_title] {
		QMessageBox mb(QMessageBox::Question, fiji::view::obsText("ConfirmRemove.Title"),
			       fiji::view::obsText("ConfirmRemove.Text").arg(streaming_title->text()),
			       QMessageBox::StandardButtons(QMessageBox::Yes | QMessageBox::No));
		mb.setDefaultButton(QMessageBox::NoButton);
		if (mb.exec() != QMessageBox::Yes) {
			return;
		}

		for (auto it = hotkeys.begin(); it != hotkeys.end();) {
			auto parent = (*it)->parentWidget();
			if (parent == outputGroup || parent->parentWidget() == outputGroup) {
				it = hotkeys.erase(it);
			} else {
				++it;
			}
		}
		outputsLayout->removeWidget(outputGroup);
		RemoveWidget(outputGroup);
		auto count = outputs.count();
		for (int i = 0; i < int(count); i++) {
			auto item = outputs.item(i);
			if (item == settings) {
				outputs.erase(i);
				break;
			}
		}
	});

	// Edit button
	auto editButton = new QPushButton(fiji::view::moduleText("EditServerSettings"));
	editButton->setProperty("themeID", "configIconSmall");
	editButton->setProperty("class", "icon-gear");

	connect(editButton, &QPushButton::clicked, [this, settings, outputs] {
		QStringList otherNames;
		outputs.forEach([param = (void *)(&otherNames)](fiji::model::Data data2) {
				((QStringList *)param)->append(data2.getString("name"));
			});
		otherNames.removeDuplicates();
		otherNames.removeOne(settings.getString("name"));

		auto output_type = settings.getString("type");
		if ((output_type == "record") || (output_type == "backtrack")) {
			auto outputDialog = new RecordOutputDialog(this, settings.getString("name"),
								   settings.getString("path"),
								   settings.getString("filename"),
								   settings.getString("format"),
								   settings.getInt("max_size_mb"),
								   settings.getInt("max_time_sec"), otherNames,
								   (output_type == "backtrack"));

			outputDialog->setWindowModality(Qt::WindowModal);
			outputDialog->setModal(true);

			if (outputDialog->exec() == QDialog::Accepted) { // edit an output
				if (!settings) {
					return;
				}

				settings.setBool("enabled", true);
				// Set the info from the output dialog
				settings.setString("name", outputDialog->outputName.toUtf8().constData());
				settings.setString("path", outputDialog->recordPath.toUtf8().constData());
				settings.setString("filename", outputDialog->filenameFormat.toUtf8().constData());
				settings.setString("format", outputDialog->fileFormat.toUtf8().constData());
				settings.setInt("max_size_mb", outputDialog->maxSize);
				settings.setInt("max_time_sec", outputDialog->maxTime);

				// Reload
				LoadSettings(main_settings);
			}

			delete outputDialog;

		} else if ((output_type == "virtual_cam")) {
			std::string name = fiji::view::moduleText("VirtualCamera").toStdString();
			while (true) {
				if (!NameDialog::AskForName(this, fiji::view::moduleText("OutputName"), name)) {
					break;
				}

				if (otherNames.contains(QString::fromUtf8(name))) {
					continue;
				}

				settings.setString("name", name.c_str());
				LoadSettings(main_settings);
				break;
			}
		} else if ((output_type == "ffmpeg")) {
			auto outputDialog = new FfmpegOutputDialog(this, settings_, otherNames, settings);

			outputDialog->setWindowModality(Qt::WindowModal);
			outputDialog->setModal(true);

			if (outputDialog->exec() == QDialog::Accepted) { // edit an output
				if (!settings) {
					return;
				}

				settings.setBool("enabled", true);

				outputDialog->SaveSettings(settings);

				// Reload
				LoadSettings(main_settings);
			}

			delete outputDialog;

		} else {
			auto outputDialog =
				new StreamOutputDialog(this, settings.getString("name"),
						       settings.getString("stream_server"),
						       settings.getString("stream_key"), otherNames, settings_.streamServices(), settings_.twitchIngests());

			outputDialog->setWindowModality(Qt::WindowModal);
			outputDialog->setModal(true);

			if (outputDialog->exec() == QDialog::Accepted) { // edit an output
				if (!settings) {
					return;
				}

				settings.setBool("enabled", true);
				// Set the info from the output dialog
				settings.setString("name", outputDialog->outputName.toUtf8().constData());
				settings.setString("stream_server", outputDialog->outputServer.toUtf8().constData());
				settings.setString("stream_key", outputDialog->outputKey.toUtf8().constData());

				// Reload
				LoadSettings(main_settings);
			}

			delete outputDialog;
		}
	});

	// Buttons to layout
	output_title_layout->addWidget(editButton, 0, Qt::AlignRight);
	output_title_layout->addWidget(removeButton, 0, Qt::AlignRight);
	output_title_layout->addWidget(moveUpButton, 0, Qt::AlignRight);
	output_title_layout->addWidget(moveDownButton, 0, Qt::AlignRight);

	outputLayout->addRow(output_title_layout);

	if (expanded) {
		LoadOutputLayout(settings, outputLayout, outputs, streaming_title, isNew);
	}

	outputGroup->setLayout(outputLayout);

	outputsLayout->addRow(outputGroup);
}

void OBSBasicSettings::LoadOutputLayout(fiji::model::Data settings, QFormLayout *outputLayout, fiji::model::DataArray outputs,
					QToolButton *streaming_title, bool isNew)
{
	auto canvasCombo = new QComboBox;
	for (const auto &canvas : settings_.canvases()) {
		canvasCombo->addItem(canvas.name);
	}
	canvasCombo->setCurrentText(settings.getString("canvas"));

	auto canvasLayout = new QVBoxLayout;
	canvasLayout->setContentsMargins(0, 0, 0, 0);
	auto canvasSubLayout = new QHBoxLayout;
	canvasSubLayout->setContentsMargins(0, 0, 0, 0);
	canvasSubLayout->addWidget(canvasCombo);
	QToolButton *add = nullptr;
	auto streamServer = settings.getString("stream_server");
	auto format = settings.getString("format");
	auto output_type = settings.getString("type");
	if ((((output_type == "record")) &&
	     (((format == "hybrid_mp4")) || ((format == "hybrid_mov")) || ((format == "flv")))) ||
	    ((output_type.isEmpty() || (output_type == "stream")) &&
	     (streamServer.startsWith("srt://", Qt::CaseInsensitive) || streamServer.startsWith("rist://", Qt::CaseInsensitive) ||
	      streamServer.contains("whip", Qt::CaseInsensitive)))) {
		add = new QToolButton;
		add->setProperty("themeID", "addIconSmall");
		add->setProperty("class", "icon-plus");
		add->setToolTip(fiji::view::obsText("Add"));
		canvasSubLayout->addWidget(add);
	}
	canvasLayout->addLayout(canvasSubLayout);
	outputLayout->addRow(fiji::view::moduleText("Canvas"), canvasLayout);
	//QList<QWidget *> canvasWidgets;

	//outputLayout->insertRow

	QWidget *hotkeyGroup = nullptr;

	if (!isNew) {
		hotkeyGroup = new QWidget;
		outputLayout->addRow(fiji::view::moduleText("Hotkeys"), hotkeyGroup);
		auto hotkeyLayout = new QFormLayout;
		hotkeyLayout->setContentsMargins(0, 0, 0, 0);
		hotkeyGroup->setLayout(hotkeyLayout);
		std::string startName = "FijiSuiteStartOutput";
		startName += settings.getString("name").toStdString();
		OBSHotkeyWidget *startHotkeyWidget = nullptr;
		auto hotkey = GetHotkeyByName(startName.c_str());
		if (hotkey != size_t(-1)) {
			auto id = hotkey;
			std::vector<fiji::model::KeyCombo> combos = GetCombosForHotkey(id);
			auto hn = startName;
			startHotkeyWidget = new OBSHotkeyWidget(this, id, hn, combos);
			auto label = new OBSHotkeyLabel;
			label->setText(fiji::view::moduleText("StartHotkey"));
			startHotkeyWidget->label = label;
			hotkeyLayout->addRow(label, startHotkeyWidget);
			hotkeys.push_back(startHotkeyWidget);
		}

		std::string stopName = "FijiSuiteStopOutput";
		stopName += settings.getString("name").toStdString();
		hotkey = GetHotkeyByName(stopName.c_str());
		if (hotkey != size_t(-1)) {
			auto id = hotkey;
			std::vector<fiji::model::KeyCombo> combos = GetCombosForHotkey(id);
			auto hn = stopName;
			auto stopHotkeyWidget = new OBSHotkeyWidget(this, id, hn, combos);
			auto label = new OBSHotkeyLabel;
			label->setText(fiji::view::moduleText("StopHotkey"));
			stopHotkeyWidget->label = label;
			hotkeyLayout->addRow(label, stopHotkeyWidget);
			hotkeys.push_back(stopHotkeyWidget);
			if (startHotkeyWidget) {
				stopHotkeyWidget->label->pairPartner = startHotkeyWidget->label;
				startHotkeyWidget->label->pairPartner = stopHotkeyWidget->label;
			}
		}

		std::string pauseName = "FijiSuitePause";
		pauseName += settings.getString("name").toStdString();
		OBSHotkeyWidget *pauseHotkeyWidget = nullptr;
		hotkey = GetHotkeyByName(pauseName.c_str());
		if (hotkey != size_t(-1)) {
			auto id = hotkey;
			std::vector<fiji::model::KeyCombo> combos = GetCombosForHotkey(id);
			auto hn = pauseName;
			pauseHotkeyWidget = new OBSHotkeyWidget(this, id, hn, combos);
			auto label = new OBSHotkeyLabel;
			label->setText(fiji::view::obsText("Basic.Main.PauseRecording"));
			pauseHotkeyWidget->label = label;
			hotkeyLayout->addRow(label, pauseHotkeyWidget);
			hotkeys.push_back(pauseHotkeyWidget);
		}

		std::string unpauseName = "FijiSuiteUnpause";
		unpauseName += settings.getString("name").toStdString();
		hotkey = GetHotkeyByName(unpauseName.c_str());
		if (hotkey != size_t(-1)) {
			auto id = hotkey;
			std::vector<fiji::model::KeyCombo> combos = GetCombosForHotkey(id);
			auto hn = unpauseName;
			auto unpauseHotkeyWidget = new OBSHotkeyWidget(this, id, hn, combos);
			auto label = new OBSHotkeyLabel;
			label->setText(fiji::view::obsText("Basic.Main.UnpauseRecording"));
			unpauseHotkeyWidget->label = label;
			hotkeyLayout->addRow(label, unpauseHotkeyWidget);
			hotkeys.push_back(unpauseHotkeyWidget);
			if (pauseHotkeyWidget) {
				unpauseHotkeyWidget->label->pairPartner = pauseHotkeyWidget->label;
				pauseHotkeyWidget->label->pairPartner = unpauseHotkeyWidget->label;
			}
		}

		std::string ebName = "FijiSuiteSaveBacktrack";
		ebName += settings.getString("name").toStdString();
		hotkey = GetHotkeyByName(ebName.c_str());
		if (hotkey != size_t(-1)) {
			auto id = hotkey;
			std::vector<fiji::model::KeyCombo> combos = GetCombosForHotkey(id);
			auto hn = ebName;
			auto extraHotkeyWidget = new OBSHotkeyWidget(this, id, hn, combos);
			auto label = new OBSHotkeyLabel;
			label->setText(fiji::view::moduleText("SaveBacktrack"));
			extraHotkeyWidget->label = label;
			hotkeyLayout->addRow(label, extraHotkeyWidget);
			hotkeys.push_back(extraHotkeyWidget);
		}

		std::string splitName = "FijiSuiteSplit";
		splitName += settings.getString("name").toStdString();
		hotkey = GetHotkeyByName(splitName.c_str());
		if (hotkey != size_t(-1)) {
			auto id = hotkey;
			std::vector<fiji::model::KeyCombo> combos = GetCombosForHotkey(id);
			auto hn = splitName;
			auto splitHotkeyWidget = new OBSHotkeyWidget(this, id, hn, combos);
			auto label = new OBSHotkeyLabel;
			label->setText(fiji::view::obsText("Basic.Main.SplitFile"));
			splitHotkeyWidget->label = label;
			hotkeyLayout->addRow(label, splitHotkeyWidget);
			hotkeys.push_back(splitHotkeyWidget);
		}

		std::string chapterName = "FijiSuiteChapter";
		chapterName += settings.getString("name").toStdString();
		hotkey = GetHotkeyByName(chapterName.c_str());
		if (hotkey != size_t(-1)) {
			auto id = hotkey;
			std::vector<fiji::model::KeyCombo> combos = GetCombosForHotkey(id);
			auto hn = chapterName;
			auto chapterHotkeyWidget = new OBSHotkeyWidget(this, id, hn, combos);
			auto label = new OBSHotkeyLabel;
			label->setText(fiji::view::obsText("Basic.Main.AddChapterMarker"));
			chapterHotkeyWidget->label = label;
			hotkeyLayout->addRow(label, chapterHotkeyWidget);
			hotkeys.push_back(chapterHotkeyWidget);
		}
	}

	if ((output_type == "virtual_cam") || (output_type == "ffmpeg")) {
		connect(canvasCombo, &QComboBox::currentTextChanged, [canvasCombo, settings] {
			settings.setString("canvas", canvasCombo->currentText().toUtf8().constData());
		});
		return;
	}

	auto advancedGroup = new QGroupBox(fiji::view::moduleText("AdvancedGroupHeader"));
	advancedGroup->setContentsMargins(0, 4, 0, 0);

	advancedGroup->setProperty("customTitle", QVariant(true));
	advancedGroup->setStyleSheet(
		"QGroupBox[customTitle=\"true\"]::title { subcontrol-origin: margin; subcontrol-position: top right; padding: 12px 18px 0 0; }"
		"QGroupBox[customTitle=\"true\"] { padding-top: 4px; padding-bottom: 0;}");

	auto advancedGroupLayout = new QVBoxLayout;
	advancedGroup->setLayout(advancedGroupLayout);

	// The encoder tabs take their look from the OBS theme (chips in Fiji Sun and Moon).
	auto advancedTabWidget = new QTabWidget;
	advancedTabWidget->setContentsMargins(0, 0, 0, 0);
	advancedTabWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	//	advancedTabWidget->setStyleSheet("QTabWidget::tab-bar { border: 1px solid gray; }"
	//									 "QTabBar::tab { background: gray; color: white; padding: 10px; }"
	//									 "QTabBar::tab:selected { background: lightgray; }"
	//									 "QTabWidget::pane { border: none; background: pink; }");

	//	auto pageStyle = QString("QWidget[page=\"true\"] { border: 1px solid %1; padding-top: 0; margin-top: 0; }")
	//					.arg(QPalette().color(QPalette::ColorRole::Mid).name(QColor::HexRgb));
	//
	if (add) {
		connect(add, &QToolButton::clicked, [this, advancedTabWidget, settings, outputs, canvasLayout, canvasCombo] {
			auto index = advancedTabWidget->count() - 1;
			if (index >= fiji::model::MaxOutputVideoEncoders) {
				return;
			}
			auto canvasSubLayout = new QHBoxLayout;
			canvasSubLayout->setContentsMargins(0, 0, 0, 0);
			auto cc = new QComboBox;
			auto video_encoders = settings.getArray("video_encoders");
			if (!video_encoders) {
				video_encoders = fiji::model::DataArray();
				settings.setArray("video_encoders", video_encoders);
			}
			auto venc_settings = video_encoders.item(index);
			if (!venc_settings) {
				venc_settings = fiji::model::Data();
				video_encoders.insert(index, venc_settings);
			}
			AddVideoEncoderPage(advancedTabWidget, venc_settings, outputs, cc, index);

			for (int i = 0; i < canvasCombo->count(); i++) {
				cc->addItem(canvasCombo->itemText(i));
			}
			canvasSubLayout->addWidget(cc);
			auto remove = new QToolButton;
			remove->setProperty("themeID", "removeIconSmall");
			remove->setProperty("class", "icon-minus");
			remove->setToolTip(fiji::view::obsText("Remove"));
			canvasSubLayout->addWidget(remove);
			canvasLayout->addLayout(canvasSubLayout);
			connect(remove, &QToolButton::clicked, [this, advancedTabWidget, settings, canvasLayout, canvasSubLayout] {
				auto video_encoders = settings.getArray("video_encoders");
				auto c = canvasLayout->count();
				for (int i = c - 1; i >= 0; i--) {
					auto item = canvasLayout->itemAt(i);
					if (item->layout() == canvasSubLayout) {
						canvasLayout->removeItem(item);
						RemoveLayoutItem(item);
						video_encoders.erase(i);
						advancedTabWidget->removeTab(i);
					}
				}
			});
		});
	}

	auto video_encoders = settings.getArray("video_encoders");
	if (!video_encoders) {
		video_encoders = fiji::model::DataArray();
		auto venc_settings = fiji::model::Data();
		venc_settings.apply(settings);
		video_encoders.append(venc_settings);
		settings.setArray("video_encoders", video_encoders);
	}
	auto count = video_encoders.count();
	for (int i = 0; i < int(count); i++) {
		auto venc_settings = video_encoders.item(i);
		if (i == 0) {
			AddVideoEncoderPage(advancedTabWidget, venc_settings, outputs, canvasCombo, (int)i);
		} else {
			auto canvasSubLayout = new QHBoxLayout;
			canvasSubLayout->setContentsMargins(0, 0, 0, 0);
			auto cc = new QComboBox;
			for (int j = 0; j < canvasCombo->count(); j++) {
				cc->addItem(canvasCombo->itemText(j));
			}
			auto cn = venc_settings.getString("canvas");
			cc->setCurrentText(cn);
			AddVideoEncoderPage(advancedTabWidget, venc_settings, outputs, cc, (int)i);
			canvasSubLayout->addWidget(cc);
			auto remove = new QToolButton;
			remove->setProperty("themeID", "removeIconSmall");
			remove->setProperty("class", "icon-minus");
			remove->setToolTip(fiji::view::obsText("Remove"));
			canvasSubLayout->addWidget(remove);
			canvasLayout->addLayout(canvasSubLayout);
			connect(remove, &QToolButton::clicked,
				[this, advancedTabWidget, settings, canvasLayout, canvasSubLayout, i] {
					auto video_encoders = settings.getArray("video_encoders");
					auto c = canvasLayout->count();
					for (int j = c - 1; j >= 0; j--) {
						auto item = canvasLayout->itemAt(j);
						if (item->layout() == canvasSubLayout) {
							canvasLayout->removeItem(item);
							RemoveLayoutItem(item);
							video_encoders.erase(j);
							advancedTabWidget->removeTab(j);
						}
					}
				});
		}
	}
	connect(canvasCombo, &QComboBox::currentTextChanged, [canvasCombo, settings] {
		settings.setString("canvas", canvasCombo->currentText().toUtf8().constData());
	});


	QFrame *customDelayGroup = nullptr;
	QCheckBox *customDelayCheckBox = nullptr;
	bool customDelay = false;
	if (output_type.isEmpty() || (output_type == "stream")) {

		customDelay = settings.getBool("custom_delay");

		customDelayGroup = new QFrame;
		customDelayGroup->setContentsMargins(0, 4, 0, 0);
		customDelayGroup->setVisible(customDelay);

		customDelayCheckBox = new QCheckBox(fiji::view::moduleText("CustomDelay"));
		customDelayCheckBox->setCheckable(true);
		customDelayCheckBox->setChecked(customDelay);
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
		connect(customDelayCheckBox, &QCheckBox::checkStateChanged, [customDelayCheckBox, customDelayGroup, settings] {
#else
		connect(customDelayCheckBox, &QCheckBox::stateChanged, [customDelayCheckBox, customDelayGroup, settings] {
#endif
			const bool is_custom_delay = customDelayCheckBox->isChecked();
			customDelayGroup->setVisible(is_custom_delay);
			settings.setBool("custom_delay", is_custom_delay);
		});

		auto customDelayLayout = new QFormLayout;
		customDelayGroup->setLayout(customDelayLayout);

		auto streamDelaySec = new FocusScrollSpinBox;
		streamDelaySec->setObjectName("streamDelaySec");
		streamDelaySec->setSuffix(QString::fromUtf8(" s"));
		streamDelaySec->setMinimum(0);
		streamDelaySec->setMaximum(1800);

		streamDelaySec->setValue((int)settings.getInt("delay_sec"));
		connect(streamDelaySec, &QSpinBox::valueChanged,
			[streamDelaySec, settings] { settings.setInt("delay_sec", streamDelaySec->value()); });

		customDelayLayout->addRow(
			fiji::view::obsText("Basic.Settings.Advanced.StreamDelay.Duration"),
			streamDelaySec);

		auto streamDelayPreserve = new QCheckBox(
			fiji::view::obsText("Basic.Settings.Advanced.StreamDelay.Preserve"));
		streamDelayPreserve->setChecked(settings.getBool("delay_preserve"));
		connect(streamDelayPreserve, &QCheckBox::toggled, [streamDelayPreserve, settings] {
			settings.setBool("delay_preserve", streamDelayPreserve->isChecked());
		});

		customDelayLayout->addRow(QString::fromUtf8(""), streamDelayPreserve);

		outputLayout->addWidget(customDelayCheckBox);
		outputLayout->addRow(customDelayGroup);
	}

	auto audioPage = new QWidget;
	audioPage->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	//	audioPage->setStyleSheet(pageStyle);
	//	audioPage->setProperty("page", true);
	auto audioPageLayout = new QFormLayout;
	audioPage->setLayout(audioPageLayout);

	auto audioEncoder = new QComboBox;
	audioPageLayout->addRow(fiji::view::moduleText("AudioEncoder"), audioEncoder);
	if ((output_type.isEmpty() || (output_type == "stream")) &&
	    !streamServer.startsWith("srt://", Qt::CaseInsensitive) && !streamServer.startsWith("rist://", Qt::CaseInsensitive)) {
		QComboBox *vodTrack = nullptr;
		if (settings_.customServerVodTrack() ||
		    fiji::model::isTwitchServer(streamServer)) {
			settings.setDefaultInt("vod_track", -1);
			vodTrack = new QComboBox;
			vodTrack->addItem(fiji::view::obsText("None"));
		}

		auto audioTrack = new QComboBox;
		for (int i = 0; i < fiji::model::MaxAudioMixes; i++) {
			auto trackConfigName = QString::fromUtf8("Track") + QString::number(i + 1) + QString::fromUtf8("Name");
			auto trackName = settings_.audioTrackName(int(i) + 1);
			if (trackName.isEmpty()) {
				auto trackTranslationName =
					QString::fromUtf8("Basic.Settings.Output.Adv.Audio.Track") + QString::number(i + 1);
				trackName = fiji::view::obsText(trackTranslationName.toUtf8().constData());
			}
			if (trackName.isEmpty()) {
				trackName = QString::number(i + 1);
			}
			audioTrack->addItem(trackName);
			if (vodTrack) {
				vodTrack->addItem(trackName);
			}
		}
		audioTrack->setCurrentIndex((int)settings.getInt("audio_track"));
		connect(audioTrack, &QComboBox::currentIndexChanged, [audioTrack, settings] {
			if (audioTrack->currentIndex() >= 0) {
				settings.setInt("audio_track", audioTrack->currentIndex());
			}
		});
		audioPageLayout->addRow(fiji::view::moduleText("AudioTrack"), audioTrack);
		if (vodTrack) {
			vodTrack->setCurrentIndex((int)settings.getInt("vod_track") + 1);
			connect(vodTrack, &QComboBox::currentIndexChanged, [vodTrack, settings] {
				if (vodTrack->currentIndex() >= 0) {
					settings.setInt("vod_track", vodTrack->currentIndex() - 1);
				}
			});
			audioPageLayout->addRow(fiji::view::moduleText("VodTrack"), vodTrack);
		} else {
			settings.setInt("vod_track", -1);
		}
	} else {
		auto at = settings.getInt("audio_tracks");
		std::vector<QCheckBox *> audioTracks;
		auto al = new QHBoxLayout;
		for (size_t i = 0; i < fiji::model::MaxAudioMixes; i++) {
			auto trackConfigName = QString::fromUtf8("Track") + QString::number(i + 1) + QString::fromUtf8("Name");
			auto trackName = settings_.audioTrackName(int(i) + 1);
			if (trackName.isEmpty()) {
				auto trackTranslationName =
					QString::fromUtf8("Basic.Settings.Output.Adv.Audio.Track") + QString::number(i + 1);
				trackName = fiji::view::obsText(trackTranslationName.toUtf8().constData());
			}
			if (trackName.isEmpty()) {
				trackName = QString::number(i + 1);
			}
			auto check = new QCheckBox(trackName);
			check->setChecked((at & (1ll << i)) != 0);
			audioTracks.push_back(check);
			al->addWidget(check);
		}
		for (size_t i = 0; i < fiji::model::MaxAudioMixes; i++) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
			connect(audioTracks[i], &QCheckBox::checkStateChanged, [this, settings, audioTracks] {
#else
			connect(audioTracks[i], &QCheckBox::stateChanged, [this, settings, audioTracks] {
#endif
				long long tracks = 0;
				for (size_t i = 0; i < fiji::model::MaxAudioMixes; i++) {
					if (audioTracks[i]->isChecked())
						tracks += (1ll << i);
				}
				if (!tracks)
					tracks = 1;
				settings.setInt("audio_tracks", tracks);
			});
		}
		audioPageLayout->addRow(fiji::view::moduleText("AudioTracks"), al);
	}

	auto audioEncoderGroup = new QWidget();
	audioEncoderGroup->setProperty("altColor", QVariant(true));
	auto audioEncoderGroupLayout = new QFormLayout();
	audioEncoderGroup->setLayout(audioEncoderGroupLayout);
	audioPageLayout->addRow(audioEncoderGroup);

	int audio_encoder_index = 0;
	const QString current_type = settings.getString("audio_encoder");
	const bool streamOutput = output_type.isEmpty() || output_type == "stream";
	for (const auto &type : settings_.encoderTypes(false)) {
		if (streamOutput && !fiji::model::audioEncoderFitsStream(type)) {
			continue;
		}
		audioEncoder->addItem(type.name, QVariant(type.id));
		if (type.id == current_type) {
			audio_encoder_index = audioEncoder->count() - 1;
		}
	}

	connect(audioEncoder, &QComboBox::currentIndexChanged,
		[this, advancedGroup, advancedGroupLayout, audioPageLayout, audioEncoder, audioEncoderGroup,
		 audioEncoderGroupLayout, settings, audioPage] {
			const QString encoder = audioEncoder->currentData().toString();
			const bool encoder_changed = !encoder.isEmpty() && settings.getString("audio_encoder") != encoder;
			if (encoder_changed) {
				settings.setString("audio_encoder", encoder);
			}
			for (int i = audioEncoderGroupLayout->rowCount() - 1; i >= 0; i--) {
				audioEncoderGroupLayout->removeRow(i);
			}
			auto aes = encoder_changed ? fiji::model::Data::null() : settings.getObj("audio_encoder_settings");
			if (!aes) {
				aes = settings_.encoderDefaults(encoder);
				settings.setObj("audio_encoder_settings", aes);
			}
			AddEncoderForm(audio_encoder_forms, advancedGroup, encoder, aes, audioEncoderGroupLayout);
		});

	if (audio_encoder_index == audioEncoder->currentIndex()) {
		audioEncoder->setCurrentIndex(-1);
	}
	audioEncoder->setCurrentIndex(audio_encoder_index);

	const bool advanced = settings.getBool("advanced");

	auto advancedButton = new QCheckBox(fiji::view::moduleText("CustomEncoderSettings"));
	advancedButton->setCheckable(true);
	advancedButton->setChecked(advanced);
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
	connect(advancedButton, &QCheckBox::checkStateChanged, [advancedButton, advancedGroup, settings] {
#else
	connect(advancedButton, &QCheckBox::stateChanged, [advancedButton, advancedGroup, settings] {
#endif
		const bool is_advanced = advancedButton->isChecked();
		advancedGroup->setVisible(is_advanced);
		settings.setBool("advanced", is_advanced);
	});

	connect(streaming_title, &QToolButton::toggled, [this, advancedGroup, settings, customDelayGroup](bool checked) {
		advancedGroup->setVisible(checked && settings.getBool("advanced"));
		if (customDelayGroup) {
			customDelayGroup->setVisible(checked && settings.getBool("custom_delay"));
		}
	});

	if (!advanced) {
		advancedGroup->setVisible(false);
	}
	if (!customDelay && customDelayGroup) {
		customDelayGroup->setVisible(false);
	}

	advancedTabWidget->addTab(audioPage, fiji::view::moduleText("AudioEncoderSettings"));
	advancedGroupLayout->addWidget(advancedTabWidget, 1);

	outputLayout->addWidget(advancedButton);

	outputLayout->addRow(advancedGroup);

	if (isNew) {
		canvasCombo->show();
		canvasCombo->setFocus();
		//canvasCombo->setFocus(Qt::OtherFocusReason);
	}
}

bool OBSBasicSettings::UpdateVideoEncoderIndexCombo(QComboBox *videoEncoderIndex, fiji::model::Data settings, fiji::model::DataArray outputs)
{
	if (!videoEncoderIndex || !settings || !outputs) {
		return false;
	}

	const int savedVideoEncoderIndex = (int)settings.getInt("video_encoder_index");
	QSignalBlocker signalBlocker(videoEncoderIndex);

	videoEncoderIndex->clear();

	auto output_video_encoder = settings.getString("output_video_encoder");
	if (!output_video_encoder.isEmpty() && (output_video_encoder != "MainEncoder")) {
		auto count = outputs.count();
		for (int i = 0; i < int(count); i++) {
			auto output = outputs.item(i);
			if (output == settings) {
				continue;
			}
			auto name = output.getString("name");
			if (!name.isEmpty() && name == output_video_encoder) {
				auto video_encoders = output.getArray("video_encoders");
				auto encoder_count = video_encoders.count();
				if (encoder_count > 1) {
					for (int j = 0; j < int(encoder_count); j++) {
						auto encoder_settings = video_encoders.item(j);
						auto canvas_name = encoder_settings.getString("canvas");
						if (canvas_name.isEmpty()) {
							canvas_name = fiji::view::moduleText("MainCanvas");
						}
						auto description = QString::number(j + 1) + " " + canvas_name;

						videoEncoderIndex->addItem(description);
					}
					videoEncoderIndex->setCurrentIndex(savedVideoEncoderIndex);
					return true;
				}
			}
		}
		return false;
	}
	bool allEmpty = false;
	for (int i = 0; i < fiji::model::MaxOutputVideoEncoders; i++) {
		QString settingName = QString::fromUtf8("video_encoder_description") + QString::number(i);
		auto description = main_settings.getString(settingName.toUtf8().constData());
		if (description.isEmpty()) {
			if (i != 0 && !allEmpty) {
				break;
			}
			allEmpty = true;
		}
		videoEncoderIndex->addItem(QString::number(i + 1) + " " + description);
	}
	videoEncoderIndex->setCurrentIndex(savedVideoEncoderIndex);
	return true;
}

void OBSBasicSettings::AddVideoEncoderPage(QTabWidget *tabWidget, fiji::model::Data settings, fiji::model::DataArray outputs,
					   QComboBox *canvasCombo, int index)
{
	auto videoPage = new QWidget;
	videoPage->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	//	videoPage->setStyleSheet(pageStyle);
	//	videoPage->setProperty("page", true);
	auto videoPageLayout = new QFormLayout;
	videoPage->setLayout(videoPageLayout);

	auto outputVideoEncoder = new QComboBox;
	outputVideoEncoder->addItem(fiji::view::moduleText("None"), QVariant(QString::fromUtf8("")));
	videoPageLayout->addRow(fiji::view::moduleText("OutputVideoEncoder"), outputVideoEncoder);

	// VIDEO ENCODER
	auto videoEncoder = new QComboBox;
	videoEncoder->addItem(fiji::view::moduleText("DefaultEncoder"), QVariant(QString::fromUtf8("")));
	videoEncoder->setCurrentIndex(0);
	videoPageLayout->addRow(fiji::view::moduleText("VideoEncoder"), videoEncoder);

	QComboBox *videoEncoderIndex = nullptr;

	videoEncoderIndex = new QComboBox;
	UpdateVideoEncoderIndexCombo(videoEncoderIndex, settings, outputs);

	connect(videoEncoderIndex, &QComboBox::currentIndexChanged, [videoEncoderIndex, settings] {
		if (videoEncoderIndex->currentIndex() >= 0) {
			settings.setInt("video_encoder_index", videoEncoderIndex->currentIndex());
		}
	});
	videoPageLayout->addRow(fiji::view::moduleText("VideoEncoderIndex"), videoEncoderIndex);

	if (videoEncoderIndex->currentIndex() < 0 &&
	    !settings_.multitrackVideo()) {
		videoPageLayout->setRowVisible(videoEncoderIndex, false);
	}

	tabWidget->insertTab(index, videoPage, fiji::view::moduleText("VideoEncoderSettings"));

	auto canvasComboChanged = [this, canvasCombo, outputVideoEncoder, settings, outputs, tabWidget, index] {
		if (canvasCombo->currentText().isEmpty()) {
			tabWidget->setTabText(index, fiji::view::moduleText("VideoEncoderSettings"));
		} else {
			tabWidget->setTabText(index, canvasCombo->currentText() + " " +
							     fiji::view::moduleText("VideoEncoderSettings"));
		}
		settings.setString("canvas", canvasCombo->currentText().toUtf8().constData());
		const QString canvas_name = settings.getString("canvas");
		bool known = false;
		for (const auto &c : settings_.canvases()) {
			known = known || c.name == canvas_name;
		}
		outputVideoEncoder->clear();
		outputVideoEncoder->addItem(fiji::view::moduleText("None"), QVariant(QString::fromUtf8("")));
		// the main canvas (or one OBS does not have) can share OBS's own encoder
		if (canvas_name.isEmpty() || !known || canvas_name == settings_.mainCanvasName()) {
			outputVideoEncoder->addItem(fiji::view::moduleText("MainEncoder"),
						    QVariant(QString::fromUtf8("MainEncoder")));
		}
		auto count = outputs.count();
		for (int i = 0; i < int(count); i++) {
			auto output = outputs.item(i);
			const QString name = output.getString("name");
			if (!name.isEmpty() && settings.getString("name") != name && output.getString("type") != "virtual_cam" &&
			    output.getString("type") != "ffmpeg") {
				outputVideoEncoder->addItem(name, QVariant(name));
			}
		}
		auto ovei = outputVideoEncoder->findData(settings.getString("output_video_encoder"));
		if (ovei >= 0) {
			outputVideoEncoder->setCurrentIndex(ovei);
		}
	};

	connect(canvasCombo, &QComboBox::currentTextChanged, canvasComboChanged);
	canvasComboChanged();

	auto videoEncoderGroup = new QWidget();
	videoEncoderGroup->setProperty("altColor", QVariant(true));
	auto videoEncoderGroupLayout = new QFormLayout();
	videoEncoderGroup->setLayout(videoEncoderGroupLayout);
	videoPageLayout->addRow(videoEncoderGroup);

	const auto ovi = settings_.mainVideo();

	auto colorFormat = new QComboBox;
	colorFormat->addItem(fiji::view::moduleText("Original"), QVariant(fiji::model::VideoFormat::None));
	colorFormat->addItem(fiji::view::obsText("Basic.Settings.Advanced.Video.ColorFormat.NV12"),
			     QVariant(fiji::model::VideoFormat::NV12));
	colorFormat->addItem(fiji::view::obsText("Basic.Settings.Advanced.Video.ColorFormat.I420"),
			     QVariant(fiji::model::VideoFormat::I420));
	colorFormat->addItem(fiji::view::obsText("Basic.Settings.Advanced.Video.ColorFormat.I444"),
			     QVariant(fiji::model::VideoFormat::I444));
	colorFormat->addItem(fiji::view::obsText("Basic.Settings.Advanced.Video.ColorFormat.P010"),
			     QVariant(fiji::model::VideoFormat::P010));
	colorFormat->addItem(fiji::view::obsText("Basic.Settings.Advanced.Video.ColorFormat.I010"),
			     QVariant(fiji::model::VideoFormat::I010));
	colorFormat->addItem(fiji::view::obsText("Basic.Settings.Advanced.Video.ColorFormat.P216"),
			     QVariant(fiji::model::VideoFormat::P216));
	colorFormat->addItem(fiji::view::obsText("Basic.Settings.Advanced.Video.ColorFormat.P416"),
			     QVariant(fiji::model::VideoFormat::P416));
	colorFormat->addItem(fiji::view::obsText("Basic.Settings.Advanced.Video.ColorFormat.BGRA"),
			     QVariant(fiji::model::VideoFormat::BGRA));
	colorFormat->setCurrentIndex(colorFormat->findData(QVariant(settings.getInt("color_format"))));
	connect(colorFormat, &QComboBox::currentIndexChanged, [colorFormat, settings] {
		if (colorFormat->currentIndex() >= 0) {
			settings.setInt("color_format", colorFormat->currentData().toInt());
		}
	});
	videoEncoderGroupLayout->addRow(
		fiji::view::obsText("Basic.Settings.Advanced.Video.ColorFormat"), colorFormat);

	auto colorSpace = new QComboBox;
	colorSpace->addItem(fiji::view::moduleText("Original"), QVariant(fiji::model::ColorSpace::Default));
	colorSpace->addItem(fiji::view::obsText("Basic.Settings.Advanced.Video.ColorSpace.sRGB"),
			    QVariant(fiji::model::ColorSpace::SRGB));
	colorSpace->addItem(fiji::view::obsText("Basic.Settings.Advanced.Video.ColorSpace.601"),
			    QVariant(fiji::model::ColorSpace::Rec601));
	colorSpace->addItem(fiji::view::obsText("Basic.Settings.Advanced.Video.ColorSpace.709"),
			    QVariant(fiji::model::ColorSpace::Rec709));
	colorSpace->addItem(fiji::view::obsText("Basic.Settings.Advanced.Video.ColorSpace.2100PQ"),
			    QVariant(fiji::model::ColorSpace::Rec2100PQ));
	colorSpace->addItem(fiji::view::obsText("Basic.Settings.Advanced.Video.ColorSpace.2100HLG"),
			    QVariant(fiji::model::ColorSpace::Rec2100HLG));
	colorSpace->setCurrentIndex(colorSpace->findData(QVariant(settings.getInt("color_space"))));
	connect(colorSpace, &QComboBox::currentIndexChanged, [colorSpace, settings] {
		if (colorSpace->currentIndex() >= 0) {
			auto cs = colorSpace->currentData().toInt();
			settings.setInt("color_space", cs);
		}
	});
	videoEncoderGroupLayout->addRow(
		fiji::view::obsText("Basic.Settings.Advanced.Video.ColorSpace"), colorSpace);

	auto colorRange = new QComboBox;
	colorRange->addItem(fiji::view::moduleText("Original"), QVariant(fiji::model::ColorRange::Default));
	colorRange->addItem(fiji::view::obsText("Basic.Settings.Advanced.Video.ColorRange.Partial"),
			    QVariant(fiji::model::ColorRange::Partial));
	colorRange->addItem(fiji::view::obsText("Basic.Settings.Advanced.Video.ColorRange.Full"),
			    QVariant(fiji::model::ColorRange::Full));
	colorRange->setCurrentIndex(colorRange->findData(QVariant(settings.getInt("color_range"))));
	connect(colorRange, &QComboBox::currentIndexChanged, [colorRange, settings] {
		if (colorRange->currentIndex() >= 0) {
			settings.setInt("color_range", colorRange->currentData().toInt());
		}
	});
	videoEncoderGroupLayout->addRow(
		fiji::view::obsText("Basic.Settings.Advanced.Video.ColorRange"), colorRange);

	double fps = ovi.fps;
	auto fpsDivisor = new QComboBox;
	auto frd = settings.getInt("frame_rate_divisor");
	for (int i = 1; i <= 10; i++) {
		if (i == 1) {
			fpsDivisor->addItem(QString::number(fps, 'g', 3) + " " + fiji::view::moduleText("Original"), i);
			fpsDivisor->setCurrentIndex(0);
		} else {
			fpsDivisor->addItem(QString::number(fps / i, 'g', 3), i);
			if (frd == i) {
				fpsDivisor->setCurrentIndex(fpsDivisor->count() - 1);
			}
		}
	}
	connect(fpsDivisor, &QComboBox::currentIndexChanged,
		[fpsDivisor, settings] { settings.setInt("frame_rate_divisor", fpsDivisor->currentData().toInt()); });

	videoEncoderGroupLayout->addRow(fiji::view::obsText("Basic.Settings.Video.FPS"), fpsDivisor);
	//obs_encoder_get_frame_rate_divisor

	auto scale = new QGroupBox(fiji::view::obsText("Basic.Settings.Output.Adv.Rescale"));
	scale->setCheckable(true);
	scale->setChecked(settings.getBool("scale"));

	connect(scale, &QGroupBox::toggled, [scale, settings] { settings.setBool("scale", scale->isChecked()); });

	auto scaleLayout = new QFormLayout();
	scale->setLayout(scaleLayout);

	auto downscale = new QComboBox;

	auto downscale_type = settings.getInt("scale_type");
	if (downscale_type == fiji::model::ScaleType::Disable) {
		downscale_type = fiji::model::ScaleType::Bilinear;
		settings.setInt("scale_type", downscale_type);
	}
	downscale->addItem(fiji::view::obsText("Basic.Settings.Video.DownscaleFilter.Bilinear"),
			   fiji::model::ScaleType::Bilinear);
	if (downscale_type == fiji::model::ScaleType::Bilinear) {
		downscale->setCurrentIndex(0);
	}
	downscale->addItem(fiji::view::obsText("Basic.Settings.Video.DownscaleFilter.Area"),
			   fiji::model::ScaleType::Area);
	if (downscale_type == fiji::model::ScaleType::Area) {
		downscale->setCurrentIndex(1);
	}
	downscale->addItem(fiji::view::obsText("Basic.Settings.Video.DownscaleFilter.Bicubic"),
			   fiji::model::ScaleType::Bicubic);
	if (downscale_type == fiji::model::ScaleType::Bicubic) {
		downscale->setCurrentIndex(2);
	}
	downscale->addItem(fiji::view::obsText("Basic.Settings.Video.DownscaleFilter.Lanczos"),
			   fiji::model::ScaleType::Lanczos);
	if (downscale_type == fiji::model::ScaleType::Lanczos) {
		downscale->setCurrentIndex(3);
	}

	connect(downscale, &QComboBox::currentIndexChanged,
		[downscale, settings] { settings.setInt("scale_type", downscale->currentData().toInt()); });

	scaleLayout->addRow(fiji::view::obsText("Basic.Settings.Video.DownscaleFilter"), downscale);

	auto resolution = new QComboBox;
	resolution->setEditable(true);
	resolution->addItem("1280x720");
	resolution->addItem("1920x1080");
	resolution->addItem("2560x1440");
	resolution->addItem("720x1280");
	resolution->addItem("1080x1920");
	resolution->addItem("1440x2560");

	resolution->setCurrentText(QString::number(settings.getInt("width")) + "x" +
				   QString::number(settings.getInt("height")));
	if (resolution->currentText() == "0x0") {
		resolution->setCurrentText(QString::number(ovi.outputWidth) + "x" + QString::number(ovi.outputHeight));
	}

	connect(resolution, &QComboBox::currentTextChanged, [settings, resolution] {
		const auto res = resolution->currentText();
		uint32_t width, height;
		if (sscanf(res.toUtf8().constData(), "%dx%d", &width, &height) == 2 && width > 0 && height > 0) {
			settings.setInt("width", width);
			settings.setInt("height", height);
		}
	});

	scaleLayout->addRow(fiji::view::obsText("Basic.Settings.Video.ScaledResolution"), resolution);

	videoEncoderGroupLayout->addRow(scale);

	auto output_type = settings.getString("type");

	const bool is_stream = output_type.isEmpty() || output_type == "stream";

	const QString current_type = settings.getString("video_encoder");
	for (const auto &type : settings_.encoderTypes(true)) {
		if (is_stream && !fiji::model::videoEncoderFitsStream(type)) {
			continue;
		}
		videoEncoder->addItem(type.name, QVariant(type.id));
		if (type.id == current_type) {
			videoEncoder->setCurrentIndex(videoEncoder->count() - 1);
		}
	}
	if (videoEncoder->currentIndex() <= 0) {
		videoEncoderGroup->setVisible(false);
	}

	auto ouputVideoEncoderChanged = [this, settings, outputs, outputVideoEncoder, videoEncoder, videoEncoderIndex,
					 videoEncoderGroup, videoPageLayout] {
		settings.setString("output_video_encoder", outputVideoEncoder->currentData().toString().toUtf8().constData());
		auto ove = settings.getString("output_video_encoder");
		if (ove.isEmpty()) {
			videoPageLayout->setRowVisible(videoEncoder, true);
			QMetaObject::invokeMethod(videoEncoder, "currentIndexChanged", Q_ARG(int, videoEncoder->currentIndex()));
		} else if ((ove == "MainEncoder")) {
			videoEncoder->setCurrentIndex(0);
			videoPageLayout->setRowVisible(videoEncoder, false);
			if (!videoEncoderIndex) {
			} else if (settings_.multitrackVideo()) {
				UpdateVideoEncoderIndexCombo(videoEncoderIndex, settings, outputs);
				videoPageLayout->setRowVisible(videoEncoderIndex, true);
			} else {
				videoPageLayout->setRowVisible(videoEncoderIndex, false);
				if (videoEncoderIndex->currentIndex() != 0) {
					videoEncoderIndex->setCurrentIndex(0);
				}
			}
			videoEncoderGroup->setVisible(false);
		} else if (UpdateVideoEncoderIndexCombo(videoEncoderIndex, settings, outputs)) {
			videoPageLayout->setRowVisible(videoEncoderIndex, true);
			videoPageLayout->setRowVisible(videoEncoder, false);
			videoEncoderGroup->setVisible(false);
		} else {
			videoPageLayout->setRowVisible(videoEncoder, false);
			videoPageLayout->setRowVisible(videoEncoderIndex, false);
			videoEncoderGroup->setVisible(false);
		}
	};
	connect(outputVideoEncoder, &QComboBox::currentTextChanged, ouputVideoEncoderChanged);
	connect(videoEncoder, &QComboBox::currentIndexChanged,
		[this, videoPageLayout, videoEncoder, videoEncoderIndex, videoEncoderGroup, videoEncoderGroupLayout, settings,
		 outputs, videoPage] {
			const QString encoder = videoEncoder->currentData().toString();
			const bool encoder_changed = settings.getString("video_encoder") != encoder;
			if (encoder_changed) {
				settings.setString("video_encoder", encoder);
			}
			if (encoder.isEmpty()) {
				const QString canvas = settings.getString("canvas");
				const bool main = canvas.isEmpty() || canvas == settings_.mainCanvasName();
				if (!videoEncoderIndex) {
				} else if (main &&
					   settings_.multitrackVideo()) {
					videoPageLayout->setRowVisible(videoEncoderIndex, true);
				} else if (!main && UpdateVideoEncoderIndexCombo(videoEncoderIndex, settings, outputs)) {
					videoPageLayout->setRowVisible(videoEncoderIndex, true);
				} else {
					videoPageLayout->setRowVisible(videoEncoderIndex, false);
					if (videoEncoderIndex->currentIndex() != 0) {
						videoEncoderIndex->setCurrentIndex(0);
					}
				}
				videoEncoderGroup->setVisible(false);
			} else {
				if (videoEncoderIndex) {
					videoPageLayout->setRowVisible(videoEncoderIndex, false);
				}
				if (!videoEncoderGroup->isVisibleTo(videoPage)) {
					videoEncoderGroup->setVisible(true);
				}
				for (int i = videoEncoderGroupLayout->rowCount() - 1; i >= 5; i--) {
					videoEncoderGroupLayout->removeRow(i);
				}
				auto ves = encoder_changed ? fiji::model::Data::null() : settings.getObj("video_encoder_settings");
				if (!ves) {
					ves = settings_.encoderDefaults(encoder);
					settings.setObj("video_encoder_settings", ves);
				}
				AddEncoderForm(video_encoder_forms, videoPage, encoder, ves, videoEncoderGroupLayout);
			}
		});

	ouputVideoEncoderChanged();
}

void OBSBasicSettings::AddStream()
{
	QStringList otherNames;
	extra_outputs.forEach([param = (void *)(&otherNames)](fiji::model::Data data2) {
			((QStringList *)param)->append(data2.getString("name"));
		});
	otherNames.removeDuplicates();
	auto outputDialog = new StreamOutputDialog(this, otherNames, settings_.streamServices(), settings_.twitchIngests());

	outputDialog->setWindowModality(Qt::WindowModal);
	outputDialog->setModal(true);

	if (outputDialog->exec() == QDialog::Accepted) {
		// create a new output
		if (!extra_outputs) {
			return;
		}
		auto s = fiji::model::Data();
		s.setBool("enabled", true);
		s.setBool("expanded", true);
		s.setString("type", "stream");
		s.setString("name", outputDialog->outputName.toUtf8().constData());
		s.setString("stream_server", outputDialog->outputServer.toUtf8().constData());
		s.setString("stream_key", outputDialog->outputKey.toUtf8().constData());
		extra_outputs.append(s);
		AddOutput(outputsLayout, s, extra_outputs, true);
	}

	delete outputDialog;
}

void OBSBasicSettings::AddRecord(bool backtrack)
{
	QStringList otherNames;
	extra_outputs.forEach([param = (void *)(&otherNames)](fiji::model::Data data2) {
			((QStringList *)param)->append(data2.getString("name"));
		});
	otherNames.removeDuplicates();
	auto outputDialog = new RecordOutputDialog(this, otherNames, backtrack);

	outputDialog->setWindowModality(Qt::WindowModal);
	outputDialog->setModal(true);

	if (outputDialog->exec() == QDialog::Accepted) {
		// create a new output
		if (!extra_outputs) {
			return;
		}
		auto s = fiji::model::Data();
		s.setBool("enabled", true);
		s.setBool("expanded", true);
		s.setString("type", backtrack ? "backtrack" : "record");
		s.setString("name", outputDialog->outputName.toUtf8().constData());
		s.setString("path", outputDialog->recordPath.toUtf8().constData());
		s.setString("filename", outputDialog->filenameFormat.toUtf8().constData());
		s.setString("format", outputDialog->fileFormat.toUtf8().constData());
		s.setInt("max_size_mb", outputDialog->maxSize);
		s.setInt("max_time_sec", outputDialog->maxTime);
		extra_outputs.append(s);
		AddOutput(outputsLayout, s, extra_outputs, true);
	}

	delete outputDialog;
}

void OBSBasicSettings::AddVirtualCam()
{
	QStringList otherNames;
	extra_outputs.forEach([param = (void *)(&otherNames)](fiji::model::Data data2) {
			((QStringList *)param)->append(data2.getString("name"));
		});
	otherNames.removeDuplicates();

	std::string name = fiji::view::moduleText("VirtualCamera").toStdString();
	while (true) {
		if (!NameDialog::AskForName(this, fiji::view::moduleText("OutputName"), name)) {
			break;
		}

		if (otherNames.contains(QString::fromUtf8(name))) {
			continue;
		}

		auto s = fiji::model::Data();
		s.setBool("enabled", true);
		s.setBool("expanded", true);
		s.setString("type", "virtual_cam");
		s.setString("name", name.c_str());
		extra_outputs.append(s);
		AddOutput(outputsLayout, s, extra_outputs, true);
		break;
	}
}

void OBSBasicSettings::AddFfmpeg()
{
	QStringList otherNames;
	extra_outputs.forEach([param = (void *)(&otherNames)](fiji::model::Data data2) {
			((QStringList *)param)->append(data2.getString("name"));
		});
	otherNames.removeDuplicates();
	auto outputDialog = new FfmpegOutputDialog(this, settings_, otherNames);

	outputDialog->setWindowModality(Qt::WindowModal);
	outputDialog->setModal(true);

	if (outputDialog->exec() == QDialog::Accepted) {
		// create a new output
		if (!extra_outputs) {
			return;
		}
		auto s = fiji::model::Data();
		s.setBool("enabled", true);
		s.setBool("expanded", true);
		s.setString("type", "ffmpeg");
		outputDialog->SaveSettings(s);

		extra_outputs.append(s);
		AddOutput(outputsLayout, s, extra_outputs, true);
	}

	delete outputDialog;
}

size_t OBSBasicSettings::GetHotkeyByName(const char *name)
{
	return fiji::view::hotkeyPort() ? fiji::view::hotkeyPort()->hotkeyNamed(QString::fromUtf8(name)) : size_t(-1);
}

std::vector<fiji::model::KeyCombo> OBSBasicSettings::GetCombosForHotkey(size_t hotkey)
{
	std::vector<fiji::model::KeyCombo> combos;
	if (fiji::view::hotkeyPort()) {
		for (const auto &c : fiji::view::hotkeyPort()->bindings(hotkey)) {
			combos.push_back(c);
		}
	}
	return combos;
}

void OBSBasicSettings::SaveHotkeys()
{
	for (auto &hw : hotkeys) {
		hw->Save();
	}
}
