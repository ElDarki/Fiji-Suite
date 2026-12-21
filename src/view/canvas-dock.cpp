#include "canvas-dock.hpp"
#include "../controller/canvas-controller.hpp"
#include "color.hpp"
#include "icons.hpp"
#include "item-menus.hpp"
#include "name-dialog.hpp"
#include "projector.hpp"
#include "source-tree.hpp"
#include "sources-panel.hpp"
#include "text.hpp"
#include "widgets/focus-scroll-spinbox.hpp"
#include "widgets/scene-list-widget-item.hpp"
#include "widgets/switching-splitter.hpp"

#include <QBoxLayout>
#include <QCheckBox>
#include <QComboBox>
#include <QDragEnterEvent>
#include <QFileInfo>
#include <QGroupBox>
#include <QGuiApplication>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QStyle>
#include <QToolBar>
#include <QWidgetAction>

#include <algorithm>

using fiji::controller::CanvasController;
using fiji::model::SceneItem;
using fiji::view::moduleText;
using fiji::view::obsText;

std::list<CanvasDock *> canvas_docks;

static std::function<QString()> &modeSource()
{
	static std::function<QString()> source;
	return source;
}

void CanvasDock::SetModeSource(std::function<QString()> mode)
{
	modeSource() = std::move(mode);
}

static QString currentMode()
{
	return modeSource() ? modeSource()() : QString();
}

QString CanvasDock::CurrentMode()
{
	return currentMode();
}

static bool WindowPositionValid(QRect rect)
{
	for (QScreen *screen : QGuiApplication::screens()) {
		if (screen->availableGeometry().intersects(rect)) {
			return true;
		}
	}
	return false;
}

CanvasDock::CanvasDock(CanvasController *canvas_, fiji::model::SceneItemsPort *items_, QWidget *preview_,
		       QWidget *programView_, QWidget *parent)
	: QFrame(parent),
	  canvas(canvas_),
	  items(items_),
	  preview(preview_),
	  programView(programView_)
{
	canvas->setParent(this);
	items->setParent(this);
	if (canvas->hasSettings()) {
		const auto c = color_from_int(canvas->color());
		setStyleSheet(QString::fromUtf8("#contextContainer { border: 2px solid %1}").arg(c.name(QColor::HexRgb)));
	}
	connect(canvas, &CanvasController::previewChanged, this, &CanvasDock::OnPreviewChanged);
	connect(canvas, &CanvasController::sceneAdded, this, &CanvasDock::OnSceneAdded);
	connect(canvas, &CanvasController::sceneRemoved, this, &CanvasDock::OnSceneRemoved);
	connect(canvas, &CanvasController::sceneRenamed, this, &CanvasDock::OnSceneRenamed);
	connect(canvas, &CanvasController::studioModeChanged, this, &CanvasDock::OnStudioModeChanged);
	connect(canvas, &CanvasController::linksChanged, this, &CanvasDock::UpdateLinkedScenes);
	connect(canvas, &CanvasController::reloaded, this, [this] {
		LoadMode(currentMode());
		LoadScenes();
		canvas->logScenes(SceneNames());
	});
	canvas->setSceneOrder([this] { return SceneNames(); });
	LoadUI();
}

CanvasDock::~CanvasDock()
{
	for (auto projector : projectors) {
		delete projector;
	}
	canvas_docks.remove(this);
	SaveSettings(true);
	// the preview draws the engine's editor state: it goes before the engine (a child, deleted after this)
	delete preview.data();
	delete programView;
}

fiji::obs::CanvasScenes &CanvasDock::Engine() const
{
	return canvas->engine();
}

obs_canvas *CanvasDock::GetCanvas() const
{
	return canvas->canvas();
}

bool CanvasDock::IsStudioMode() const
{
	return canvas->studioMode();
}

QString CanvasDock::GetProgramSceneName() const
{
	return canvas->programSceneName();
}

QString CanvasDock::GetPreviewSceneName() const
{
	return canvas->previewSceneName();
}

uint32_t CanvasDock::GetCanvasWidth()
{
	return canvas->width();
}

uint32_t CanvasDock::GetCanvasHeight()
{
	return canvas->height();
}

fiji::obs::TransitionSet *CanvasDock::GetTransitionSet()
{
	return canvas->engineTransitionSet();
}

void CanvasDock::UpdateSettings(obs_data *settings)
{
	canvas->updateEngineSettings(settings);
	const auto c = color_from_int(canvas->color());
	setStyleSheet(QString::fromUtf8("#contextContainer { border: 2px solid %1}").arg(c.name(QColor::HexRgb)));
}

QStringList CanvasDock::SceneNames() const
{
	QStringList names;
	if (sceneList) {
		for (int row = 0; row < sceneList->count(); row++) {
			names.append(sceneList->item(row)->text());
		}
	} else if (sceneCombo) {
		for (int row = 0; row < sceneCombo->count(); row++) {
			names.append(sceneCombo->itemText(row));
		}
	}
	return names;
}

void CanvasDock::LoadUI()
{
	setAcceptDrops(true);
	setObjectName(QStringLiteral("contextContainer"));
	setContentsMargins(0, 0, 0, 0);

	canvas_split = new SwitchingSplitter;
	canvas_split->setContentsMargins(0, 0, 0, 0);
	auto l = new QBoxLayout(QBoxLayout::TopToBottom, this);
	l->setContentsMargins(0, 0, 0, 0);
	setLayout(l);
	l->addWidget(canvas_split);
	canvas_split->setOrientation(Qt::Vertical);

	auto canvas_preview = new QWidget;
	canvas_preview->setObjectName(QStringLiteral("canvasPreview"));
	auto cwl = new QVBoxLayout;
	canvas_preview->setLayout(cwl);
	const bool fijiCanvas = canvas->hasSettings();
	if (!fijiCanvas) {
		BuildSceneCombo(cwl);
	}
	// The preview fills the dock. In studio mode a transition column and the program view sit beside it.
	if (fijiCanvas) {
		auto studioHeader = new QHBoxLayout;
		studioHeader->setContentsMargins(0, 0, 0, 0);
		studioHeader->addStretch(1);
		studioModeButton = new QPushButton(moduleText("StudioMode"));
		studioModeButton->setCheckable(true);
		connect(studioModeButton, &QPushButton::toggled, this, [this](bool checked) { SetStudioMode(checked); });
		studioHeader->addWidget(studioModeButton);
		cwl->addLayout(studioHeader);
	}
	auto studioLayout = new QHBoxLayout;
	studioLayout->setContentsMargins(0, 0, 0, 0);

	auto previewColumn = new QVBoxLayout;
	previewColumn->setContentsMargins(0, 0, 0, 0);
	previewLabel = new QLabel(moduleText("StudioModePreview"));
	previewLabel->setAlignment(Qt::AlignCenter);
	previewLabel->setVisible(false);
	previewColumn->addWidget(previewLabel);
	preview->setParent(this);
	previewColumn->addWidget(preview, 1);
	studioLayout->addLayout(previewColumn, 1);

	studioTransitionPanel = new QWidget;
	auto transitionColumn = new QVBoxLayout;
	transitionColumn->setContentsMargins(4, 0, 4, 0);
	auto transitionButton = new QPushButton(moduleText("StudioModeTransition"));
	connect(transitionButton, &QPushButton::clicked, this, [this] { TransitionToProgram(); });
	transitionColumn->addStretch(1);
	transitionColumn->addWidget(transitionButton);
	transitionColumn->addStretch(1);
	studioTransitionPanel->setLayout(transitionColumn);
	studioTransitionPanel->setVisible(false);
	studioLayout->addWidget(studioTransitionPanel);

	programPanel = new QWidget;
	auto programColumn = new QVBoxLayout;
	programColumn->setContentsMargins(0, 0, 0, 0);
	auto programLabel = new QLabel(moduleText("StudioModeProgram"));
	programLabel->setAlignment(Qt::AlignCenter);
	programColumn->addWidget(programLabel);
	programView->setParent(programPanel);
	programView->setObjectName(QStringLiteral("program"));
	programView->setMinimumSize(QSize(24, 24));
	programView->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	programColumn->addWidget(programView, 1);
	programPanel->setLayout(programColumn);
	programPanel->setVisible(false);
	studioLayout->addWidget(programPanel, 1);

	cwl->addLayout(studioLayout, 1);

	preview->setObjectName(QStringLiteral("preview"));
	preview->setMinimumSize(QSize(24, 24));
	QSizePolicy sizePolicy1(QSizePolicy::Expanding, QSizePolicy::Expanding);
	sizePolicy1.setHorizontalStretch(0);
	sizePolicy1.setVerticalStretch(0);
	sizePolicy1.setHeightForWidth(preview->sizePolicy().hasHeightForWidth());
	preview->setSizePolicy(sizePolicy1);
	preview->setMouseTracking(true);
	preview->setFocusPolicy(Qt::StrongFocus);
	preview->show();
	connect(preview, SIGNAL(contextMenuRequested()), this, SLOT(ShowPreviewMenu()));
	connect(preview, SIGNAL(deleteRequested()), this, SLOT(DeleteSelected()));

	previewDisabledWidget = new QFrame;
	auto lv = new QVBoxLayout;
	auto enablePreviewButton = new QPushButton(obsText("Basic.Main.PreviewConextMenu.Enable"));
	connect(enablePreviewButton, &QPushButton::clicked, this, [this] {
		if (canvas->suspended()) {
			SetSuspended(false);
		} else {
			SetPreviewDisabled(false);
		}
	});
	lv->addWidget(enablePreviewButton);
	previewDisabledWidget->setLayout(lv);
	previewDisabledWidget->setVisible(preview_disabled);
	cwl->addWidget(previewDisabledWidget);
	canvas_split->addWidget(canvas_preview);

	if (fijiCanvas) {
		panel_split = new SwitchingSplitter;
		panel_split->setObjectName(QStringLiteral("panelSplit"));
		panel_split->setContentsMargins(0, 0, 0, 0);
		auto scenesGroup = new QGroupBox(moduleText("Scenes"));
		BuildSceneList(scenesGroup);
		panel_split->addWidget(scenesGroup);
	}
	auto sourcesGroup = new QGroupBox(moduleText("Sources"));
	sourcesGroup->setObjectName(QStringLiteral("sourcesGroup"));
	sourcesGroup->setContentsMargins(0, 0, 0, 0);
	auto sourcesGroupLayout = new QVBoxLayout();
	sourcesGroupLayout->setContentsMargins(0, 0, 0, 0);
	sourcesGroup->setLayout(sourcesGroupLayout);
	sourcesPanel = new fiji::view::SourcesPanel(items, {false, this}, this);
	sourceList = sourcesPanel->tree();
	sourcesGroupLayout->addWidget(sourcesPanel);
	// the edited scene's sources
	connect(items, &fiji::model::SceneItemsPort::sceneChanged, sourceList, &SourceTree::RefreshItems);
	connect(items, &fiji::model::SceneItemsPort::itemAdded, this, [this](SceneItem item, bool select) {
		sourceList->Add(item);
		if (select)
			items->selectOnly(item);
	});
	connect(items, &fiji::model::SceneItemsPort::sceneReordered, this, [this] {
		if (!sourceList->IgnoreReorder())
			sourceList->ReorderItems();
	});
	connect(items, &fiji::model::SceneItemsPort::sceneRefreshed, this, [this] {
		if (!sourceList->IgnoreReorder())
			sourceList->RefreshItems();
	});

	if (fijiCanvas) {
		panel_split->addWidget(sourcesGroup);
		auto transitionsGroup = new QGroupBox(obsText("Basic.SceneTransitions"));
		BuildTransitions(transitionsGroup);
		panel_split->addWidget(transitionsGroup);
		panel_split->setCollapsible(0, false);
		canvas_split->addWidget(panel_split);
		LoadTransitions();
	} else {
		canvas_split->addWidget(sourcesGroup);
	}

	if (fijiCanvas) {
		LoadMode(currentMode());
		LoadScenes();
		canvas->logScenes(SceneNames());
		LoadProjectors();
		preview_disabled = canvas->storedBool(QStringLiteral("preview_disabled"), false) || canvas->suspended();
		SetStudioMode(canvas->storedBool(QStringLiteral("studio_mode"), false));
	}
	SetPreviewDisabled(preview_disabled);

	connect(canvas_split, &SwitchingSplitter::splitterMoved, this, [this] { SaveSettings(); });
	if (panel_split) {
		connect(panel_split, &SwitchingSplitter::splitterMoved, this, [this] { SaveSettings(); });
	}
}

void CanvasDock::SetPreviewDisabled(bool disabled)
{
	preview_disabled = disabled;
	QMetaObject::invokeMethod(preview, "setPreviewEnabled", Q_ARG(bool, !disabled));
	preview->setVisible(!disabled);
	previewDisabledWidget->setVisible(disabled);
}

// Suspend frees the canvas's render targets (its scenes stay); the preview stays off until it is resumed.
void CanvasDock::SetSuspended(bool on)
{
	QString problem;
	if (!canvas->setSuspended(on, &problem)) {
		const auto text = moduleText(problem.toUtf8().constData());
		QMessageBox::warning(this, text, text);
		return;
	}
	SetPreviewDisabled(on);
}

// ---- the components canvas's scene picker -----------------------------------------------------------------------
void CanvasDock::BuildSceneCombo(QVBoxLayout *cwl)
{
	auto canvas_combo_layout = new QHBoxLayout;
	sceneCombo = new QComboBox;
	connect(sceneCombo, &QComboBox::currentTextChanged, this, [this]() { SwitchScene(sceneCombo->currentText()); });
	canvas_combo_layout->addWidget(sceneCombo);

	auto addButton = new QPushButton;
	addButton->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);
	addButton->setIcon(QIcon(":/res/images/add.png"));
	addButton->setProperty("themeID", "addIconSmall");
	addButton->setProperty("class", "icon-plus");
	addButton->setProperty("toolButton", true);
	addButton->setFlat(false);
	connect(addButton, &QPushButton::clicked, this, [this] { AddScene("", true); });
	canvas_combo_layout->addWidget(addButton);

	auto removeButton = new QPushButton();
	removeButton->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);
	removeButton->setIcon(QIcon(":/res/images/list_remove.png"));
	removeButton->setProperty("themeID", "removeIconSmall");
	removeButton->setProperty("class", "icon-minus");
	removeButton->setProperty("toolButton", true);
	removeButton->setFlat(false);
	connect(removeButton, &QPushButton::clicked, this, [this] { RemoveScene(sceneCombo->currentText()); });
	canvas_combo_layout->addWidget(removeButton);

	auto propsButton = new QPushButton();
	propsButton->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);
	propsButton->setIcon(QIcon(":/settings/images/settings/general.svg"));
	propsButton->setProperty("themeID", "propertiesIconSmall");
	propsButton->setProperty("class", "icon-gear");
	propsButton->setProperty("toolButton", true);
	propsButton->setFlat(false);
	connect(propsButton, &QPushButton::clicked, this, [this] { canvas->openSceneProperties(sceneCombo->currentText()); });
	canvas_combo_layout->addWidget(propsButton);

	cwl->addLayout(canvas_combo_layout);
}

// ---- a Fiji canvas's scene list --------------------------------------------------------------------------------
void CanvasDock::BuildSceneList(QGroupBox *scenesGroup)
{
	scenesGroup->setObjectName(QStringLiteral("scenesGroup"));
	scenesGroup->setContentsMargins(0, 0, 0, 0);
	auto scenesGroupLayout = new QVBoxLayout();
	scenesGroupLayout->setContentsMargins(0, 0, 0, 0);
	scenesGroupLayout->setSpacing(0);
	scenesGroup->setLayout(scenesGroupLayout);
	sceneList = new QListWidget();
	sceneList->setFrameShape(QFrame::NoFrame);
	sceneList->setFrameShadow(QFrame::Plain);
	sceneList->setSelectionMode(QAbstractItemView::SingleSelection);
	sceneList->setViewMode(QListView::ListMode);
	sceneList->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(sceneList, &QListWidget::customContextMenuRequested, this,
		[this](const QPoint &pos) { ShowScenesContextMenu(sceneList->itemAt(pos)); });
	connect(sceneList, &QListWidget::currentItemChanged, this, [this]() {
		const auto item = sceneList->currentItem();
		if (!item) {
			return;
		}
		SelectScene(item->text());
		if (!item->isSelected()) {
			item->setSelected(true);
		}
	});
	connect(sceneList, &QListWidget::itemSelectionChanged, this, [this] {
		const auto item = sceneList->currentItem();
		if (item && !item->isSelected()) {
			item->setSelected(true);
		}
	});

	QAction *renameAction = new QAction(sceneList);
#ifdef __APPLE__
	renameAction->setShortcut({Qt::Key_Return});
#else
	renameAction->setShortcut({Qt::Key_F2});
#endif
	renameAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
	connect(renameAction, &QAction::triggered, this, [this]() {
		if (const auto item = sceneList->currentItem())
			RenameScene(item->text(), false);
	});
	sceneList->addAction(renameAction);
	scenesGroupLayout->addWidget(sceneList);

	auto toolbar = new QToolBar();
	toolbar->setObjectName(QStringLiteral("scenesToolbar"));
	toolbar->setContentsMargins(0, 0, 0, 0);
	toolbar->setIconSize(QSize(16, 16));
	toolbar->setFloatable(false);
	auto a = toolbar->addAction(QIcon(QString::fromUtf8(":/res/images/plus.svg")), obsText("Add"), [this] { AddScene(); });
	toolbar->widgetForAction(a)->setProperty("themeID", QVariant(QString::fromUtf8("addIconSmall")));
	toolbar->widgetForAction(a)->setProperty("class", "icon-plus");

	a = toolbar->addAction(QIcon(":/res/images/minus.svg"), obsText("RemoveScene"), [this] {
		if (auto item = sceneList->currentItem())
			RemoveScene(item->text());
	});
	toolbar->widgetForAction(a)->setProperty("themeID", QVariant(QString::fromUtf8("removeIconSmall")));
	toolbar->widgetForAction(a)->setProperty("class", "icon-minus");
	a->setShortcutContext(Qt::WidgetWithChildrenShortcut);
#ifdef __APPLE__
	a->setShortcut({Qt::Key_Backspace});
#else
	a->setShortcut({Qt::Key_Delete});
#endif
	sceneList->addAction(a);
	toolbar->addSeparator();
	a = toolbar->addAction(QIcon(":/res/images/filter.svg"), obsText("SceneFilters"), [this] {
		if (auto item = sceneList->currentItem())
			canvas->openSceneFilters(item->text());
	});
	toolbar->widgetForAction(a)->setProperty("themeID", QVariant(QString::fromUtf8("filtersIcon")));
	toolbar->widgetForAction(a)->setProperty("class", "icon-filter");
	toolbar->addSeparator();
	a = toolbar->addAction(QIcon(":/res/images/up.svg"), obsText("MoveSceneUp"), [this] { ChangeSceneIndex(true, -1, 0); });
	toolbar->widgetForAction(a)->setProperty("themeID", QVariant(QString::fromUtf8("upArrowIconSmall")));
	toolbar->widgetForAction(a)->setProperty("class", "icon-up");
	a = toolbar->addAction(QIcon(":/res/images/down.svg"), obsText("MoveSceneDown"),
			       [this] { ChangeSceneIndex(true, 1, sceneList->count() - 1); });
	toolbar->widgetForAction(a)->setProperty("themeID", QVariant(QString::fromUtf8("downArrowIconSmall")));
	toolbar->widgetForAction(a)->setProperty("class", "icon-down");
	scenesGroupLayout->addWidget(toolbar);
}

// ---- a Fiji canvas's transitions -------------------------------------------------------------------------------
void CanvasDock::BuildTransitions(QGroupBox *transitionsGroup)
{
	transitionsGroup->setObjectName(QStringLiteral("transitionsGroup"));
	transitionsGroup->setContentsMargins(0, 0, 0, 0);
	auto transitionsGroupLayout = new QVBoxLayout();
	transitionsGroupLayout->setContentsMargins(0, 0, 0, 0);
	transitionsGroupLayout->setSpacing(0);
	transitionsGroup->setLayout(transitionsGroupLayout);

	transition = new QComboBox();
	transitionsGroupLayout->addWidget(transition);
	auto hl = new QHBoxLayout();
	hl->addStretch();
	auto addButton = new QPushButton();
	addButton->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);
	addButton->setAccessibleName(obsText("Basic.AddTransition"));
	addButton->setToolTip(obsText("Basic.AddTransition"));
	addButton->setIcon(QIcon(":/res/images/add.png"));
	addButton->setProperty("themeID", "addIconSmall");
	addButton->setProperty("class", "icon-plus");
	addButton->setProperty("toolButton", true);
	addButton->setFlat(false);
	connect(addButton, &QPushButton::clicked, this, [this] {
		auto menu = QMenu(this);
		auto subMenu = menu.addMenu(obsText("Copy"));
		for (const auto &choice : canvas->obsTransitionsToCopy()) {
			auto action = subMenu->addAction(choice.name);
			action->setEnabled(choice.enabled);
			const QString name = choice.name;
			connect(action, &QAction::triggered, this, [this, name] { canvas->copyObsTransition(name); });
		}
		menu.addSeparator();
		for (const auto &type : canvas->transitionTypes()) {
			auto action = menu.addAction(type.name);
			const QString id = type.id;
			connect(action, &QAction::triggered, this, [this, id] {
				std::string name = canvas->defaultTransitionName(id).toUtf8().constData();
				for (;;) {
					if (!NameDialog::AskForName(this, moduleText("TransitionName"), name)) {
						return;
					}
					if (!name.empty() && !canvas->transitionNameTaken(QString::fromStdString(name))) {
						break;
					}
				}
				canvas->addTransition(id, QString::fromStdString(name));
			});
		}
		menu.exec(QCursor::pos());
	});
	hl->addWidget(addButton);

	transitionRemove = new QPushButton();
	transitionRemove->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);
	transitionRemove->setAccessibleName(obsText("Basic.RemoveTransition"));
	transitionRemove->setToolTip(obsText("Basic.RemoveTransition"));
	transitionRemove->setIcon(QIcon(":/res/images/list_remove.png"));
	transitionRemove->setProperty("themeID", "removeIconSmall");
	transitionRemove->setProperty("class", "icon-minus");
	transitionRemove->setProperty("toolButton", true);
	transitionRemove->setFlat(false);
	connect(transitionRemove, &QPushButton::clicked, this, [this] {
		QMessageBox mb(QMessageBox::Question, obsText("ConfirmRemove.Title"),
			       obsText("ConfirmRemove.Text").arg(transition->currentText()),
			       QMessageBox::StandardButtons(QMessageBox::Yes | QMessageBox::No));
		mb.setDefaultButton(QMessageBox::NoButton);
		if (mb.exec() == QMessageBox::Yes) {
			canvas->removeTransition(transition->currentText());
		}
	});
	hl->addWidget(transitionRemove);

	transitionProperties = new QPushButton();
	transitionProperties->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Maximum);
	transitionProperties->setAccessibleName(obsText("Basic.TransitionProperties"));
	transitionProperties->setToolTip(obsText("Basic.TransitionProperties"));
	transitionProperties->setIcon(QIcon(":/settings/images/settings/general.svg"));
	transitionProperties->setProperty("themeID", "menuIconSmall");
	transitionProperties->setProperty("class", "icon-dots-vert");
	transitionProperties->setProperty("toolButton", true);
	transitionProperties->setFlat(false);
	connect(transitionProperties, &QPushButton::clicked, this, [this] {
		auto menu = QMenu(this);
		auto action = menu.addAction(obsText("Rename"));
		connect(action, &QAction::triggered, this, [this] {
			const QString current = transition->currentText();
			std::string name = current.toUtf8().constData();
			for (;;) {
				if (!NameDialog::AskForName(this, moduleText("TransitionName"), name)) {
					return;
				}
				if (!name.empty() && !canvas->transitionNameTaken(QString::fromStdString(name))) {
					break;
				}
			}
			canvas->renameTransition(current, QString::fromStdString(name));
		});
		action = menu.addAction(obsText("Properties"));
		connect(action, &QAction::triggered, this, [this] { canvas->openTransitionProperties(transition->currentText()); });
		menu.exec(QCursor::pos());
	});
	hl->addWidget(transitionProperties);

	transitionsGroupLayout->addLayout(hl);
	transitionsGroupLayout->addStretch();

	connect(transition, &QComboBox::currentTextChanged, this, [this](const QString &name) {
		if (name.isEmpty() || !canvas->transitionNameTaken(name)) {
			return;
		}
		canvas->setCurrentTransition(name);
		const bool config = canvas->transitionConfigurable(name);
		transitionRemove->setEnabled(config);
		transitionProperties->setEnabled(config);
	});
	connect(canvas, &CanvasController::transitionsChanged, this, &CanvasDock::LoadTransitions);
	connect(canvas, &CanvasController::currentTransitionChanged, this, [this](const QString &name) {
		if (transition->currentText() != name)
			transition->setCurrentText(name);
	});
}

void CanvasDock::LoadTransitions()
{
	if (!transition) {
		return;
	}
	const bool blocked = transition->blockSignals(true);
	transition->clear();
	for (const auto &name : canvas->transitionNames()) {
		transition->addItem(name);
	}
	transition->setCurrentText(canvas->currentTransition());
	transition->blockSignals(blocked);
	if (transition->currentIndex() < 0 && transition->count() > 0) {
		transition->setCurrentIndex(0);
	}
	const bool config = canvas->transitionConfigurable(transition->currentText());
	transitionRemove->setEnabled(config);
	transitionProperties->setEnabled(config);
}

void CanvasDock::SetSelectedTransition(const QString &transition_name)
{
	auto pos = transition ? transition->findText(transition_name) : -1;
	if (pos >= 0) {
		transition->setCurrentIndex(pos);
	}
}

// ---- scenes ----------------------------------------------------------------------------------------------------
void CanvasDock::LoadScenes()
{
	if (sceneList) {
		sceneList->clear();
	}
	if (sceneCombo) {
		sceneCombo->clear();
	}
	const auto scenes = canvas->loadScenes();
	const QString current = canvas->previewSceneName();
	QString selected;
	for (const auto &scene : scenes) {
		if (sceneList) {
			auto sli = new QListWidgetItem(scene.name, sceneList);
			sli->setIcon(QIcon(":/fiji/media/unlinked.svg"));
			sceneList->addItem(sli);
		}
		if (sceneCombo) {
			sceneCombo->addItem(scene.name);
		}
		if ((current.isEmpty() && scene.active) || scene.name == current) {
			selected = scene.name;
		}
	}
	if (sceneList) {
		UpdateLinkedScenes();
		if (sceneList->count() == 0) {
			AddScene("", false);
		}
		if (!selected.isEmpty()) {
			const auto found = sceneList->findItems(selected, Qt::MatchExactly);
			if (!found.isEmpty()) {
				sceneList->setCurrentItem(found.first());
			}
		}
		if (sceneList->currentRow() < 0) {
			sceneList->setCurrentRow(0);
		}
	}
	if (sceneCombo) {
		if (!selected.isEmpty()) {
			sceneCombo->setCurrentText(selected);
		}
		if (sceneCombo->currentIndex() < 0) {
			sceneCombo->setCurrentIndex(0);
		}
	}
}

void CanvasDock::UpdateLinkedScenes()
{
	if (!sceneList) {
		return;
	}
	for (int row = 0; row < sceneList->count(); row++) {
		sceneList->item(row)->setIcon(QIcon(":/fiji/media/unlinked.svg"));
	}
	for (const auto &name : canvas->linkedSceneNames()) {
		for (auto &si : sceneList->findItems(name, Qt::MatchExactly)) {
			si->setIcon(QIcon(":/fiji/media/linked.svg"));
		}
	}
}

void CanvasDock::OnPreviewChanged(const QString &scene_name)
{
	if (sceneList) {
		QListWidgetItem *item = sceneList->currentItem();
		if (!item || item->text() != scene_name) {
			for (int i = 0; i < sceneList->count(); i++) {
				item = sceneList->item(i);
				if (item->text() == scene_name) {
					sceneList->setCurrentRow(i);
					item->setSelected(true);
					break;
				}
			}
		}
	}
	if (sceneCombo) {
		int idx = sceneCombo->findText(scene_name);
		if (idx >= 0 && sceneCombo->currentIndex() != idx) {
			sceneCombo->setCurrentIndex(idx);
		}
	}
}

void CanvasDock::OnSceneAdded(const QString &sn)
{
	if (sceneList) {
		auto sli = new QListWidgetItem(sn, sceneList);
		sli->setIcon(QIcon(":/fiji/media/unlinked.svg"));
		sceneList->addItem(sli);
	}
	if (sceneCombo) {
		sceneCombo->addItem(sn);
	}
}

void CanvasDock::OnSceneRemoved(const QString &name)
{
	if (sceneList) {
		for (int i = sceneList->count() - 1; i >= 0; i--) {
			if (sceneList->item(i)->text() == name) {
				delete sceneList->takeItem(i);
			}
		}
		auto r = sceneList->currentRow();
		auto c = sceneList->count();
		if ((r < 0 && c > 0) || r >= c) {
			sceneList->setCurrentRow(0);
		}
	}
	if (sceneCombo) {
		auto index = sceneCombo->findText(name);
		if (index >= 0) {
			sceneCombo->removeItem(index);
		}
		if (sceneCombo->currentIndex() < 0 && sceneCombo->count() > 0) {
			sceneCombo->setCurrentIndex(0);
		}
	}
}

void CanvasDock::OnSceneRenamed(const QString &prev_name, const QString &new_name)
{
	if (sceneList) {
		for (int i = 0; i < sceneList->count(); i++) {
			const auto item = sceneList->item(i);
			if (item->text() == prev_name) {
				item->setText(new_name);
			}
		}
	}
	if (sceneCombo) {
		const auto index = sceneCombo->findText(prev_name);
		if (index >= 0) {
			sceneCombo->setItemText(index, new_name);
		}
	}
}

void CanvasDock::AddScene(QString duplicate, bool ask_name)
{
	std::string name = canvas->freeSceneName(duplicate).toUtf8().constData();
	for (;;) {
		if (ask_name && !NameDialog::AskForName(this, moduleText("SceneName"), name)) {
			return;
		}
		if (canvas->sceneExists(QString::fromStdString(name))) {
			if (!ask_name) {
				return;
			}
			continue;
		}
		canvas->addScene(QString::fromStdString(name), duplicate);
		return;
	}
}

void CanvasDock::RemoveScene(const QString &sceneName)
{
	if (!canvas->sceneExists(sceneName)) {
		return;
	}
	QMessageBox mb(QMessageBox::Question, obsText("ConfirmRemove.Title"), obsText("ConfirmRemove.Text").arg(sceneName),
		       QMessageBox::StandardButtons(QMessageBox::Yes | QMessageBox::No));
	mb.setDefaultButton(QMessageBox::NoButton);
	if (mb.exec() == QMessageBox::Yes) {
		canvas->removeScene(sceneName);
	}
}

void CanvasDock::RenameScene(const QString &sceneName, bool alsoGlobal)
{
	std::string name = sceneName.toUtf8().constData();
	for (;;) {
		if (!NameDialog::AskForName(this, moduleText("SceneName"), name)) {
			return;
		}
		if (canvas->renameScene(sceneName, QString::fromStdString(name), alsoGlobal) != CanvasController::RenameResult::Taken) {
			return;
		}
	}
}

void CanvasDock::SwitchScene(const QString &scene_name, bool transition_)
{
	canvas->switchScene(scene_name, transition_);
}

void CanvasDock::SelectScene(const QString &scene_name)
{
	canvas->selectScene(scene_name);
}

void CanvasDock::TransitionToProgram()
{
	canvas->transitionToProgram();
}

void CanvasDock::MainSceneChanged()
{
	canvas->mainSceneChanged();
}

void CanvasDock::SetStudioMode(bool enabled)
{
	canvas->setStudioMode(enabled);
}

void CanvasDock::OnStudioModeChanged(bool enabled)
{
	previewLabel->setVisible(enabled);
	studioTransitionPanel->setVisible(enabled);
	programPanel->setVisible(enabled);
	if (studioModeButton && studioModeButton->isChecked() != enabled) {
		studioModeButton->setChecked(enabled);
	}
}

// ---- menus -----------------------------------------------------------------------------------------------------
void CanvasDock::ShowPreviewMenu()
{
	QMenu popup(this);
	popup.addAction(obsText("Basic.Main.Preview.Disable"), this, [this] { SetPreviewDisabled(!preview_disabled); });
	if (canvas->hasSettings()) {
		const bool suspended = canvas->suspended();
		popup.addAction(moduleText(suspended ? "ResumeCanvas" : "SuspendCanvas"), this,
				[this, suspended] { SetSuspended(!suspended); });
	}
	auto projectorMenu = popup.addMenu(obsText("Projector.Open.Preview"));
	fiji::view::Projector::AddMonitorMenu(projectorMenu, this, SLOT(OpenPreviewProjector()));
	projectorMenu->addSeparator();
	projectorMenu->addAction(obsText("Projector.Window"), this, [this] { OpenProjector(-1); });

	auto &locked = canvas->engineEditorLocked();
	auto a = popup.addAction(obsText("Basic.MainMenu.Edit.LockPreview"), this, [&locked] { locked = !locked; });
	a->setCheckable(true);
	a->setChecked(locked);

	if (canvas->hasSettings()) {
		a = popup.addAction(moduleText("StudioMode"), this, [this] { SetStudioMode(!canvas->studioMode()); });
		a->setCheckable(true);
		a->setChecked(canvas->studioMode());
		a = popup.addAction(moduleText("StudioModeSwap"), this, [this] { canvas->setStudioSwap(!canvas->studioSwap()); });
		a->setCheckable(true);
		a->setChecked(canvas->studioSwap());
	}

	popup.addAction(fiji::view::imageIcon(), obsText("Screenshot"), this, [this] { canvas->screenshotProgram(); });

	if (auto add = fiji::view::addSourceMenu(items, &popup)) {
		popup.addMenu(add);
	}
	popup.addSeparator();

	const SceneItem item = items->topSelectedItem();
	fiji::view::addGroupActions(&popup, sourceList);
	fiji::view::addCopyPasteActions(&popup, items, item);
	if (item) {
		fiji::view::addItemActions(&popup, items, item, this, this);
	}
	popup.exec(QCursor::pos());
}

void CanvasDock::DeleteSelected()
{
	const SceneItem item = items->topSelectedItem();
	if (!item) {
		return;
	}
	QMessageBox mb(QMessageBox::Question, obsText("ConfirmRemove.Title"),
		       obsText("ConfirmRemove.Text").arg(items->info(item).name),
		       QMessageBox::StandardButtons(QMessageBox::Yes | QMessageBox::No));
	mb.setDefaultButton(QMessageBox::NoButton);
	if (mb.exec() == QMessageBox::Yes) {
		items->removeItems({item});
	}
}

void CanvasDock::ShowScenesContextMenu(QListWidgetItem *widget_item)
{
	auto menu = QMenu(this);
	auto a = menu.addAction(obsText("Basic.Main.GridMode"), [this](bool checked) { SetGridMode(checked); });
	a->setCheckable(true);
	a->setChecked(IsGridMode());
	menu.addAction(obsText("Add"), [this] { AddScene(); });
	if (!widget_item) {
		menu.exec(QCursor::pos());
		return;
	}
	menu.addSeparator();
	menu.addAction(obsText("Duplicate"), [this] {
		if (auto item = sceneList->currentItem())
			AddScene(item->text());
	});
	menu.addAction(obsText("Remove"), [this] {
		if (auto item = sceneList->currentItem())
			RemoveScene(item->text());
	});
	menu.addAction(obsText("Rename"), [this] {
		if (const auto item = sceneList->currentItem())
			RenameScene(item->text(), true);
	});
	auto orderMenu = menu.addMenu(obsText("Basic.MainMenu.Edit.Order"));
	orderMenu->addAction(obsText("Basic.MainMenu.Edit.Order.MoveUp"), [this] { ChangeSceneIndex(true, -1, 0); });
	orderMenu->addAction(obsText("Basic.MainMenu.Edit.Order.MoveDown"),
			     [this] { ChangeSceneIndex(true, 1, sceneList->count() - 1); });
	orderMenu->addAction(obsText("Basic.MainMenu.Edit.Order.MoveToTop"), [this] { ChangeSceneIndex(false, 0, 0); });
	orderMenu->addAction(obsText("Basic.MainMenu.Edit.Order.MoveToBottom"),
			     [this] { ChangeSceneIndex(false, 1, sceneList->count() - 1); });

	menu.addAction(obsText("Screenshot.Scene"), [this] {
		if (auto item = sceneList->currentItem())
			canvas->screenshotScene(item->text());
	});
	menu.addAction(obsText("Filters"), [this] {
		if (auto item = sceneList->currentItem())
			canvas->openSceneFilters(item->text());
	});

	const QString scene_name = widget_item->text();
	const auto override_ = canvas->sceneOverride(scene_name);
	auto tom = menu.addMenu(obsText("TransitionOverride"));
	auto duration = new FocusScrollSpinBox(tom);
	duration->setMinimum(50);
	duration->setSuffix(" ms");
	duration->setMaximum(20000);
	duration->setSingleStep(50);
	duration->setValue(override_.duration);
	connect(duration, (void (QSpinBox::*)(int))&QSpinBox::valueChanged, this,
		[this, scene_name](int dur) { canvas->setOverrideDuration(scene_name, dur); });
	auto action = tom->addAction(obsText("None"));
	action->setCheckable(true);
	action->setChecked(override_.transition.isEmpty());
	connect(action, &QAction::triggered, this, [this, scene_name] { canvas->setOverrideTransition(scene_name, QString()); });
	for (const auto &name : canvas->transitionNames()) {
		auto a2 = tom->addAction(name.isEmpty() ? obsText("None") : name);
		a2->setCheckable(true);
		a2->setChecked(!name.isEmpty() && name == override_.transition);
		connect(a2, &QAction::triggered, this, [this, scene_name, a2] { canvas->setOverrideTransition(scene_name, a2->text()); });
	}
	auto durationAction = new QWidgetAction(tom);
	durationAction->setDefaultWidget(duration);
	tom->addSeparator();
	tom->addAction(durationAction);

	auto linkedScenesMenu = menu.addMenu(moduleText("LinkedScenes"));
	connect(linkedScenesMenu, &QMenu::aboutToShow, this, [linkedScenesMenu, this] {
		linkedScenesMenu->clear();
		const auto current = sceneList->currentItem() ? sceneList->currentItem()->text() : QString();
		for (const auto &candidate : canvas->linkCandidates(current)) {
			auto *checkBox = new QCheckBox(candidate.name, linkedScenesMenu);
			checkBox->setChecked(candidate.linked);
			const QString uuid = candidate.uuid;
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
			connect(checkBox, &QCheckBox::checkStateChanged, this, [this, uuid, checkBox] {
#else
			connect(checkBox, &QCheckBox::stateChanged, this, [this, uuid, checkBox] {
#endif
				canvas->setLinkedScene(uuid, checkBox->isChecked() && sceneList->currentItem()
									 ? sceneList->currentItem()->text()
									 : QString());
			});
			auto *checkableAction = new QWidgetAction(linkedScenesMenu);
			checkableAction->setDefaultWidget(checkBox);
			linkedScenesMenu->addAction(checkableAction);
		}
	});

	menu.addAction(moduleText("OnMainCanvas"), [this] {
		if (auto item = sceneList->currentItem())
			canvas->showOnMain(item->text());
	});

	a = menu.addAction(obsText("ShowInMultiview"),
			   [this, scene_name](bool checked) { canvas->setShowInMultiview(scene_name, checked); });
	a->setCheckable(true);
	a->setChecked(override_.showInMultiview);
	menu.exec(QCursor::pos());
}

void CanvasDock::ChangeSceneIndex(bool relative, int offset, int invalidIdx)
{
	int idx = sceneList ? sceneList->currentRow() : -1;
	if (idx < 0 || !sceneList->item(idx) || idx == invalidIdx) {
		return;
	}
	sceneList->blockSignals(true);
	auto item = sceneList->takeItem(idx);
	if (relative) {
		sceneList->insertItem(idx + offset, item);
		sceneList->setCurrentRow(idx + offset);
	} else if (offset == 0) {
		sceneList->insertItem(offset, item);
	} else {
		sceneList->insertItem(sceneList->count(), item);
	}
	item->setSelected(true);
	sceneList->blockSignals(false);
	canvas->saveCollection();
}

// ---- projectors ------------------------------------------------------------------------------------------------
void CanvasDock::LoadProjectors()
{
	for (const auto &saved : canvas->savedProjectors()) {
		auto projector = fiji::view::Projector::Open(saved.sourceUuid.isEmpty() ? canvas->uuid() : QString(),
							     saved.sourceUuid, saved.monitor,
							     [this](fiji::view::Projector *p) { DeleteProjector(p); });
		if (!projector) {
			continue;
		}
		if (!saved.geometry.isEmpty() && saved.monitor < 0) {
			projector->restoreGeometry(saved.geometry);
			if (!WindowPositionValid(projector->normalGeometry())) {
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

void CanvasDock::DeleteProjector(fiji::view::Projector *projector)
{
	for (size_t i = 0; i < projectors.size(); i++) {
		if (projectors[i] == projector) {
			projectors[i]->deleteLater();
			projectors.erase(projectors.begin() + long(i));
			break;
		}
	}
}

static void closeProjectorsOn(std::vector<fiji::view::Projector *> &projectors, int monitor,
			      const std::function<void(fiji::view::Projector *)> &remove)
{
	if (!fiji::view::Projector::CloseExisting() || monitor < 0) {
		return;
	}
	for (size_t i = projectors.size(); i > 0; i--) {
		if (projectors[i - 1]->GetMonitor() == monitor) {
			remove(projectors[i - 1]);
		}
	}
}

fiji::view::Projector *CanvasDock::OpenProjector(int monitor)
{
	/* seriously?  10 monitors? */
	if (monitor > 9 || monitor > QGuiApplication::screens().size() - 1) {
		return nullptr;
	}
	closeProjectorsOn(projectors, monitor, [this](fiji::view::Projector *p) { DeleteProjector(p); });
	auto projector = fiji::view::Projector::Open(canvas->uuid(), QString(), monitor,
						     [this](fiji::view::Projector *p) { DeleteProjector(p); });
	if (projector) {
		projectors.emplace_back(projector);
	}
	return projector;
}

void CanvasDock::OpenPreviewProjector()
{
	OpenProjector(sender()->property("monitor").toInt());
}

void CanvasDock::OpenSourceProjector()
{
	int monitor = sender()->property("monitor").toInt();
	if (monitor > 9 || monitor > QGuiApplication::screens().size() - 1) {
		return;
	}
	const SceneItem item = items->topSelectedItem();
	if (!item) {
		return;
	}
	const auto info = items->info(item);
	if (info.requiresCanvas) {
		closeProjectorsOn(projectors, monitor, [this](fiji::view::Projector *p) { DeleteProjector(p); });
		auto projector = fiji::view::Projector::Open(QString(), info.sourceUuid, monitor,
							     [this](fiji::view::Projector *p) { DeleteProjector(p); });
		if (projector) {
			projectors.emplace_back(projector);
		}
	} else {
		items->openObsProjector(item, monitor);
	}
}

// ---- saved layout ----------------------------------------------------------------------------------------------
void CanvasDock::SaveSettings(bool closing, QString mode)
{
	if (mode.isEmpty()) {
		mode = currentMode();
	}
	const QString suffix = mode.isEmpty() ? QString() : QStringLiteral("_") + mode;
	auto saveSplit = [this, &suffix](const QString &name, SwitchingSplitter *split) {
		canvas->setStoredString(name + suffix, QString::fromLatin1(split->saveState().toBase64()));
		canvas->setStoredBool(name + QStringLiteral("_automatic") + suffix, split->automaticSwitching);
		canvas->setStoredBool(name + QStringLiteral("_horizontal") + suffix, split->orientation() == Qt::Horizontal);
		canvas->setStoredString(name + QStringLiteral("_order") + suffix, split->savePanelOrder());
	};
	if (!canvas->hasSettings()) {
		if (!closing) {
			saveSplit(QStringLiteral("canvas_split"), canvas_split);
			canvas->setStoredBool(QStringLiteral("preview_disabled"), preview_disabled);
			canvas->setStoredBool(QStringLiteral("preview_locked"), canvas->engineEditorLocked());
		}
		return;
	}
	if (!closing) {
		QVector<fiji::model::SavedProjector> saved;
		for (auto projector : projectors) {
			fiji::model::SavedProjector s;
			s.sourceUuid = projector->GetSourceUuid();
			s.monitor = projector->GetMonitor();
			s.geometry = projector->saveGeometry();
			s.alwaysOnTop = projector->IsAlwaysOnTop();
			s.alwaysOnTopOverridden = projector->IsAlwaysOnTopOverridden();
			saved.append(s);
		}
		canvas->setSavedProjectors(saved);
		saveSplit(QStringLiteral("canvas_split"), canvas_split);
		if (panel_split) {
			saveSplit(QStringLiteral("panel_split"), panel_split);
		}
		canvas->setStoredBool(QStringLiteral("preview_disabled"), preview_disabled);
		canvas->setStoredBool(QStringLiteral("preview_locked"), canvas->engineEditorLocked());
	}
	canvas->saveTransitionsAndHotkeys();
}

void CanvasDock::LoadMode(QString mode)
{
	auto loadSplit = [this, &mode](const QString &name, SwitchingSplitter *split) {
		split->blockSignals(true);
		QString state = canvas->storedString(name + QStringLiteral("_") + mode);
		if (state.isEmpty()) {
			state = canvas->storedString(name + QStringLiteral("_") + mode.toLower());
		}
		split->automaticSwitching = canvas->storedBool(name + QStringLiteral("_automatic_") + mode, true);
		split->setOrientation(canvas->storedBool(name + QStringLiteral("_horizontal_") + mode, false) ? Qt::Horizontal
													    : Qt::Vertical);
		const QString order = canvas->storedString(name + QStringLiteral("_order_") + mode);
		if (!order.isEmpty()) {
			split->restorePanelOrder(order);
		}
		if (!state.isEmpty()) {
			split->restoreState(QByteArray::fromBase64(state.toLatin1()));
		}
		split->blockSignals(false);
	};
	if (panel_split && canvas->hasSettings()) {
		loadSplit(QStringLiteral("panel_split"), panel_split);
	}
	if (canvas_split) {
		loadSplit(QStringLiteral("canvas_split"), canvas_split);
	}
}

static QString ReadWindowsURLFile(const QString &file)
{
	QSettings iniFile(file, QSettings::IniFormat);
	QVariant url = iniFile.value("InternetShortcut/URL");
	return url.toString();
}

// ---- drops -----------------------------------------------------------------------------------------------------
void CanvasDock::dropEvent(QDropEvent *event)
{
	const QMimeData *mimeData = event->mimeData();
	if (mimeData->hasUrls()) {
		for (const QUrl &url : mimeData->urls()) {
			QString file = url.toLocalFile();
			QFileInfo fileInfo(file);
			if (!fileInfo.exists()) {
				ConfirmDropUrl(url.url());
				continue;
			}
#ifdef _WIN32
			if (fileInfo.suffix().compare("url", Qt::CaseInsensitive) == 0) {
				QString urlTarget = ReadWindowsURLFile(file);
				if (!urlTarget.isEmpty()) {
					ConfirmDropUrl(urlTarget);
				}
				continue;
			} else if (fileInfo.isShortcut()) {
				file = fileInfo.symLinkTarget();
				fileInfo = QFileInfo(file);
				if (!fileInfo.exists()) {
					continue;
				}
			}
#endif
			canvas->addDroppedFile(file);
		}
	} else if (mimeData->hasText()) {
		canvas->addDroppedText(mimeData->text());
	} else if (mimeData->hasFormat("application/x-obs-source-uuid")) {
		canvas->addSourceByUuid(QString::fromUtf8(mimeData->data("application/x-obs-source-uuid")));
		event->acceptProposedAction();
	}
}

void CanvasDock::ConfirmDropUrl(const QString &url)
{
	if (url.left(7).compare("http://", Qt::CaseInsensitive) != 0 && url.left(8).compare("https://", Qt::CaseInsensitive) != 0) {
		return;
	}

	activateWindow();

	QString msg = obsText("AddUrl.Text");
	msg += "\n\n";
	msg += obsText("AddUrl.Text.Url").arg(url);

	QMessageBox messageBox(this);
	messageBox.setWindowTitle(obsText("AddUrl.Title"));
	messageBox.setText(msg);

	QPushButton *yesButton =
		messageBox.addButton(obsText("Yes"), QMessageBox::YesRole);
	QPushButton *noButton = messageBox.addButton(obsText("No"), QMessageBox::NoRole);
	messageBox.setDefaultButton(yesButton);
	messageBox.setEscapeButton(noButton);
	messageBox.setIcon(QMessageBox::Question);
	messageBox.exec();

	if (messageBox.clickedButton() == yesButton) {
		canvas->addDroppedUrl(QUrl(url));
	}
}

void CanvasDock::SetPanelVisible(const QString &panel_name, bool visible)
{
	if (panel_name == "canvas") {
		auto canvas_sizes = canvas_split->sizes();
		if (canvas_sizes[0] == 0 && visible) {
			canvas_split->setSizes({1, canvas_sizes[1] > 0 ? 1 : 0});
		} else if (canvas_sizes[0] > 0 && !visible) {
			canvas_split->setSizes({0, 1});
		}
	} else if (panel_name == "scenes") {
		auto canvas_sizes = canvas_split->sizes();
		auto panel_sizes = panel_split->sizes();
		if (canvas_sizes[1] == 0 && visible) {
			canvas_split->setSizes({canvas_sizes[0] > 0 ? 1 : 0, 1});
		} else if (canvas_sizes[1] > 0 && !visible && panel_sizes[1] == 0 && panel_sizes[2] == 0) {
			canvas_split->setSizes({1, 0});
		}

		if (panel_sizes[0] == 0 && visible) {
			panel_split->setSizes({1, panel_sizes[1] > 0 ? 1 : 0, panel_sizes[2] > 0 ? 1 : 0});
		} else if (panel_sizes[0] > 0 && !visible) {
			panel_split->setSizes({0, panel_sizes[1] > 0 ? 1 : 0, panel_sizes[2] > 0 ? 1 : 0});
		}
	} else if (panel_name == "sources") {
		auto canvas_sizes = canvas_split->sizes();
		auto panel_sizes = panel_split->sizes();
		if (canvas_sizes[1] == 0 && visible) {
			canvas_split->setSizes({canvas_sizes[0] > 0 ? 1 : 0, 1});
		} else if (canvas_sizes[1] > 0 && !visible && panel_sizes[0] == 0 && panel_sizes[2] == 0) {
			canvas_split->setSizes({1, 0});
		}

		if (panel_sizes[1] == 0 && visible) {
			panel_split->setSizes({panel_sizes[0] > 0 ? 1 : 0, 1, panel_sizes[2] > 0 ? 1 : 0});
		} else if (panel_sizes[1] > 0 && !visible) {
			panel_split->setSizes({panel_sizes[0] > 0 ? 1 : 0, 0, panel_sizes[2] > 0 ? 1 : 0});
		}
	} else if (panel_name == "transitions") {
		auto canvas_sizes = canvas_split->sizes();
		auto panel_sizes = panel_split->sizes();
		if (canvas_sizes[1] == 0 && visible) {
			canvas_split->setSizes({canvas_sizes[0] > 0 ? 1 : 0, 1});
		} else if (canvas_sizes[1] > 0 && !visible && panel_sizes[0] == 0 && panel_sizes[1] == 0) {
			canvas_split->setSizes({1, 0});
		}

		if (panel_sizes[2] == 0 && visible) {
			panel_split->setSizes({panel_sizes[0] > 0 ? 1 : 0, panel_sizes[1] > 0 ? 1 : 0, 1});
		} else if (panel_sizes[2] > 0 && !visible) {
			panel_split->setSizes({panel_sizes[0] > 0 ? 1 : 0, panel_sizes[1] > 0 ? 1 : 0, 0});
		}
	}
}

void CanvasDock::reset_live_state()
{
	if (panel_split) {
		panel_split->restorePanelOrder("scenesGroup,sourcesGroup,transitionsGroup");
		panel_split->setSizes({1, 0, 0});
	}
	canvas_split->restorePanelOrder(panel_split ? "canvasPreview,panelSplit" : "canvasPreview,sourcesGroup");
	canvas_split->setSizes({1, 0});
}

void CanvasDock::reset_build_state()
{
	canvas_split->restorePanelOrder(panel_split ? "panelSplit,canvasPreview" : "sourcesGroup,canvasPreview");
	if (panel_split) {
		panel_split->restorePanelOrder("scenesGroup,sourcesGroup,transitionsGroup");
	}
	canvas_split->setSizes({0, 1});
	if (panel_split) {
		panel_split->setSizes({1, 1, 1});
	}
}

void CanvasDock::SetGridMode(bool checked)
{
	if (checked) {
		sceneList->setResizeMode(QListView::Adjust);
		sceneList->setViewMode(QListView::IconMode);
		sceneList->setUniformItemSizes(true);
		sceneList->setStyleSheet("*{padding: 0; margin: 0;}");
	} else {
		sceneList->setViewMode(QListView::ListMode);
		sceneList->setResizeMode(QListView::Fixed);
		sceneList->setStyleSheet("");
	}
}

bool CanvasDock::IsGridMode()
{
	return sceneList->viewMode() == QListView::IconMode;
}

void CanvasDock::dragEnterEvent(QDragEnterEvent *event)
{
	if (event->mimeData()->hasFormat("application/x-obs-source-uuid")) {
		event->acceptProposedAction();
	}

	// refuse drops of our own widgets
	if (event->source() != nullptr) {
		event->setDropAction(Qt::IgnoreAction);
		return;
	}

	event->acceptProposedAction();
}

void CanvasDock::dragLeaveEvent(QDragLeaveEvent *event)
{
	event->accept();
}

void CanvasDock::dragMoveEvent(QDragMoveEvent *event)
{
	event->acceptProposedAction();
}

