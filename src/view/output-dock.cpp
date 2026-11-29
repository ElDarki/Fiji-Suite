#include "output-dock.hpp"

#include "../controller/outputs-controller.hpp"
#include "../model/output-info.hpp"
#include "icons.hpp"
#include "output-widget.hpp"
#include "text.hpp"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace fiji::view {

using Main = controller::OutputsController::Main;

namespace {

const int kPlatformIconSize = 36;

QIcon themeIcon(int theme, const char *fallback)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
	return QIcon::fromTheme(QIcon::ThemeIcon(theme), QIcon(QString::fromUtf8(fallback)));
#else
	Q_UNUSED(theme);
	return QIcon(QString::fromUtf8(fallback));
#endif
}

#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
const int kPlay = int(QIcon::ThemeIcon::MediaPlaybackStart), kStop = int(QIcon::ThemeIcon::MediaPlaybackStop);
#else
const int kPlay = 0, kStop = 0;
#endif

// One of OBS's own outputs: a name, "Main canvas" and a button.
QHBoxLayout *mainRow(const char *nameKey, QLabel **canvasLabel = nullptr)
{
	auto row = new QHBoxLayout;
	row->setContentsMargins(5, 0, 5, 0);
	row->setSpacing(0);
	row->addWidget(new QLabel(moduleText(nameKey)), 1);
	auto canvas = new QLabel(moduleText("MainCanvas"));
	row->addWidget(canvas, 1);
	if (canvasLabel) {
		*canvasLabel = canvas;
	}
	return row;
}

QPushButton *mainButton(const char *objectName, const char *on, const char *off)
{
	auto button = new QPushButton;
	button->setObjectName(QString::fromUtf8(objectName));
	button->setMinimumHeight(30);
	button->setIcon(twoStateIcon(QString::fromUtf8(on), QString::fromUtf8(off)));
	button->setCheckable(true);
	button->setChecked(false);
	return button;
}

} // namespace

OutputDock::OutputDock(controller::OutputsController &controller, QWidget *parent)
	: QFrame(parent),
	  controller_(controller)
{
	auto content = new QWidget;
	auto scroll = new QScrollArea;
	scroll->setWidget(content);
	scroll->setWidgetResizable(true);
	scroll->setLineWidth(0);
	scroll->setFrameShape(QFrame::NoFrame);

	auto layout = new QVBoxLayout;
	layout->setContentsMargins(0, 0, 0, 0);
	layout->addWidget(scroll);

	// ---- the toolbar ----
	auto toolbar = new QToolBar();
	toolbar->setObjectName(QStringLiteral("outputsToolbar"));
	toolbar->setIconSize(QSize(16, 16));
	toolbar->setFloatable(false);
	auto style = [toolbar](QAction *a, const char *themeId, const char *cls) {
		toolbar->widgetForAction(a)->setProperty("themeID", QString::fromUtf8(themeId));
		toolbar->widgetForAction(a)->setProperty("class", cls);
	};
	auto a = toolbar->addAction(QIcon(QStringLiteral(":/settings/images/settings/general.svg")), obsText("Settings"), [this] {
		if (openSettings) {
			openSettings(2, nullptr);
		}
	});
	style(a, "propertiesIconSmall", "icon-gear");

	auto addMenu = new QMenu(this);
	a = toolbar->addAction(QIcon(QStringLiteral(":/res/images/plus.svg")), moduleText("AddOutput"),
			       [addMenu] { addMenu->exec(QCursor::pos()); });
	style(a, "addIconSmall", "icon-plus");

	a = toolbar->addAction(themeIcon(kPlay, ":/res/images/media/media_play.svg"), moduleText("StartAll"));
	connect(a, &QAction::triggered, this, [this] {
		QMenu menu;
		auto all = menu.addAction(themeIcon(kPlay, ":/res/images/media/media_play.svg"), moduleText("StartAllOutputs"),
					  [this] { StartAll(false, false); });
		all->setProperty("themeID", QStringLiteral("playIcon"));
		all->setProperty("class", "icon-media-play");
		bool anyStream = controller_.mainShown().stream, anyRecord = controller_.mainShown().record;
		for (const auto &name : controller_.names()) {
			const auto info = controller_.info(name);
			anyStream = anyStream || model::isStreamOutput(info);
			anyRecord = anyRecord || model::isRecordOutput(info);
		}
		if (anyStream) {
			menu.addAction(QIcon(QStringLiteral(":/fiji/media/stream.svg")), moduleText("StartAllStreams"),
				       [this] { StartAll(true, false); });
		}
		if (anyRecord) {
			menu.addAction(QIcon(QStringLiteral(":/fiji/media/record.svg")), moduleText("StartAllRecordings"),
				       [this] { StartAll(false, true); });
		}
		menu.exec(QCursor::pos());
	});
	style(a, "playIcon", "icon-media-play");
	a->setIconText(moduleText("StartAll"));
	static_cast<QToolButton *>(toolbar->widgetForAction(a))->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	toolbar->widgetForAction(a)->setStyleSheet("QToolButton { min-width: 80px; max-width: none; }");

	a = toolbar->addAction(themeIcon(kStop, ":/res/images/media/media_stop.svg"), moduleText("StopAllOutputs"),
			       [this] { StopAll(false, false); });
	style(a, "stopIcon", "icon-media-stop");

	const struct {
		const char *icon, *label, *type;
	} kinds[] = {{":/fiji/media/stream.svg", "Stream", "stream"},
		     {":/fiji/media/record.svg", "Record", "record"},
		     {":/fiji/media/backtrack_off.svg", "Backtrack", "backtrack"},
		     {":/fiji/media/virtual_cam_off.svg", "VirtualCamera", "virtual_cam"},
		     {":/fiji/media/ffmpeg_off.svg", "FfmpegOutput", "ffmpeg"}};
	for (const auto &k : kinds) {
		const char *type = k.type;
		addMenu->addAction(QIcon(QString::fromUtf8(k.icon)), moduleText(k.label), [this, type] {
			if (openSettings) {
				openSettings(2, type);
			}
		});
	}

	groupsLayout_ = new QVBoxLayout;
	groupsLayout_->setContentsMargins(0, 0, 0, 0);
	layout->addLayout(groupsLayout_);
	layout->addWidget(toolbar);
	setLayout(layout);

	mainLayout_ = new QVBoxLayout;
	mainLayout_->setContentsMargins(0, 0, 0, 0);
	content->setLayout(mainLayout_);

	// ---- OBS's stream ----
	platformIcon_ = new QLabel;
	platformIcon_->setPixmap(platformIcon(QString()).pixmap(kPlatformIconSize, kPlatformIconSize));
	auto row = new QHBoxLayout;
	row->setContentsMargins(5, 0, 5, 0);
	row->setSpacing(0);
	row->addWidget(platformIcon_);
	row->addWidget(new QLabel(moduleText("BuiltinStream")), 1);
	streamCanvas_ = new QLabel(moduleText("MainCanvas"));
	row->addWidget(streamCanvas_, 1);
	streamButton_ = mainButton("canvasStream", ":/fiji/media/streaming.svg", ":/fiji/media/stream.svg");
	streamButton_->setToolTip(moduleText("Stream"));
	connect(streamButton_, &QPushButton::clicked, this, [this] {
		if (controller_.mainActive(Main::Stream)) {
			bool stop = true;
			if (controller_.warnBeforeStoppingStream() && isVisible()) {
				stop = QMessageBox::question(this, obsText("ConfirmStop.Title"), obsText("ConfirmStop.Text"),
							     QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
			}
			if (stop) {
				controller_.mainStop(Main::Stream);
			}
			streamButton_->setChecked(!stop);
		} else {
			bool start = true;
			if (controller_.warnBeforeStartingStream() && isVisible()) {
				start = QMessageBox::question(this, obsText("ConfirmStart.Title"), obsText("ConfirmStart.Text"),
							      QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
			}
			if (start) {
				controller_.mainStart(Main::Stream);
			}
			streamButton_->setChecked(true);
		}
	});
	row->addWidget(streamButton_);
	streamRow_ = new QFrame;
	streamRow_->setLayout(row);
	mainLayout_->addWidget(streamRow_);

	// ---- OBS's recording: OBS's own record button, with its own confirmation ----
	row = mainRow("BuiltinRecord");
	recordButton_ = mainButton("canvasRecord", ":/fiji/media/recording.svg", ":/fiji/media/record.svg");
	connect(recordButton_, &QPushButton::clicked, this, [this] { controller_.mainToggleRecording(); });
	row->addWidget(recordButton_);
	recordRow_ = new QFrame;
	recordRow_->setLayout(row);
	mainLayout_->addWidget(recordRow_);

	// ---- OBS's replay buffer: on/off, and save ----
	row = mainRow("BuiltinBacktrack");
	backtrackToggle_ = new QPushButton;
	backtrackToggle_->setCheckable(true);
	backtrackToggle_->setStyleSheet(QStringLiteral(
		"QPushButton{ border-top-right-radius: 0; border-bottom-right-radius: 0; width: 32px; padding-left: 0px; padding-right: 0px;}"));
	auto inner = new QHBoxLayout;
	backtrackToggle_->setLayout(inner);
	backtrackCheck_ = new QCheckBox;
	inner->addWidget(backtrackCheck_);
	backtrackSave_ = mainButton("canvasBacktrack", ":/fiji/media/backtrack_on.svg", ":/fiji/media/backtrack_off.svg");
	backtrackSave_->setStyleSheet(QStringLiteral(
		"QPushButton{min-width: 32px; padding-left: 0px; padding-right: 0px; border-top-left-radius: 0; border-bottom-left-radius: 0;}"));
	connect(backtrackSave_, &QPushButton::clicked, this, [this] {
		if (controller_.mainActive(Main::Backtrack)) {
			controller_.mainSaveReplay();
			backtrackSave_->setChecked(true);
		} else {
			backtrackSave_->setChecked(false);
		}
	});
	connect(backtrackToggle_, &QPushButton::clicked, this, [this] {
		const bool enabled = backtrackToggle_->isChecked();
		if (enabled != backtrackCheck_->isChecked()) {
			backtrackCheck_->setChecked(enabled);
		}
		if (enabled != backtrackSave_->isChecked()) {
			backtrackSave_->setChecked(enabled);
		}
		if (enabled) {
			controller_.mainStart(Main::Backtrack);
		} else {
			controller_.mainStop(Main::Backtrack);
		}
	});
	connect(backtrackCheck_, &QCheckBox::toggled, this, [this] {
		if (backtrackCheck_->isChecked() != backtrackToggle_->isChecked()) {
			backtrackToggle_->click();
		}
	});
	auto pair = new QHBoxLayout;
	pair->setContentsMargins(0, 0, 0, 0);
	pair->setSpacing(0);
	pair->addWidget(backtrackToggle_);
	pair->addWidget(backtrackSave_);
	row->addLayout(pair);
	backtrackRow_ = new QFrame;
	backtrackRow_->setLayout(row);
	mainLayout_->addWidget(backtrackRow_);

	// ---- OBS's virtual camera ----
	row = mainRow("BuiltinVirtualCamera");
	virtualCamButton_ = mainButton("canvasVirtualCamera", ":/fiji/media/virtual_cam_on.svg", ":/fiji/media/virtual_cam_off.svg");
	connect(virtualCamButton_, &QPushButton::clicked, this, [this] {
		const bool active = controller_.mainActive(Main::VirtualCam);
		if (active) {
			controller_.mainStop(Main::VirtualCam);
		} else {
			controller_.mainStart(Main::VirtualCam);
		}
		virtualCamButton_->setChecked(!active);
	});
	row->addWidget(virtualCamButton_);
	virtualCamRow_ = new QFrame;
	virtualCamRow_->setLayout(row);
	mainLayout_->addWidget(virtualCamRow_);

	// ---- the plugin's outputs, then a spacer ----
	outputsLayout_ = new QVBoxLayout;
	outputsLayout_->setContentsMargins(0, 0, 0, 0);
	outputsLayout_->setSpacing(0);
	mainLayout_->addLayout(outputsLayout_);
	auto spacer = new QWidget();
	spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	mainLayout_->addWidget(spacer);

	connect(&controller_, &controller::OutputsController::listChanged, this, [this] {
		rebuildOutputs();
		rebuildGroups();
	});
	connect(&controller_, &controller::OutputsController::mainChanged, this, &OutputDock::mainChanged);
	connect(&controller_, &controller::OutputsController::streamCanvases, this, [this](const QStringList &canvases) {
		streamCanvas_->setText(canvases.size() > 1 ? canvases.join(", ") : moduleText("MainCanvas"));
	});
	connect(&controller_, &controller::OutputsController::startPressed, this, [this](const QString &name) {
		if (auto row = rowNamed(name)) {
			row->press();
		}
	});
	connect(&controller_, &controller::OutputsController::stopPressed, this, [this](const QString &name) {
		if (auto row = rowNamed(name)) {
			row->press();
		}
	});
	connect(&controller_, &controller::OutputsController::startAllPressed, this, &OutputDock::StartAll);
	connect(&controller_, &controller::OutputsController::stopAllPressed, this, &OutputDock::StopAll);
	connect(&controller_, &controller::OutputsController::startGroupPressed, this, &OutputDock::StartGroup);
	connect(&controller_, &controller::OutputsController::stopGroupPressed, this, &OutputDock::StopGroup);

	connect(&timer_, &QTimer::timeout, this, &OutputDock::tick);
	timer_.start(500);
}

OutputWidget *OutputDock::rowNamed(const QString &name) const
{
	for (auto row : rows_) {
		if (row->name() == name) {
			return row;
		}
	}
	return nullptr;
}

// The plugin's outputs in the profile's order: rows kept for outputs still there.
void OutputDock::rebuildOutputs()
{
	const auto shown = controller_.mainShown();
	streamRow_->setVisible(shown.stream);
	recordRow_->setVisible(shown.record);
	backtrackRow_->setVisible(shown.backtrack);
	virtualCamRow_->setVisible(shown.virtualCam);

	const QStringList names = controller_.names();
	std::vector<OutputWidget *> kept;
	for (auto row : rows_) {
		outputsLayout_->removeWidget(row);
		if (names.contains(row->name())) {
			kept.push_back(row);
		} else {
			row->deleteLater();
		}
	}
	rows_.clear();
	for (const auto &name : names) {
		OutputWidget *row = nullptr;
		for (auto k : kept) {
			if (k->name() == name) {
				row = k;
			}
		}
		if (row) {
			row->refresh();
		} else {
			row = new OutputWidget(controller_, name, this);
			connect(row, &OutputWidget::groupsChanged, this, [this] {
				if (saveProfile) {
					saveProfile();
				}
			});
		}
		rows_.push_back(row);
		outputsLayout_->addWidget(row);
	}
}

// One row per group under the output list: a live count and Start / Stop for the whole group.
void OutputDock::rebuildGroups()
{
	for (auto &g : groups_) {
		groupsLayout_->removeWidget(g.row);
		delete g.row;
	}
	groups_.clear();
	for (const auto &name : controller_.groups()) {
		groups_.emplace_back();
		auto &g = groups_.back();
		g.name = name;
		g.row = new QFrame;
		auto row = new QHBoxLayout;
		row->setContentsMargins(5, 2, 5, 2);
		g.label = new QLabel(name);
		row->addWidget(g.label, 1);
		auto start = new QPushButton(moduleText("StartHotkey"));
		connect(start, &QPushButton::clicked, this, [this, name] { StartGroup(name); });
		row->addWidget(start);
		auto stop = new QPushButton(moduleText("StopHotkey"));
		connect(stop, &QPushButton::clicked, this, [this, name] { StopGroup(name); });
		row->addWidget(stop);
		g.row->setLayout(row);
		groupsLayout_->addWidget(g.row);
	}
	updateGroupStatus();
}

void OutputDock::updateGroupStatus()
{
	for (auto &g : groups_) {
		int members = 0, live = 0;
		for (const auto &name : controller_.names()) {
			if (controller_.info(name).group != g.name) {
				continue;
			}
			members++;
			if (controller_.active(name)) {
				live++;
			}
		}
		const auto text = moduleText("GroupStatus").arg(g.name).arg(live).arg(members);
		if (g.label->text() != text) {
			g.label->setText(text);
		}
	}
}

void OutputDock::mainChanged(int kind, bool active)
{
	auto button = kind == Main::Stream       ? streamButton_
		      : kind == Main::Record     ? recordButton_
		      : kind == Main::Backtrack  ? backtrackSave_
						 : virtualCamButton_;
	if (kind == Main::Backtrack) {
		backtrackToggle_->setChecked(active);
		backtrackCheck_->setChecked(active);
	}
	button->setChecked(active);
	button->setText(active ? QStringLiteral("00:00") : QString());
}

void OutputDock::tick()
{
	if (exiting_) {
		return;
	}
	controller_.poll();
	const QString url = controller_.mainPlatformUrl();
	if (url != platformUrl_) {
		platformUrl_ = url;
		platformIcon_->setPixmap(platformIcon(url).pixmap(kPlatformIconSize, kPlatformIconSize));
	}
	const auto shown = controller_.mainShown();
	const auto now = QDateTime::currentDateTime();
	auto follow = [&](bool show, Main kind, QPushButton *button) {
		if (!show) {
			return;
		}
		const bool active = controller_.mainActive(kind);
		if (button->isChecked() != active) {
			button->setChecked(active);
			if (!active) {
				button->setText(QString());
			}
		} else if (active) {
			button->setText(model::elapsedLabel(controller_.mainStartTime(kind).msecsTo(now)));
		}
	};
	follow(shown.stream, Main::Stream, streamButton_);
	follow(shown.record, Main::Record, recordButton_);
	if (shown.backtrack) {
		const bool enabled = controller_.mainActive(Main::Backtrack);
		if (backtrackToggle_->isChecked() != enabled) {
			backtrackToggle_->setChecked(enabled);
			if (!enabled) {
				backtrackSave_->setText(QString());
			}
		} else if (enabled) {
			backtrackSave_->setText(model::elapsedLabel(controller_.mainStartTime(Main::Backtrack).msecsTo(now)));
		}
		if (backtrackCheck_->isChecked() != enabled) {
			backtrackCheck_->setChecked(enabled);
		}
		if (backtrackSave_->isChecked() != enabled) {
			backtrackSave_->setChecked(enabled);
		}
	}
	follow(shown.virtualCam, Main::VirtualCam, virtualCamButton_);
	for (auto row : rows_) {
		row->checkActive();
	}
	updateGroupStatus();
}

void OutputDock::StartAll(bool streamOnly, bool recordOnly)
{
	if (controller_.mainShown().stream && !recordOnly && controller_.warnBeforeStartingStream() && isVisible()) {
		if (QMessageBox::question(this, obsText("ConfirmStart.Title"), obsText("ConfirmStart.Text"),
					  QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::No) {
			return;
		}
	}
	controller_.startAll(streamOnly, recordOnly);
}

void OutputDock::StopAll(bool streamOnly, bool recordOnly)
{
	const auto shown = controller_.mainShown();
	if (controller_.warnBeforeStoppingStream() && shown.stream && !recordOnly && controller_.mainActive(Main::Stream) &&
	    isVisible()) {
		if (QMessageBox::question(this, obsText("ConfirmStop.Title"), obsText("ConfirmStop.Text"),
					  QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::No) {
			return;
		}
	} else if (controller_.warnBeforeStoppingRecord() && shown.record && !streamOnly &&
		   controller_.mainActive(Main::Record) && isVisible()) {
		if (QMessageBox::question(this, obsText("ConfirmStopRecord.Title"), obsText("ConfirmStopRecord.Text"),
					  QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::No) {
			return;
		}
	}
	controller_.stopAll(streamOnly, recordOnly);
}

void OutputDock::StartGroup(const QString &group)
{
	controller_.startGroup(group);
}

void OutputDock::StopGroup(const QString &group)
{
	controller_.stopGroup(group);
}

} // namespace fiji::view
