#include "canvas-clone-dock.hpp"
#include "../controller/clone-controller.hpp"
#include "canvas-dock.hpp"
#include "color.hpp"
#include "icons.hpp"
#include "projector.hpp"
#include "text.hpp"
#include "widgets/switching-splitter.hpp"

#include <QBoxLayout>
#include <QComboBox>
#include <QGroupBox>
#include <QGuiApplication>
#include <QLabel>
#include <QMenu>
#include <QScreen>
#include <QScrollArea>
#include <QStyle>

using fiji::view::moduleText;
using fiji::view::obsText;

std::list<CanvasCloneDock *> canvas_clone_docks;

static bool positionValid(QRect rect)
{
	for (QScreen *screen : QGuiApplication::screens()) {
		if (screen->availableGeometry().intersects(rect)) {
			return true;
		}
	}
	return false;
}

CanvasCloneDock::CanvasCloneDock(fiji::controller::CloneController *clone_, QWidget *preview_, QWidget *parent)
	: QFrame(parent),
	  clone(clone_),
	  preview(preview_)
{
	clone->setParent(this);
	canvas_split = new SwitchingSplitter;
	canvas_split->setContentsMargins(0, 0, 0, 0);
	auto c = color_from_int(clone->color());
	setStyleSheet(QString("QFrame{border: 2px solid %1;}").arg(c.name(QColor::HexRgb)));
	auto l = new QBoxLayout(QBoxLayout::TopToBottom, this);
	l->setContentsMargins(0, 0, 0, 0);
	setLayout(l);
	l->addWidget(canvas_split);
	canvas_split->setOrientation(Qt::Vertical);
	preview->setParent(this);
	canvas_split->addWidget(preview);

	auto replaceGroup = new QGroupBox(moduleText("Replace"));
	replaceGroup->setObjectName(QStringLiteral("replaceGroup"));
	replaceGroup->setContentsMargins(0, 0, 0, 0);
	auto scroll = new QScrollArea;
	auto replaceWidget = new QFrame;
	replaceWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	scroll->setWidget(replaceWidget);
	scroll->setWidgetResizable(true);
	scroll->setLineWidth(0);
	scroll->setFrameShape(QFrame::NoFrame);
	replaceGroup->setLayout(new QBoxLayout(QBoxLayout::TopToBottom));
	replaceGroup->layout()->setContentsMargins(0, 0, 0, 0);
	replaceGroup->layout()->addWidget(scroll);
	auto replaceGroupLayout = new QGridLayout();
	replaceGroupLayout->setContentsMargins(0, 0, 0, 0);
	replaceGroupLayout->setSpacing(0);
	replaceWidget->setLayout(replaceGroupLayout);
	replaceGroupLayout->addWidget(new QLabel(moduleText("CanvasCloneReplace")), 0, 0);
	replaceGroupLayout->addWidget(new QLabel(moduleText("CanvasCloneReplacement")), 0, 1);
	for (int i = 0; i < clone->replacementCount(); i++) {
		auto sourceCombo = new QComboBox;
		sourceCombo->setEditable(true);
		sourceCombo->insertItem(0, "");
		connect(sourceCombo, &QComboBox::editTextChanged, this,
			[this, sourceCombo, i] { clone->setReplacement(i, false, sourceCombo->currentText().trimmed()); });
		auto replaceCombo = new QComboBox;
		replaceCombo->setEditable(true);
		replaceCombo->insertItem(0, "");
		connect(replaceCombo, &QComboBox::editTextChanged, this,
			[this, replaceCombo, i] { clone->setReplacement(i, true, replaceCombo->currentText().trimmed()); });
		replaceGroupLayout->addWidget(sourceCombo, i + 1, 0);
		replaceGroupLayout->addWidget(replaceCombo, i + 1, 1);
		replaceCombos.push_back(std::make_pair(sourceCombo, replaceCombo));
	}
	FillCombos();
	canvas_split->addWidget(replaceGroup);

	preview->setObjectName(QStringLiteral("preview"));
	preview->setMinimumSize(QSize(24, 24));
	QSizePolicy sizePolicy1(QSizePolicy::Expanding, QSizePolicy::Expanding);
	sizePolicy1.setHorizontalStretch(0);
	sizePolicy1.setVerticalStretch(0);
	sizePolicy1.setHeightForWidth(preview->sizePolicy().hasHeightForWidth());
	preview->setSizePolicy(sizePolicy1);
	preview->show();
	preview->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(preview, &QWidget::customContextMenuRequested, this, [this] {
		QMenu menu(this);
		auto projectorMenu = menu.addMenu(obsText("Projector.Open.Preview"));
		fiji::view::Projector::AddMonitorMenu(projectorMenu, this, SLOT(OpenPreviewProjector()));
		projectorMenu->addSeparator();
		projectorMenu->addAction(obsText("Projector.Window"), [this] { OpenProjector(-1); });
		menu.addAction(fiji::view::imageIcon(), obsText("Screenshot"), this, [this] { clone->screenshot(); });
		menu.exec(QCursor::pos());
	});

	connect(clone, &fiji::controller::CloneController::sourceAdded, this, [this](const QString &name, const QString &uuid) {
		int index = 0;
		auto combo = replaceCombos[0].first;
		while (index < combo->count() && combo->itemText(index).compare(name, Qt::CaseInsensitive) < 0) {
			index++;
		}
		for (auto &pair : replaceCombos) {
			pair.first->insertItem(index, name, uuid);
			pair.second->insertItem(index, name, uuid);
		}
	});
	connect(clone, &fiji::controller::CloneController::sourceRemoved, this, [this](const QString &name) {
		for (auto &pair : replaceCombos) {
			int index = pair.first->findText(name, Qt::MatchFixedString);
			if (index >= 0) {
				pair.first->removeItem(index);
			}
			index = pair.second->findText(name, Qt::MatchFixedString);
			if (index >= 0) {
				pair.second->removeItem(index);
			}
		}
	});
	connect(clone, &fiji::controller::CloneController::replacementsChanged, this, &CanvasCloneDock::ShowReplacements);
	ShowReplacements();
	LoadMode(CanvasDock::CurrentMode());

	for (const auto &saved : clone->savedProjectors()) {
		auto projector = fiji::view::Projector::Open(clone->uuid(), QString(), saved.monitor,
							     [this](fiji::view::Projector *p) { DeleteProjector(p); });
		if (!projector) {
			continue;
		}
		if (!saved.geometry.isEmpty() && saved.monitor < 0) {
			projector->restoreGeometry(saved.geometry);
			if (!positionValid(projector->normalGeometry())) {
				QRect rect = QGuiApplication::primaryScreen()->geometry();
				projector->setGeometry(QStyle::alignedRect(Qt::LeftToRight, Qt::AlignCenter, size(), rect));
			}
			if (saved.alwaysOnTopOverridden) {
				projector->SetIsAlwaysOnTop(saved.alwaysOnTop, true);
			}
		}
		projectors.emplace_back(projector);
	}
}

CanvasCloneDock::~CanvasCloneDock()
{
	for (auto projector : projectors) {
		delete projector;
	}
	canvas_clone_docks.remove(this);
	delete preview; // it draws the clone engine: before the engine goes with the controller
}

obs_canvas *CanvasCloneDock::GetCanvas() const
{
	return clone->canvas();
}

void CanvasCloneDock::UpdateSettings(obs_data *settings)
{
	clone->updateSettings(settings);
	auto c = color_from_int(clone->color());
	setStyleSheet(QString("QFrame{border: 2px solid %1;}").arg(c.name(QColor::HexRgb)));
}

uint32_t CanvasCloneDock::GetCanvasWidth()
{
	return clone->width();
}

uint32_t CanvasCloneDock::GetCanvasHeight()
{
	return clone->height();
}

void CanvasCloneDock::FillCombos()
{
	const auto choices = clone->sourceChoices();
	for (auto &pair : replaceCombos) {
		for (const auto &c : choices) {
			pair.first->addItem(c.name, c.uuid);
			pair.second->addItem(c.name, c.uuid);
		}
	}
}

void CanvasCloneDock::ShowReplacements()
{
	const auto replacements = clone->replacements();
	for (size_t i = 0; i < replaceCombos.size() && int(i) < replacements.size(); i++) {
		auto &pair = replaceCombos[i];
		const bool b1 = pair.first->blockSignals(true);
		const bool b2 = pair.second->blockSignals(true);
		if (replacements[int(i)].first.isEmpty()) {
			pair.first->setCurrentIndex(0);
		} else {
			pair.first->setCurrentText(replacements[int(i)].first);
		}
		if (replacements[int(i)].second.isEmpty()) {
			pair.second->setCurrentIndex(0);
		} else {
			pair.second->setCurrentText(replacements[int(i)].second);
		}
		pair.first->blockSignals(b1);
		pair.second->blockSignals(b2);
	}
}

void CanvasCloneDock::SaveSettings(bool closing, QString mode)
{
	if (closing) {
		return;
	}
	QVector<fiji::model::SavedProjector> saved;
	for (auto projector : projectors) {
		fiji::model::SavedProjector s;
		s.monitor = projector->GetMonitor();
		s.geometry = projector->saveGeometry();
		s.alwaysOnTop = projector->IsAlwaysOnTop();
		s.alwaysOnTopOverridden = projector->IsAlwaysOnTopOverridden();
		saved.append(s);
	}
	clone->setSavedProjectors(saved);
	if (mode.isEmpty()) {
		mode = CanvasDock::CurrentMode();
	}
	const QString suffix = mode.isEmpty() ? QString() : QStringLiteral("_") + mode;
	clone->setStoredString(QStringLiteral("canvas_split") + suffix, QString::fromLatin1(canvas_split->saveState().toBase64()));
	clone->setStoredBool(QStringLiteral("canvas_split_automatic") + suffix, canvas_split->automaticSwitching);
	clone->setStoredBool(QStringLiteral("canvas_split_horizontal") + suffix, canvas_split->orientation() == Qt::Horizontal);
	clone->setStoredString(QStringLiteral("canvas_split_order") + suffix, canvas_split->savePanelOrder());
}

void CanvasCloneDock::LoadMode(QString mode)
{
	canvas_split->blockSignals(true);
	QString state = clone->storedString(QStringLiteral("canvas_split_") + mode);
	if (state.isEmpty()) {
		state = clone->storedString(QStringLiteral("canvas_split_") + mode.toLower());
	}
	canvas_split->automaticSwitching = clone->storedBool(QStringLiteral("canvas_split_automatic_") + mode, true);
	canvas_split->setOrientation(clone->storedBool(QStringLiteral("canvas_split_horizontal_") + mode, false) ? Qt::Horizontal
														  : Qt::Vertical);
	const QString order = clone->storedString(QStringLiteral("canvas_split_order_") + mode);
	if (!order.isEmpty()) {
		canvas_split->restorePanelOrder(order);
	}
	if (!state.isEmpty()) {
		canvas_split->restoreState(QByteArray::fromBase64(state.toLatin1()));
	}
	canvas_split->blockSignals(false);
}

void CanvasCloneDock::DeleteProjector(fiji::view::Projector *projector)
{
	for (size_t i = 0; i < projectors.size(); i++) {
		if (projectors[i] == projector) {
			projectors[i]->deleteLater();
			projectors.erase(projectors.begin() + long(i));
			break;
		}
	}
}

fiji::view::Projector *CanvasCloneDock::OpenProjector(int monitor)
{
	/* seriously?  10 monitors? */
	if (monitor > 9 || monitor > QGuiApplication::screens().size() - 1) {
		return nullptr;
	}
	if (fiji::view::Projector::CloseExisting() && monitor > -1) {
		for (size_t i = projectors.size(); i > 0; i--) {
			if (projectors[i - 1]->GetMonitor() == monitor) {
				DeleteProjector(projectors[i - 1]);
			}
		}
	}
	auto projector = fiji::view::Projector::Open(clone->uuid(), QString(), monitor,
						     [this](fiji::view::Projector *p) { DeleteProjector(p); });
	if (projector) {
		projectors.emplace_back(projector);
	}
	return projector;
}

void CanvasCloneDock::OpenPreviewProjector()
{
	OpenProjector(sender()->property("monitor").toInt());
}

void CanvasCloneDock::reset_live_state()
{
	canvas_split->setSizes({1, 0});
}

void CanvasCloneDock::reset_build_state()
{
	auto w = width();
	auto h = height();
	if (w > h) {
		canvas_split->setSizes({w * 2 / 3, w / 3});
	} else {
		canvas_split->setSizes({h * 2 / 3, h / 3});
	}
}

void CanvasCloneDock::SetPanelVisible(const QString &panel_name, bool visible)
{
	if (panel_name == "canvas") {
		auto canvas_sizes = canvas_split->sizes();
		if (canvas_sizes[0] == 0 && visible) {
			canvas_split->setSizes({1, canvas_sizes[1] > 0 ? 1 : 0});
		} else if (canvas_sizes[0] > 0 && !visible) {
			canvas_split->setSizes({0, 1});
		}
	} else if (panel_name == "sources") {
		auto canvas_sizes = canvas_split->sizes();
		if (canvas_sizes[1] == 0 && visible) {
			canvas_split->setSizes({canvas_sizes[0] > 0 ? 1 : 0, 1});
		} else if (canvas_sizes[1] > 0 && !visible) {
			canvas_split->setSizes({1, 0});
		}
	}
}
