#include "output-widget.hpp"

#include "../controller/outputs-controller.hpp"
#include "../model/output-info.hpp"
#include "icons.hpp"
#include "name-dialog.hpp"
#include "text.hpp"

#include <QCheckBox>
#include <QContextMenuEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>

namespace fiji::view {

namespace {
const int kPlatformIconSize = 36;
} // namespace

OutputWidget::OutputWidget(controller::OutputsController &controller, const QString &name, QWidget *parent)
	: QFrame(parent),
	  controller_(controller),
	  name_(name)
{
	setObjectName(name);
	const auto info = controller_.info(name);
	type_ = info.type;

	auto row = new QHBoxLayout;
	row->setContentsMargins(5, 0, 5, 0);
	row->setSpacing(0);

	button_ = new QPushButton;
	button_->setMinimumHeight(30);
	button_->setObjectName(QStringLiteral("canvasOutput"));

	if (type_ == QStringLiteral("stream")) {
		auto platform = new QLabel;
		platform->setPixmap(platformIcon(info.server).pixmap(kPlatformIconSize, kPlatformIconSize));
		row->addWidget(platform);
	}
	row->addWidget(new QLabel(name), 1);

	if (type_ == QStringLiteral("record")) {
		button_->setIcon(twoStateIcon(":/fiji/media/recording.svg", ":/fiji/media/record.svg"));
		button_->setToolTip(moduleText("Record"));
	} else if (type_ == QStringLiteral("backtrack")) {
		button_->setStyleSheet(QStringLiteral(
			"QPushButton{ border-top-right-radius: 0; border-bottom-right-radius: 0; width: 32px; padding-left: 0px; padding-right: 0px;}"));
		auto replayEnable = new QCheckBox;
		auto inner = new QHBoxLayout;
		button_->setLayout(inner);
		inner->addWidget(replayEnable);
		button_->setToolTip(moduleText("Backtrack"));
		connect(replayEnable, &QCheckBox::toggled, this, [this, replayEnable] {
			if (replayEnable->isChecked() != button_->isChecked()) {
				button_->click();
			}
		});
		extra_ = new QPushButton;
		extra_->setCheckable(true);
		extra_->setIcon(twoStateIcon(":/fiji/media/backtrack_on.svg", ":/fiji/media/backtrack_off.svg"));
		extra_->setStyleSheet(QStringLiteral(
			"QPushButton{min-width: 32px; padding-left: 0px; padding-right: 0px; border-top-left-radius: 0; border-bottom-left-radius: 0;}"));
		extra_->setToolTip(moduleText("SaveBacktrack"));
		connect(extra_, &QPushButton::clicked, this, [this] { controller_.saveReplay(name_); });
		connect(button_, &QPushButton::toggled, this, [this, replayEnable] {
			const bool enabled = button_->isChecked();
			replayEnable->setChecked(enabled);
			extra_->setChecked(enabled);
		});
	} else if (type_ == QStringLiteral("virtual_cam")) {
		button_->setIcon(twoStateIcon(":/fiji/media/virtual_cam_on.svg", ":/fiji/media/virtual_cam_off.svg"));
		button_->setToolTip(moduleText("VirtualCamera"));
	} else if (type_ == QStringLiteral("ffmpeg")) {
		button_->setIcon(twoStateIcon(":/fiji/media/ffmpeg_on.svg", ":/fiji/media/ffmpeg_off.svg"));
		button_->setToolTip(moduleText("Ffmpeg"));
	} else {
		button_->setIcon(twoStateIcon(":/fiji/media/streaming.svg", ":/fiji/media/stream.svg"));
		button_->setToolTip(moduleText("Stream"));
	}
	button_->setCheckable(true);
	button_->setChecked(false);
	connect(button_, &QPushButton::clicked, this, &OutputWidget::clicked);

	setProperty("class", "output-frame");
	canvas_ = new QLabel;
	refresh();
	row->addWidget(canvas_, 1);
	if (extra_) {
		auto pair = new QHBoxLayout;
		pair->setContentsMargins(0, 0, 0, 0);
		pair->setSpacing(0);
		pair->addWidget(button_);
		pair->addWidget(extra_);
		row->addLayout(pair);
	} else {
		row->addWidget(button_);
	}
	setLayout(row);

	connect(&timer_, &QTimer::timeout, this, [this] {
		const auto start = controller_.startTime(name_);
		(extra_ ? extra_ : button_)->setText(model::elapsedLabel(start.msecsTo(QDateTime::currentDateTime())));
	});
}

void OutputWidget::refresh()
{
	const auto info = controller_.info(name_);
	canvas_->setText(model::canvasLabel(info, moduleText("MainCanvas")));
	if (info.canvasColor >= 0) {
		const QColor c(int(info.canvasColor & 0xff), int((info.canvasColor >> 8) & 0xff), int((info.canvasColor >> 16) & 0xff));
		setStyleSheet(QStringLiteral(".output-frame { border: 2px solid %1;}").arg(c.name(QColor::HexRgb)));
	}
}

// Starts it from the dock (automated: from a hotkey or a group, so no questions and no warnings).
bool OutputWidget::start(bool automated)
{
	if (!automated && type_ == QStringLiteral("stream") && controller_.warnBeforeStartingStream() && isVisible()) {
		if (QMessageBox::question(this, obsText("ConfirmStart.Title"), obsText("ConfirmStart.Text"),
					  QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::No) {
			return false;
		}
	}
	if (controller_.start(name_)) {
		return true;
	}
	const QString problem = controller_.problem(name_);
	if (problem == QStringLiteral("VirtualCamBusy")) {
		button_->setChecked(false); // OBS's own virtual camera is on
	} else if (!automated && !problem.isEmpty()) {
		const auto text = moduleText(problem.toUtf8().constData());
		QMessageBox::warning(this, text, text);
	}
	return false;
}

void OutputWidget::clicked()
{
	if (button_->isChecked()) {
		if (!start(false)) {
			button_->setChecked(false);
		}
		return;
	}
	bool stop = true;
	if (type_ == QStringLiteral("stream") && controller_.warnBeforeStoppingStream() && isVisible()) {
		stop = QMessageBox::question(this, obsText("ConfirmStop.Title"), obsText("ConfirmStop.Text"),
					     QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
	}
	if (stop) {
		controller_.stop(name_);
	} else {
		button_->setChecked(true);
	}
}

void OutputWidget::press()
{
	button_->click();
}

void OutputWidget::checkActive()
{
	const bool active = controller_.active(name_);
	if (button_->isChecked() != active) {
		button_->setChecked(active);
	}
	if (timer_.isActive() != active) {
		if (active) {
			timer_.start(500);
		} else {
			timer_.stop();
			(extra_ ? extra_ : button_)->setText(QString());
		}
	}
}

// Right-click an output to put it in a group; groups start and stop together from the Outputs dock.
void OutputWidget::contextMenuEvent(QContextMenuEvent *event)
{
	QMenu menu(this);
	auto groupMenu = menu.addMenu(moduleText("OutputGroup"));
	const auto current = controller_.info(name_).group;
	auto setGroup = [this](const QString &group) {
		controller_.setGroup(name_, group);
		emit groupsChanged();
	};
	auto a = groupMenu->addAction(moduleText("OutputGroupNone"), [setGroup] { setGroup(QString()); });
	a->setCheckable(true);
	a->setChecked(current.isEmpty());
	for (const auto &group : controller_.groups()) {
		a = groupMenu->addAction(group, [setGroup, group] { setGroup(group); });
		a->setCheckable(true);
		a->setChecked(group == current);
	}
	groupMenu->addSeparator();
	groupMenu->addAction(moduleText("OutputGroupNew"), [this, setGroup] {
		std::string name;
		if (NameDialog::AskForName(this, moduleText("OutputGroupName"), name) && !name.empty()) {
			setGroup(QString::fromUtf8(name.c_str()).trimmed());
		}
	});
	menu.exec(event->globalPos());
}

} // namespace fiji::view
