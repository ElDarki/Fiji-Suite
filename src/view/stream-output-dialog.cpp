#include "widgets/stream-key-input.hpp"
#include "text.hpp"
#include "../model/stream-platforms.hpp"
#include "stream-output-dialog.hpp"
#include <QAbstractButton>
#include <QComboBox>
#include <QDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSizePolicy>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

// Reset output values, e.g. when user hits the back button
void StreamOutputDialog::resetOutputs()
{
	outputName = QString("");
	outputServer = QString("");
	outputKey = QString("");
}

// For when we're done
void StreamOutputDialog::acceptOutputs()
{
	accept();
}

// For validating the current values and then updating the confirm button state
void StreamOutputDialog::validateOutputs(QPushButton *confirmButton)
{

	if (outputName.isEmpty() || otherNames.contains(outputName)) {
		confirmButton->setEnabled(false);
	} else if (outputServer.isEmpty()) {
		confirmButton->setEnabled(false);
	} else if (outputKey.isEmpty() && !outputServer.contains("whip", Qt::CaseInsensitive) &&
		   !outputServer.startsWith("srt://", Qt::CaseInsensitive) &&
		   !outputServer.startsWith("rist://", Qt::CaseInsensitive)) {
		confirmButton->setEnabled(false);
	} else {
		confirmButton->setEnabled(true);
	}
}

// Helper for generating info QLabels
QLabel *generateInfoLabel(std::string text)
{
	auto label = new QLabel;
	label->setTextFormat(Qt::RichText);
	label->setOpenExternalLinks(true);
	label->setText(fiji::view::moduleText(text.c_str()));
	label->setWordWrap(true);
	label->setAlignment(Qt::AlignTop);

	return label;
}

// Helper for generating form QLabels
QLabel *generateFormLabel(std::string text)
{
	auto label = new QLabel(fiji::view::moduleText(text.c_str()));
	label->setStyleSheet("font-weight: bold;");

	return label;
}

// Helper for generating output name field
QLineEdit *StreamOutputDialog::generateOutputNameField(std::string text, QPushButton *confirmButton, bool edit)
{
	auto field = new QLineEdit;
	field->setText(fiji::view::moduleText(text.c_str()));
	field->setStyleSheet("padding: 4px 8px;");

	if (edit) { // edit mode, set field value from output value
		field->setText(outputName);
	}

	connect(field, &QLineEdit::textEdited, [this, field, confirmButton] {
		outputName = field->text();
		validateOutputs(confirmButton);
	});

	return field;
}

// Helper for generating output server field
QLineEdit *StreamOutputDialog::generateOutputServerField(QPushButton *confirmButton, bool locked, bool edit)
{
	auto field = new QLineEdit;
	field->setStyleSheet("padding: 4px 8px;");
	field->setDisabled(locked);

	if (edit) { // edit mode, set field value from output value
		field->setText(outputServer);
	}

	if (!locked) {
		connect(field, &QLineEdit::textEdited, [this, field, confirmButton] {
			outputServer = field->text();
			validateOutputs(confirmButton);
		});
	}

	return field;
}

// Helper for generating QComboBoxes for server selection
QComboBox *StreamOutputDialog::generateOutputServerCombo(std::string service, QPushButton *confirmButton, bool edit)
{
	auto combo = new QComboBox;
	combo->setMinimumHeight(30);
	combo->setStyleSheet("padding: 4px 8px;");

	if (service == "Twitch") {
		combo->addItem(QString::fromUtf8("Default"), QString::fromUtf8("rtmp://live.twitch.tv/app"));
		for (const auto &ingest : twitchIngests) {
			combo->addItem(ingest.first, ingest.second);
		}
	}

	auto rawOptions = getService(service);

	// turn raw options into actual selectable options
	if (!rawOptions.isNull()) {
		auto servers = rawOptions.getArray("servers");
		auto totalServers = servers.count();

		for (int idx = 0; idx < int(totalServers); idx++) {
			auto item = servers.item(idx);
			combo->addItem(item.getString("name"), item.getString("url"));
		}
	}

	// If we're edit, look up the current value for outputServer and try to set the index
	if (edit) {
		auto selectionIndex = combo->findData(outputServer);
		//		blog(LOG_WARNING, "[Fiji Suite] edit selection %i for value %s", selectionIndex, outputServer.toStdString().c_str());
		if (selectionIndex != -1) {
			combo->setCurrentIndex(selectionIndex);
		}
	}

	// Hook event up after
	connect(combo, &QComboBox::currentIndexChanged, [this, combo, confirmButton] {
		outputServer = combo->currentData().toString();
		validateOutputs(confirmButton);
	});

	// Set default value for server
	//	outputServer = combo->currentData().toString();

	return combo;
}

// Helper for generating output key field
QLineEdit *StreamOutputDialog::generateOutputKeyField(QPushButton *confirmButton, bool edit)
{
	auto field = new StreamKeyInput;
	field->setStyleSheet("padding: 4px 8px;");

	if (edit) { // edit mode, set field value from output value
		field->setText(outputKey);
	}

	// Immediately hide
	field->setEchoMode(StreamKeyInput::EchoMode::Password);

	// On focus, show field
	connect(field, &StreamKeyInput::focusGained, [this, field] { field->setEchoMode(StreamKeyInput::EchoMode::Normal); });

	// On blur, hide field
	connect(field, &StreamKeyInput::focusLost, [this, field] { field->setEchoMode(StreamKeyInput::EchoMode::Password); });

	connect(field, &QLineEdit::textEdited, [this, field, confirmButton] {
		outputKey = field->text();
		validateOutputs(confirmButton);
	});

	return field;
}

// Helper for generating wizard button layout
QHBoxLayout *StreamOutputDialog::generateWizardButtonLayout(QPushButton *confirmButton, QPushButton *serviceButton, bool edit)
{
	auto layout = new QHBoxLayout;
	layout->setSpacing(0);
	layout->setContentsMargins(0, 0, 0, 0);

	if (!edit && serviceButton != nullptr) { // Not edit mode and we have a service (back) button
		layout->addWidget(serviceButton, 1);
		layout->addStretch(1);

		layout->addWidget(confirmButton, 0, Qt::AlignRight);
	} else { // edit mode, push the button to the right
		layout->addWidget(confirmButton, 0, Qt::AlignRight);
	}

	return layout;
}

// Helper for generating QPushButtons w/ style
QPushButton *generateButton(QString text)
{
	auto button = new QPushButton;
	button->setText(text);
	button->setStyleSheet("padding: 4px 12px;");
	button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

	return button;
}

// Helper for generating back button
QPushButton *StreamOutputDialog::generateBackButton()
{
	auto button = generateButton(QString("< Back"));

	connect(button, &QPushButton::clicked, [this] {
		stackedWidget->setCurrentIndex(0);
		resetOutputs();
	});

	return button;
}

QToolButton *StreamOutputDialog::selectionButton(const QString &title, QIcon icon, int selectionStep)
{
	auto button = new QToolButton;

	button->setText(title);
	button->setIcon(icon);
	button->setIconSize(QSize(32, 32));
	button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
	button->setStyleSheet(
		"min-width: 110px; max-width: 110px; min-height: 90px; max-height: 90px; padding-top: 16px; font-weight: bold;");

	connect(button, &QPushButton::clicked, [this, selectionStep] { stackedWidget->setCurrentIndex(selectionStep); });

	return button;
}

// Gets a service from the service array matched by name
fiji::model::Data StreamOutputDialog::getService(std::string serviceName)
{
	auto total = servicesData.count();

	for (int idx = 0; idx < int(total); idx++) {
		auto item = servicesData.item(idx);
		//		blog(LOG_WARNING, "[Fiji Suite] %s", item.getString("name"));

		if (serviceName == item.getString("name")) {
			return item;
		}
	}

	return fiji::model::Data::null();
}

StreamOutputDialog::StreamOutputDialog(QDialog *parent, QStringList _otherNames, fiji::model::DataArray services,
				       QList<QPair<QString, QString>> ingests)
	: QDialog(parent),
	  servicesData(services),
	  twitchIngests(ingests),
	  otherNames(_otherNames)
{

	// Blank info
	resetOutputs();

	//
	setModal(true);
	setContentsMargins(0, 0, 0, 0);
	setFixedSize(650, 400);

	stackedWidget = new QStackedWidget;

	stackedWidget->setStyleSheet("padding: 0px; margin: 0px;");

	// Service selection page
	stackedWidget->addWidget(WizardServicePage());

	// Pages for each service
	stackedWidget->addWidget(WizardInfoKick());
	stackedWidget->addWidget(WizardInfoYouTube());
	stackedWidget->addWidget(WizardInfoTwitter());
	stackedWidget->addWidget(WizardInfoUnknown());
	stackedWidget->addWidget(WizardInfoTwitch());
	stackedWidget->addWidget(WizardInfoTrovo());
	stackedWidget->addWidget(WizardInfoTikTok());
	stackedWidget->addWidget(WizardInfoFacebook());

	stackedWidget->setCurrentIndex(0);

	stackedWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	setWindowTitle(fiji::view::moduleText("NewStreamOutputWindowTitle"));

	auto stackedLayout = new QVBoxLayout;
	stackedLayout->setContentsMargins(0, 0, 0, 0);
	stackedLayout->addWidget(stackedWidget, 1);

	setLayout(stackedLayout);
	show();
}

// Edit mode
StreamOutputDialog::StreamOutputDialog(QDialog *parent, QString name, QString server, QString key, QStringList _otherNames,
				       fiji::model::DataArray services, QList<QPair<QString, QString>> ingests)
	: QDialog(parent),
	  servicesData(services),
	  twitchIngests(ingests),
	  otherNames(_otherNames)
{


	// Blank info
	resetOutputs();

	// Set info from constructor
	outputName = name;
	outputServer = server;
	outputKey = key;

	//
	setModal(true);
	setContentsMargins(0, 0, 0, 0);
	setFixedSize(650, 400);

	auto layout = new QVBoxLayout();

	// Add the appropriate page to the layout based upon the server url
	if (fiji::model::isTwitchServer(outputServer)) { // twitch
		layout->addWidget(WizardInfoTwitch(true));
	} else if (outputServer.contains(QString::fromUtf8(".youtube.com"))) { // youtube
		layout->addWidget(WizardInfoYouTube(true));
	} else if (outputServer.contains(QString::fromUtf8("fa723fc1b171.global-contribute.live-video.net"))) { // kick
		layout->addWidget(WizardInfoKick(true));
	} else if (outputServer.contains(QString::fromUtf8(".tiktokcdn-"))) { // tiktok
		layout->addWidget(WizardInfoTikTok(true));
	} else if (outputServer.contains(QString::fromUtf8(".pscp.tv"))) { // twitter
		layout->addWidget(WizardInfoTwitter(true));
	} else if (outputServer.contains(QString::fromUtf8("livepush.trovo.live"))) { // trovo
		layout->addWidget(WizardInfoTrovo(true));
	} else if (outputServer.contains(QString::fromUtf8(".fbcdn.net")) ||
		   outputServer.contains(QString::fromUtf8(".facebook.com"))) { // facebook
		layout->addWidget(WizardInfoFacebook(true));
	} else { // unknown
		layout->addWidget(WizardInfoUnknown(true));
	}

	setLayout(layout);

	setWindowTitle(fiji::view::moduleText("EditStreamOutputWindowTitle"));

	show();
}

StreamOutputDialog::~StreamOutputDialog()
{
}

QWidget *StreamOutputDialog::WizardServicePage()
{
	auto page = new QWidget(this);
	auto pageLayout = new QVBoxLayout;
	pageLayout->setAlignment(Qt::AlignTop);

	auto description = new QLabel(fiji::view::moduleText("NewOutputSelectService"));
	description->setWordWrap(true);
	description->setStyleSheet("margin-bottom: 20px;");
	pageLayout->addWidget(description);

	// layout for service selection
	auto selectionLayout = new QVBoxLayout;
	selectionLayout->setAlignment(Qt::AlignCenter);

	auto spacerTest = new QSpacerItem(20, 45, QSizePolicy::Fixed, QSizePolicy::Fixed);

	pageLayout->addSpacerItem(spacerTest);

	// row 1
	auto rowOne = new QHBoxLayout;

	rowOne->addWidget(selectionButton("Twitch", platformIconTwitch, 5));
	rowOne->addWidget(selectionButton("YouTube", platformIconYouTube, 2));
	rowOne->addWidget(selectionButton("TikTok", platformIconTikTok, 7));
	rowOne->addWidget(selectionButton("Facebook", platformIconFacebook, 8));

	selectionLayout->addLayout(rowOne);

	// row 2
	auto rowTwo = new QHBoxLayout;

	rowTwo->addWidget(selectionButton("Trovo", platformIconTrovo, 6));
	rowTwo->addWidget(selectionButton("X (Twitter)", platformIconTwitter, 3));
	rowTwo->addWidget(selectionButton("Kick", platformIconKick, 1));
	rowTwo->addWidget(selectionButton(fiji::view::moduleText("OtherService"), platformIconUnknown, 4));

	selectionLayout->addLayout(rowTwo);

	//
	pageLayout->addLayout(selectionLayout);
	page->setLayout(pageLayout);

	return page;
}

QWidget *StreamOutputDialog::WizardInfoKick(bool edit)
{
	auto page = new QWidget(this);
	page->setStyleSheet("padding: 0px; margin: 0px;");

	// Layout
	auto pageLayout = new QVBoxLayout;
	pageLayout->setSpacing(12);

	// Heading
	auto title = new QLabel(fiji::view::moduleText(edit ? "KickServiceInfoEdit" : "KickServiceInfo"));
	title->setWordWrap(true);
	title->setTextFormat(Qt::RichText);
	pageLayout->addWidget(title);

	// Content
	auto contentLayout = new QVBoxLayout;

	// Confirm button - initialised here so we can set state in form input connects
	auto confirmButton = generateButton(QString(fiji::view::moduleText(edit ? "SaveOutput" : "CreateOutput")));

	// Form
	auto formLayout = new QFormLayout;
	formLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	formLayout->setLabelAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);
	formLayout->setSpacing(12);

	// Output name
	auto outputNameField = generateOutputNameField("KickOutput", confirmButton, edit);
	formLayout->addRow(generateFormLabel("OutputName"), outputNameField);

	// Server field
	auto serverSelection = generateOutputServerField(confirmButton, true, edit);
	serverSelection->setText("rtmps://fa723fc1b171.global-contribute.live-video.net");
	formLayout->addRow(generateFormLabel("KickServer"), serverSelection);

	// Server info
	formLayout->addWidget(generateInfoLabel("KickServerInfo"));

	// Server key
	auto outputKeyField = generateOutputKeyField(confirmButton, edit);
	formLayout->addRow(generateFormLabel("KickStreamKey"), outputKeyField);

	// Server key info
	formLayout->addWidget(generateInfoLabel("KickStreamKeyInfo"));

	contentLayout->addLayout(formLayout);

	// spacing
	auto spacer = new QSpacerItem(1, 20, QSizePolicy::Minimum, QSizePolicy::MinimumExpanding);
	contentLayout->addSpacerItem(spacer);

	pageLayout->addLayout(contentLayout);

	// back button
	auto serviceButton = edit ? nullptr : generateBackButton();

	// Controls layout
	auto controlsLayout = generateWizardButtonLayout(confirmButton, serviceButton, edit);

	// confirm button (initialised above so we can set state)
	connect(confirmButton, &QPushButton::clicked, [this] { acceptOutputs(); });

	// Hook it all together
	pageLayout->addLayout(controlsLayout, 1);
	page->setLayout(pageLayout);

	// Defaults for when we're changed to
	if (!edit) {
		connect(stackedWidget, &QStackedWidget::currentChanged,
			[this, outputNameField, serverSelection, outputKeyField, confirmButton] {
				if (stackedWidget->currentIndex() == 1) {
					outputName = outputNameField->text();
					outputServer = serverSelection->text();
					outputKey = outputKeyField->text();
					validateOutputs(confirmButton);
				}
			});
	}

	return page;
}

QWidget *StreamOutputDialog::WizardInfoYouTube(bool edit)
{
	auto page = new QWidget(this);
	page->setStyleSheet("padding: 0px; margin: 0px;");

	// Layout
	auto pageLayout = new QVBoxLayout;
	pageLayout->setSpacing(12);

	// Heading
	auto title = new QLabel(fiji::view::moduleText("YouTubeServiceInfo"));
	pageLayout->addWidget(title);

	// Content
	auto contentLayout = new QVBoxLayout;

	// Confirm button - initialised here so we can set state in form input connects
	auto confirmButton = generateButton(QString(fiji::view::moduleText(edit ? "SaveOutput" : "CreateOutput")));

	// Form
	auto formLayout = new QFormLayout;
	formLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	formLayout->setLabelAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);
	formLayout->setSpacing(12);

	// Output name
	auto outputNameField = generateOutputNameField("YouTubeOutput", confirmButton, edit);
	formLayout->addRow(generateFormLabel("OutputName"), outputNameField);

	// Server selection
	auto serverSelection = generateOutputServerCombo("YouTube - RTMPS", confirmButton, edit);
	formLayout->addRow(generateFormLabel("YouTubeServer"), serverSelection);

	// Server info
	formLayout->addWidget(generateInfoLabel("YouTubeServerInfo"));

	// Server key
	auto outputKeyField = generateOutputKeyField(confirmButton, edit);
	formLayout->addRow(generateFormLabel("YouTubeStreamKey"), outputKeyField);

	// Server key info
	formLayout->addWidget(generateInfoLabel("YouTubeStreamKeyInfo"));

	contentLayout->addLayout(formLayout);

	// spacing
	auto spacer = new QSpacerItem(1, 20, QSizePolicy::Minimum, QSizePolicy::MinimumExpanding);
	contentLayout->addSpacerItem(spacer);

	pageLayout->addLayout(contentLayout);

	// back button
	auto serviceButton = edit ? nullptr : generateBackButton();

	// Controls layout
	auto controlsLayout = generateWizardButtonLayout(confirmButton, serviceButton, edit);

	// confirm button (initialised above so we can set state)
	connect(confirmButton, &QPushButton::clicked, [this] { acceptOutputs(); });

	// Hook it all together
	pageLayout->addLayout(controlsLayout, 1);
	page->setLayout(pageLayout);

	// Defaults for when we're changed to
	if (!edit) {
		connect(stackedWidget, &QStackedWidget::currentChanged,
			[this, outputNameField, serverSelection, outputKeyField, confirmButton] {
				if (stackedWidget->currentIndex() == 2) {
					outputName = outputNameField->text();
					outputServer = serverSelection->currentData().toString();
					outputKey = outputKeyField->text();
					validateOutputs(confirmButton);
				}
			});
	}

	return page;
}

QWidget *StreamOutputDialog::WizardInfoTwitter(bool edit)
{
	auto page = new QWidget(this);
	page->setStyleSheet("padding: 0px; margin: 0px;");

	// Layout
	auto pageLayout = new QVBoxLayout;
	pageLayout->setSpacing(12);

	// Heading
	auto title = new QLabel(fiji::view::moduleText("TwitterServiceInfo"));
	pageLayout->addWidget(title);

	// Content
	auto contentLayout = new QVBoxLayout;

	// Confirm button - initialised here so we can set state in form input connects
	auto confirmButton = generateButton(QString(fiji::view::moduleText(edit ? "SaveOutput" : "CreateOutput")));

	// Form
	auto formLayout = new QFormLayout;
	formLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	formLayout->setLabelAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);
	formLayout->setSpacing(12);

	// Output name
	auto outputNameField = generateOutputNameField("TwitterOutput", confirmButton, edit);
	formLayout->addRow(generateFormLabel("OutputName"), outputNameField);

	// Server selection
	auto serverSelection = generateOutputServerCombo("Twitter", confirmButton, edit);
	formLayout->addRow(generateFormLabel("TwitterServer"), serverSelection);

	// Server info
	formLayout->addWidget(generateInfoLabel("TwitterServerInfo"));

	// Server key
	auto outputKeyField = generateOutputKeyField(confirmButton, edit);
	formLayout->addRow(generateFormLabel("TwitterStreamKey"), outputKeyField);

	// Server key info
	formLayout->addWidget(generateInfoLabel("TwitterStreamKeyInfo"));

	contentLayout->addLayout(formLayout);

	// spacing
	auto spacer = new QSpacerItem(1, 20, QSizePolicy::Minimum, QSizePolicy::MinimumExpanding);
	contentLayout->addSpacerItem(spacer);

	pageLayout->addLayout(contentLayout);

	// back button
	auto serviceButton = edit ? nullptr : generateBackButton();

	// Controls layout
	auto controlsLayout = generateWizardButtonLayout(confirmButton, serviceButton, edit);

	// confirm button (initialised above so we can set state)
	connect(confirmButton, &QPushButton::clicked, [this] { acceptOutputs(); });

	// Hook it all together
	pageLayout->addLayout(controlsLayout, 1);
	page->setLayout(pageLayout);

	// Defaults for when we're changed to
	if (!edit) {
		connect(stackedWidget, &QStackedWidget::currentChanged,
			[this, outputNameField, serverSelection, outputKeyField, confirmButton] {
				if (stackedWidget->currentIndex() == 3) {
					outputName = outputNameField->text();
					outputServer = serverSelection->currentData().toString();
					outputKey = outputKeyField->text();
					validateOutputs(confirmButton);
				}
			});
	}

	return page;
}

QWidget *StreamOutputDialog::WizardInfoUnknown(bool edit)
{
	auto page = new QWidget(this);
	page->setStyleSheet("padding: 0px; margin: 0px;");

	// Layout
	auto pageLayout = new QVBoxLayout;
	pageLayout->setSpacing(12);

	// Heading
	auto title = new QLabel(fiji::view::moduleText("CustomServiceInfo"));
	title->setWordWrap(true);
	title->setTextFormat(Qt::RichText);
	pageLayout->addWidget(title);

	// Content
	auto contentLayout = new QVBoxLayout;

	// Confirm button - initialised here so we can set state in form input connects
	auto confirmButton = generateButton(QString(fiji::view::moduleText(edit ? "SaveOutput" : "CreateOutput")));

	// Form
	auto formLayout = new QFormLayout;
	formLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	formLayout->setLabelAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);
	formLayout->setSpacing(12);

	// Output name
	auto outputNameField = generateOutputNameField("CustomOutput", confirmButton, edit);
	formLayout->addRow(generateFormLabel("OutputName"), outputNameField);

	// Server field
	auto serverSelection = generateOutputServerField(confirmButton, false, edit);
	formLayout->addRow(generateFormLabel("CustomServer"), serverSelection);

	// Server info
	formLayout->addWidget(generateInfoLabel("CustomServerInfo"));

	// Server key
	auto outputKeyField = generateOutputKeyField(confirmButton, edit);
	formLayout->addRow(generateFormLabel("CustomStreamKey"), outputKeyField);

	// Server key info
	formLayout->addWidget(generateInfoLabel("CustomStreamKeyInfo"));

	contentLayout->addLayout(formLayout);

	// spacing
	auto spacer = new QSpacerItem(1, 20, QSizePolicy::Minimum, QSizePolicy::MinimumExpanding);
	contentLayout->addSpacerItem(spacer);

	pageLayout->addLayout(contentLayout);

	// back button
	auto serviceButton = edit ? nullptr : generateBackButton();

	// Controls layout
	auto controlsLayout = generateWizardButtonLayout(confirmButton, serviceButton, edit);

	// confirm button (initialised above so we can set state)
	connect(confirmButton, &QPushButton::clicked, [this] { acceptOutputs(); });

	// Hook it all together
	pageLayout->addLayout(controlsLayout, 1);
	page->setLayout(pageLayout);

	// Defaults for when we're changed to
	if (!edit) {
		connect(stackedWidget, &QStackedWidget::currentChanged,
			[this, outputNameField, serverSelection, outputKeyField, confirmButton] {
				if (stackedWidget->currentIndex() == 4) {
					outputName = outputNameField->text();
					outputServer = serverSelection->text();
					outputKey = outputKeyField->text();
					validateOutputs(confirmButton);
				}
			});
	}

	return page;
}

QWidget *StreamOutputDialog::WizardInfoTwitch(bool edit)
{
	auto page = new QWidget(this);
	page->setStyleSheet("padding: 0px; margin: 0px;");

	// Layout
	auto pageLayout = new QVBoxLayout;
	pageLayout->setSpacing(12);

	// Heading
	auto title = new QLabel(fiji::view::moduleText("TwitchServiceInfo"));
	pageLayout->addWidget(title);

	// Content
	auto contentLayout = new QVBoxLayout;

	// Confirm button - initialised here so we can set state in form input connects
	auto confirmButton = generateButton(QString(fiji::view::moduleText(edit ? "SaveOutput" : "CreateOutput")));

	// Form
	auto formLayout = new QFormLayout;
	formLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	formLayout->setLabelAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);
	formLayout->setSpacing(12);

	// Output name
	auto outputNameField = generateOutputNameField("TwitchOutput", confirmButton, edit);
	formLayout->addRow(generateFormLabel("OutputName"), outputNameField);

	// Server selection
	auto serverSelection = generateOutputServerCombo("Twitch", confirmButton, edit);
	formLayout->addRow(generateFormLabel("TwitchServer"), serverSelection);

	// Server info
	formLayout->addWidget(generateInfoLabel("TwitchServerInfo"));

	// Server key
	auto outputKeyField = generateOutputKeyField(confirmButton, edit);
	formLayout->addRow(generateFormLabel("TwitchStreamKey"), outputKeyField);

	// Server key info
	formLayout->addWidget(generateInfoLabel("TwitchStreamKeyInfo"));

	contentLayout->addLayout(formLayout);

	// spacing
	auto spacer = new QSpacerItem(1, 20, QSizePolicy::Minimum, QSizePolicy::MinimumExpanding);
	contentLayout->addSpacerItem(spacer);

	pageLayout->addLayout(contentLayout);

	// back button
	auto serviceButton = edit ? nullptr : generateBackButton();

	// Controls layout
	auto controlsLayout = generateWizardButtonLayout(confirmButton, serviceButton, edit);

	// confirm button (initialised above so we can set state)
	connect(confirmButton, &QPushButton::clicked, [this] { acceptOutputs(); });

	// Hook it all together
	pageLayout->addLayout(controlsLayout, 1);
	page->setLayout(pageLayout);

	// Defaults for when we're changed to
	if (!edit) {
		connect(stackedWidget, &QStackedWidget::currentChanged,
			[this, outputNameField, serverSelection, outputKeyField, confirmButton] {
				if (stackedWidget->currentIndex() == 5) {
					outputName = outputNameField->text();
					outputServer = serverSelection->currentData().toString();
					outputKey = outputKeyField->text();
					validateOutputs(confirmButton);
				}
			});
	}

	return page;
}

QWidget *StreamOutputDialog::WizardInfoTrovo(bool edit)
{
	auto page = new QWidget(this);
	page->setStyleSheet("padding: 0px; margin: 0px;");

	// Layout
	auto pageLayout = new QVBoxLayout;
	pageLayout->setSpacing(12);

	// Heading
	auto title = new QLabel(fiji::view::moduleText("TrovoServiceInfo"));
	title->setWordWrap(true);
	title->setTextFormat(Qt::RichText);
	pageLayout->addWidget(title);

	// Content
	auto contentLayout = new QVBoxLayout;

	// Confirm button - initialised here so we can set state in form input connects
	auto confirmButton = generateButton(QString(fiji::view::moduleText(edit ? "SaveOutput" : "CreateOutput")));

	// Form
	auto formLayout = new QFormLayout;
	formLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	formLayout->setLabelAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);
	formLayout->setSpacing(12);

	// Output name
	auto outputNameField = generateOutputNameField("TrovoOutput", confirmButton, edit);
	formLayout->addRow(generateFormLabel("OutputName"), outputNameField);

	// Server field
	auto serverSelection = generateOutputServerField(confirmButton, true, edit);
	serverSelection->setText("rtmp://livepush.trovo.live/live/");

	formLayout->addRow(generateFormLabel("TrovoServer"), serverSelection);

	// Server info
	formLayout->addWidget(generateInfoLabel("TrovoServerInfo"));

	// Server key
	auto outputKeyField = generateOutputKeyField(confirmButton, edit);
	formLayout->addRow(generateFormLabel("TrovoStreamKey"), outputKeyField);

	// Server key info
	formLayout->addWidget(generateInfoLabel("TrovoStreamKeyInfo"));

	contentLayout->addLayout(formLayout);

	// spacing
	auto spacer = new QSpacerItem(1, 20, QSizePolicy::Minimum, QSizePolicy::MinimumExpanding);
	contentLayout->addSpacerItem(spacer);

	pageLayout->addLayout(contentLayout);

	// back button
	auto serviceButton = edit ? nullptr : generateBackButton();

	// Controls layout
	auto controlsLayout = generateWizardButtonLayout(confirmButton, serviceButton, edit);

	// confirm button (initialised above so we can set state)
	connect(confirmButton, &QPushButton::clicked, [this] { acceptOutputs(); });

	// Hook it all together
	pageLayout->addLayout(controlsLayout, 1);
	page->setLayout(pageLayout);

	// Defaults for when we're changed to
	if (!edit) {
		connect(stackedWidget, &QStackedWidget::currentChanged,
			[this, outputNameField, serverSelection, outputKeyField, confirmButton] {
				if (stackedWidget->currentIndex() == 6) {
					outputName = outputNameField->text();
					outputServer = serverSelection->text();
					outputKey = outputKeyField->text();
					validateOutputs(confirmButton);
				}
			});
	}

	return page;
}

QWidget *StreamOutputDialog::WizardInfoTikTok(bool edit)
{
	auto page = new QWidget(this);
	page->setStyleSheet("padding: 0px; margin: 0px;");

	// Layout
	auto pageLayout = new QVBoxLayout;
	pageLayout->setSpacing(12);

	// Heading
	auto title = new QLabel(fiji::view::moduleText("TikTokServiceInfo"));
	title->setWordWrap(true);
	title->setTextFormat(Qt::RichText);
	pageLayout->addWidget(title);

	// Content
	auto contentLayout = new QVBoxLayout;

	// Confirm button - initialised here so we can set state in form input connects
	auto confirmButton = generateButton(QString(fiji::view::moduleText(edit ? "SaveOutput" : "CreateOutput")));

	// Form
	auto formLayout = new QFormLayout;
	formLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	formLayout->setLabelAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);
	formLayout->setSpacing(12);

	// Output name
	auto outputNameField = generateOutputNameField("TikTokOutput", confirmButton, edit);
	formLayout->addRow(generateFormLabel("OutputName"), outputNameField);

	// Server field
	auto serverSelection = generateOutputServerField(confirmButton, false, edit);
	formLayout->addRow(generateFormLabel("TikTokServer"), serverSelection);

	// Server info
	formLayout->addWidget(generateInfoLabel("TikTokServerInfo"));

	// Server key
	auto outputKeyField = generateOutputKeyField(confirmButton, edit);
	formLayout->addRow(generateFormLabel("TikTokStreamKey"), outputKeyField);

	// Server key info
	formLayout->addWidget(generateInfoLabel("TikTokStreamKeyInfo"));

	contentLayout->addLayout(formLayout);

	// spacing
	auto spacer = new QSpacerItem(1, 20, QSizePolicy::Minimum, QSizePolicy::MinimumExpanding);
	contentLayout->addSpacerItem(spacer);

	pageLayout->addLayout(contentLayout);

	// back button
	auto serviceButton = edit ? nullptr : generateBackButton();

	// Controls layout
	auto controlsLayout = generateWizardButtonLayout(confirmButton, serviceButton, edit);

	// confirm button (initialised above so we can set state)
	connect(confirmButton, &QPushButton::clicked, [this] { acceptOutputs(); });

	// Hook it all together
	pageLayout->addLayout(controlsLayout, 1);
	page->setLayout(pageLayout);

	// Defaults for when we're changed to
	if (!edit) {
		connect(stackedWidget, &QStackedWidget::currentChanged,
			[this, outputNameField, serverSelection, outputKeyField, confirmButton] {
				if (stackedWidget->currentIndex() == 7) {
					outputName = outputNameField->text();
					outputServer = serverSelection->text();
					outputKey = outputKeyField->text();
					validateOutputs(confirmButton);
				}
			});
	}

	return page;
}

QWidget *StreamOutputDialog::WizardInfoFacebook(bool edit)
{
	auto page = new QWidget(this);
	page->setStyleSheet("padding: 0px; margin: 0px;");

	// Layout
	auto pageLayout = new QVBoxLayout;
	pageLayout->setSpacing(12);

	// Heading
	auto title = new QLabel(fiji::view::moduleText("FacebookServiceInfo"));
	title->setWordWrap(true);
	title->setTextFormat(Qt::RichText);
	pageLayout->addWidget(title);

	// Content
	auto contentLayout = new QVBoxLayout;

	// Confirm button - initialised here so we can set state in form input connects
	auto confirmButton = generateButton(QString(fiji::view::moduleText(edit ? "SaveOutput" : "CreateOutput")));

	// Form
	auto formLayout = new QFormLayout;
	formLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	formLayout->setLabelAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);
	formLayout->setSpacing(12);

	// Output name
	auto outputNameField = generateOutputNameField("FacebookOutput", confirmButton, edit);
	formLayout->addRow(generateFormLabel("OutputName"), outputNameField);

	// Server field
	auto serverSelection = generateOutputServerField(confirmButton, false, edit);
	if (!edit) {
		serverSelection->setText("rtmps://rtmp-api.facebook.com:443/rtmp/");
	}

	formLayout->addRow(generateFormLabel("FacebookServer"), serverSelection);

	// Server info
	formLayout->addWidget(generateInfoLabel("FacebookServerInfo"));

	// Server key
	auto outputKeyField = generateOutputKeyField(confirmButton, edit);
	formLayout->addRow(generateFormLabel("FacebookStreamKey"), outputKeyField);

	// Server key info
	formLayout->addWidget(generateInfoLabel("FacebookStreamKeyInfo"));

	contentLayout->addLayout(formLayout);

	// spacing
	auto spacer = new QSpacerItem(1, 20, QSizePolicy::Minimum, QSizePolicy::MinimumExpanding);
	contentLayout->addSpacerItem(spacer);

	pageLayout->addLayout(contentLayout);

	// back button
	auto serviceButton = edit ? nullptr : generateBackButton();

	// Controls layout
	auto controlsLayout = generateWizardButtonLayout(confirmButton, serviceButton, edit);

	// confirm button (initialised above so we can set state)
	connect(confirmButton, &QPushButton::clicked, [this] { acceptOutputs(); });

	// Hook it all together
	pageLayout->addLayout(controlsLayout, 1);
	page->setLayout(pageLayout);

	// Defaults for when we're changed to
	if (!edit) {
		connect(stackedWidget, &QStackedWidget::currentChanged,
			[this, outputNameField, serverSelection, outputKeyField, confirmButton] {
				if (stackedWidget->currentIndex() == 8) {
					outputName = outputNameField->text();
					outputServer = serverSelection->text();
					outputKey = outputKeyField->text();
					validateOutputs(confirmButton);
				}
			});
	}

	return page;
}
