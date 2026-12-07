#include "reaction-dock.hpp"

#include "../controller/command-dispatcher.hpp"
#include "../model/reaction-profile.hpp"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QVBoxLayout>

namespace fiji::view {

namespace {

QDoubleSpinBox *decimal(double low, double high, double step, int decimals = 2)
{
	auto box = new QDoubleSpinBox;
	box->setRange(low, high);
	box->setSingleStep(step);
	box->setDecimals(decimals);
	return box;
}

QSpinBox *whole(int low, int high, const QString &suffix = {})
{
	auto box = new QSpinBox;
	box->setRange(low, high);
	box->setSuffix(suffix);
	return box;
}

} // namespace

ReactionDock::ReactionDock(model::ReactionProfiles &profiles, controller::CommandDispatcher &dispatcher, Texts texts,
			   AudioSources audioSources, QWidget *parent)
	: QFrame(parent),
	  profiles_(profiles),
	  dispatcher_(dispatcher),
	  texts_(std::move(texts)),
	  audioSources_(std::move(audioSources))
{
	auto outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);

	auto top = new QHBoxLayout;
	list_ = new QComboBox;
	list_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	auto add = new QPushButton(texts_("ReactiveDock.New"));
	auto remove = new QPushButton(texts_("ReactiveDock.Delete"));
	top->addWidget(list_);
	top->addWidget(add);
	top->addWidget(remove);
	outer->addLayout(top);

	auto scroll = new QScrollArea;
	scroll->setWidgetResizable(true);
	outer->addWidget(scroll, 1);
	form_ = new QWidget;
	scroll->setWidget(form_);
	auto form = new QVBoxLayout(form_);

	auto basics = new QFormLayout;
	name_ = new QLineEdit;
	source_ = new QComboBox;
	source_->setEditable(true); // an audio source that does not exist yet can still be typed in
	useLoud_ = new QCheckBox(texts_("ReactiveDock.UseLoud"));
	basics->addRow(texts_("ReactiveDock.Name"), name_);
	basics->addRow(texts_("ReactiveDock.Source"), source_);
	basics->addRow(QString(), useLoud_);
	form->addLayout(basics);

	form->addWidget(buildPose(texts_("ReactiveDock.Idle"), idle_));
	form->addWidget(buildPose(texts_("ReactiveDock.Talking"), talking_));
	form->addWidget(buildPose(texts_("ReactiveDock.Loud"), loud_));

	auto bounce = new QGroupBox(texts_("ReactiveDock.Bounce"));
	auto bounceForm = new QFormLayout(bounce);
	bounceOn_ = new QCheckBox(texts_("ReactiveDock.Enabled"));
	bounceStrength_ = decimal(0, 2, 0.1);
	bounceHeight_ = whole(0, 1000, QStringLiteral(" px"));
	bounceSmoothing_ = decimal(0, 1, 0.05);
	bounceForm->addRow(bounceOn_);
	bounceForm->addRow(texts_("ReactiveDock.Strength"), bounceStrength_);
	bounceForm->addRow(texts_("ReactiveDock.MaxHeight"), bounceHeight_);
	bounceForm->addRow(texts_("ReactiveDock.Smoothing"), bounceSmoothing_);
	form->addWidget(bounce);

	auto glow = new QGroupBox(texts_("ReactiveDock.Glow"));
	auto glowForm = new QFormLayout(glow);
	glowOn_ = new QCheckBox(texts_("ReactiveDock.Enabled"));
	glowStrength_ = decimal(0, 2, 0.1);
	glowColor_ = new QLineEdit;
	auto pick = new QPushButton(texts_("ReactiveDock.Pick"));
	auto colorRow = new QHBoxLayout;
	colorRow->addWidget(glowColor_, 1);
	colorRow->addWidget(pick);
	glowForm->addRow(glowOn_);
	glowForm->addRow(texts_("ReactiveDock.Strength"), glowStrength_);
	glowForm->addRow(texts_("ReactiveDock.Color"), colorRow);
	form->addWidget(glow);
	connect(pick, &QPushButton::clicked, this, [this] {
		const QColor chosen = QColorDialog::getColor(QColor(glowColor_->text()), this);
		if (chosen.isValid()) {
			glowColor_->setText(chosen.name());
		}
	});

	auto levels = new QGroupBox(texts_("ReactiveDock.Levels"));
	auto levelsForm = new QFormLayout(levels);
	talk_ = decimal(0, 1, 0.01);
	loudLevel_ = decimal(0, 1, 0.01);
	hysteresis_ = decimal(0, 0.5, 0.01);
	hold_ = whole(0, 5000, QStringLiteral(" ms"));
	levelsForm->addRow(texts_("ReactiveDock.TalkLevel"), talk_);
	levelsForm->addRow(texts_("ReactiveDock.LoudLevel"), loudLevel_);
	levelsForm->addRow(texts_("ReactiveDock.Hysteresis"), hysteresis_);
	levelsForm->addRow(texts_("ReactiveDock.Hold"), hold_);
	form->addWidget(levels);

	auto tryRow = new QHBoxLayout;
	const struct {
		const char *key;
		const char *state;
	} tries[] = {{"ReactiveDock.Idle", "idle"}, {"ReactiveDock.Talking", "talking"}, {"ReactiveDock.Loud", "loud"},
		     {"ReactiveDock.Voice", ""}};
	for (const auto &item : tries) {
		auto button = new QPushButton(texts_(item.key));
		const QString state = QString::fromLatin1(item.state);
		connect(button, &QPushButton::clicked, this, [this, state] { preview(state); });
		tryRow->addWidget(button);
	}
	auto tryBox = new QGroupBox(texts_("ReactiveDock.Try"));
	tryBox->setLayout(tryRow);
	form->addWidget(tryBox);
	form->addStretch(1);

	status_ = new QLabel;
	status_->setObjectName(QStringLiteral("reactionStatus"));
	status_->setWordWrap(true);
	status_->hide();
	outer->addWidget(status_);
	auto save = new QPushButton(texts_("ReactiveDock.Save"));
	outer->addWidget(save);

	connect(save, &QPushButton::clicked, this, &ReactionDock::saveCurrent);
	connect(remove, &QPushButton::clicked, this, &ReactionDock::deleteCurrent);
	connect(add, &QPushButton::clicked, this, [this] {
		if (exiting_) {
			return;
		}
		model::ReactionProfile fresh;
		fresh.name = texts_("ReactiveDock.NewName");
		const auto result = dispatcher_.call({QStringLiteral("reaction.save"),
						      QJsonObject{{QStringLiteral("profile"), fresh.toJson()}},
						      controller::CommandSource::Ui,
						      {}});
		// a profile whose file could not be written still exists until OBS closes: select it either way
		const QString created =
			result.result.value(QStringLiteral("profile")).toObject().value(QStringLiteral("id")).toString();
		if (!created.isEmpty()) {
			rebuildList(created);
		}
		report(result);
	});
	connect(list_, &QComboBox::activated, this, [this](int index) { showProfile(list_->itemData(index).toString()); });
	connect(&profiles_, &model::ReactionProfiles::profilesChanged, this, [this] { rebuildList(currentId_); });

	rebuildList(QString());
}

void ReactionDock::hideEvent(QHideEvent *event)
{
	preview(QString()); // hand every avatar of the profile back to the voice
	QFrame::hideEvent(event);
}

void ReactionDock::exiting()
{
	preview(QString());
	exiting_ = true;
	profiles_.disconnect(this);
	setEnabled(false);
}

QWidget *ReactionDock::buildPose(const QString &title, PoseEditor &editor)
{
	auto box = new QGroupBox(title);
	auto layout = new QFormLayout(box);
	editor.image = new QLineEdit;
	editor.image->setPlaceholderText(texts_("ReactiveDock.ImageHint"));
	auto browse = new QPushButton(texts_("ReactiveDock.Browse"));
	auto row = new QHBoxLayout;
	row->addWidget(editor.image, 1);
	row->addWidget(browse);
	editor.x = whole(-4000, 4000, QStringLiteral(" px"));
	editor.y = whole(-4000, 4000, QStringLiteral(" px"));
	editor.scale = decimal(0.05, 10, 0.05);
	editor.loop = new QCheckBox(texts_("ReactiveDock.Loop"));
	layout->addRow(texts_("ReactiveDock.Image"), row);
	layout->addRow(QStringLiteral("X"), editor.x);
	layout->addRow(QStringLiteral("Y"), editor.y);
	layout->addRow(texts_("ReactiveDock.Scale"), editor.scale);
	layout->addRow(editor.loop);
	QLineEdit *path = editor.image;
	connect(browse, &QPushButton::clicked, this, [this, path] {
		const QString file = QFileDialog::getOpenFileName(
			this, texts_("ReactiveDock.Image"), path->text(),
			texts_("ReactiveDock.ImageFilter"));
		if (!file.isEmpty()) {
			path->setText(file);
		}
	});
	return box;
}

void ReactionDock::setEditable(bool on)
{
	form_->setEnabled(on);
}

void ReactionDock::rebuildList(const QString &select)
{
	list_->blockSignals(true);
	list_->clear();
	for (const auto &profile : profiles_.profiles()) {
		list_->addItem(profile.name, profile.id);
	}
	list_->blockSignals(false);
	QString id = select;
	if (!profiles_.find(id) && !profiles_.profiles().isEmpty()) {
		id = profiles_.profiles().first().id;
	}
	showProfile(id);
}

void ReactionDock::showProfile(const QString &id)
{
	model::ReactionProfile profile;
	if (!profiles_.find(id, &profile)) {
		currentId_.clear();
		setEditable(false);
		return;
	}
	if (currentId_ != id) {
		preview(QString()); // leaving a profile: its pinned preview ends
	}
	currentId_ = id;
	const int index = list_->findData(id);
	if (index >= 0) {
		list_->setCurrentIndex(index);
	}
	setEditable(true);
	fill(profile);
}

void ReactionDock::fill(const model::ReactionProfile &p)
{
	name_->setText(p.name);
	source_->clear();
	source_->addItems(audioSources_());
	source_->setCurrentText(p.audioSource);
	useLoud_->setChecked(p.useLoud);
	const auto pose = [](PoseEditor &e, const model::ReactionPose &v) {
		e.image->setText(v.image);
		e.x->setValue(static_cast<int>(v.x));
		e.y->setValue(static_cast<int>(v.y));
		e.scale->setValue(v.scale);
		e.loop->setChecked(v.loop);
	};
	pose(idle_, p.idle);
	pose(talking_, p.talking);
	pose(loud_, p.loud);
	bounceOn_->setChecked(p.bounce.enabled);
	bounceStrength_->setValue(p.bounce.strength);
	bounceHeight_->setValue(static_cast<int>(p.bounce.maxHeight));
	bounceSmoothing_->setValue(p.bounce.smoothing);
	glowOn_->setChecked(p.glow.enabled);
	glowStrength_->setValue(p.glow.strength);
	glowColor_->setText(p.glow.color);
	talk_->setValue(p.thresholds.talk);
	loudLevel_->setValue(p.thresholds.loud);
	hysteresis_->setValue(p.thresholds.hysteresis);
	hold_->setValue(p.thresholds.holdMs);
}

model::ReactionProfile ReactionDock::collect() const
{
	model::ReactionProfile p;
	p.id = currentId_;
	p.name = name_->text();
	p.audioSource = source_->currentText();
	p.useLoud = useLoud_->isChecked();
	const auto pose = [](const PoseEditor &e) {
		model::ReactionPose v;
		v.image = e.image->text().trimmed();
		v.x = e.x->value();
		v.y = e.y->value();
		v.scale = e.scale->value();
		v.loop = e.loop->isChecked();
		return v;
	};
	p.idle = pose(idle_);
	p.talking = pose(talking_);
	p.loud = pose(loud_);
	p.bounce.enabled = bounceOn_->isChecked();
	p.bounce.strength = bounceStrength_->value();
	p.bounce.maxHeight = bounceHeight_->value();
	p.bounce.smoothing = bounceSmoothing_->value();
	p.glow.enabled = glowOn_->isChecked();
	p.glow.strength = glowStrength_->value();
	p.glow.color = glowColor_->text().trimmed();
	p.thresholds.talk = talk_->value();
	p.thresholds.loud = loudLevel_->value();
	p.thresholds.hysteresis = hysteresis_->value();
	p.thresholds.holdMs = hold_->value();
	return p;
}

void ReactionDock::report(const controller::CommandResult &result)
{
	if (result.ok) {
		status_->clear();
		status_->hide();
		return;
	}
	// OBS_ERROR is a save the disk refused; anything else is the controller's own message
	status_->setText(result.code == QLatin1String("OBS_ERROR") ? texts_("ReactiveDock.SaveFailed") : result.message);
	status_->show();
}

void ReactionDock::saveCurrent()
{
	if (exiting_ || currentId_.isEmpty()) {
		return;
	}
	report(dispatcher_.call({QStringLiteral("reaction.save"),
				 QJsonObject{{QStringLiteral("profile"), collect().toJson()}}, controller::CommandSource::Ui,
				 {}}));
}

void ReactionDock::deleteCurrent()
{
	if (exiting_ || currentId_.isEmpty()) {
		return;
	}
	report(dispatcher_.call({QStringLiteral("reaction.delete"), QJsonObject{{QStringLiteral("id"), currentId_}},
				 controller::CommandSource::Ui, {}}));
}

void ReactionDock::preview(const QString &state)
{
	if (exiting_ || currentId_.isEmpty()) {
		return;
	}
	dispatcher_.call({QStringLiteral("reaction.preview"),
			  QJsonObject{{QStringLiteral("id"), currentId_}, {QStringLiteral("state"), state}},
			  controller::CommandSource::Ui, {}});
}

} // namespace fiji::view
