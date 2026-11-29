#include "scenes-dock.hpp"
#include "canvas-dock.hpp"
#include "../controller/canvas-controller.hpp"
#include "name-dialog.hpp"
#include "picture.hpp"
#include "text.hpp"
#include "widgets/focus-scroll-spinbox.hpp"

#include <QApplication>
#include <QCheckBox>
#include <QDockWidget>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QToolBar>
#include <QVBoxLayout>
#include <QWidgetAction>

using fiji::model::SceneEntry;
using fiji::model::ScenesPort;
using fiji::view::moduleText;
using fiji::view::obsText;

ScenesDock::ScenesDock(ScenesPort *port_, QWidget *parent) : QFrame(parent), port(port_)
{
	port->setParent(this);
	setMinimumWidth(100);
	setMinimumHeight(50);

	auto mainLayout = new QVBoxLayout(this);
	mainLayout->setContentsMargins(0, 0, 0, 0);
	sceneList = new QListWidget();
	sceneList->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
	sceneList->setFrameShape(QFrame::NoFrame);
	sceneList->setFrameShadow(QFrame::Plain);
	sceneList->setSelectionMode(QAbstractItemView::SingleSelection);
	sceneList->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(sceneList, &QListWidget::customContextMenuRequested, this,
		[this](const QPoint &pos) { ShowScenesContextMenu(sceneList->itemAt(pos)); });

	connect(qApp, &QApplication::focusChanged, this, &ScenesDock::handleFocusChange);
	if (auto main_window = fiji::view::mainWindow()) {
		connect(main_window, &QMainWindow::tabifiedDockWidgetActivated, this, &ScenesDock::handleTabifiedDockWidgetActivated);
	}

	connect(sceneList, &QListWidget::currentItemChanged, this, [this]() {
		const auto item = sceneList->currentItem();
		if (!item) {
			return;
		}
		if (!item->isSelected()) {
			item->setSelected(true);
		}
		if (canvasDock) {
			if (std::find(canvas_docks.begin(), canvas_docks.end(), canvasDock.data()) == canvas_docks.end()) {
				canvasDock = nullptr;
			} else if (port->current() != item->text()) {
				canvasDock->SelectScene(item->text());
			}
			return;
		}
		port->select(item->text(), uuidOf(item));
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
	connect(renameAction, &QAction::triggered, this, [this]() { RenameCurrentScene(false); });
	sceneList->addAction(renameAction);
	mainLayout->addWidget(sceneList, 1);

	auto toolbar = new QToolBar();
	toolbar->setObjectName(QStringLiteral("scenesToolbar"));
	toolbar->setIconSize(QSize(16, 16));
	toolbar->setFloatable(false);
	auto a = toolbar->addAction(QIcon(QString::fromUtf8(":/res/images/plus.svg")), obsText("Add"), [this] { AddScene(); });
	toolbar->widgetForAction(a)->setProperty("themeID", QVariant(QString::fromUtf8("addIconSmall")));
	toolbar->widgetForAction(a)->setProperty("class", "icon-plus");
	a = toolbar->addAction(QIcon(":/res/images/minus.svg"), obsText("RemoveScene"), [this] { RemoveCurrentScene(); });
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
			port->openFilters(uuidOf(item), item->text());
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
	mainLayout->addWidget(toolbar, 0);

	setObjectName(QStringLiteral("contextContainer"));
	setContentsMargins(0, 0, 0, 0);
	mainLayout->setSpacing(0);
	mainLayout->setContentsMargins(0, 0, 0, 0);
	setLayout(mainLayout);

	// the followed canvas changing in OBS
	connect(port, &ScenesPort::sceneAdded, this, [this](const SceneEntry &scene) {
		auto sli = new QListWidgetItem(scene.name, sceneList);
		sli->setData(Qt::UserRole, scene.uuid);
		if (canvasDock) {
			sli->setIcon(QIcon(":/fiji/media/unlinked.svg"));
		}
		sceneList->addItem(sli);
	});
	connect(port, &ScenesPort::sceneRemoved, this, [this](const QString &name) {
		auto found = sceneList->findItems(name, Qt::MatchExactly);
		if (!found.isEmpty()) {
			delete sceneList->takeItem(sceneList->row(found.first()));
		}
	});
	connect(port, &ScenesPort::sceneRenamed, this, [this](const QString &prev, const QString &next, const QString &uuid) {
		auto found = sceneList->findItems(prev, Qt::MatchExactly);
		if (!found.isEmpty() && uuidOf(found.first()) == uuid) {
			found.first()->setText(next);
		}
	});
	connect(port, &ScenesPort::currentChanged, this, [this] {
		UpdateCurrentScene();
		emit currentChanged();
	});
}

QString ScenesDock::uuidOf(QListWidgetItem *item) const
{
	return item ? item->data(Qt::UserRole).toString() : QString();
}

void ScenesDock::ChangeSceneIndex(bool relative, int offset, int invalidIdx)
{
	int idx = sceneList->currentRow();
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
	if (canvasDock) {
		canvasDock->ChangeSceneIndex(relative, offset, invalidIdx);
		return;
	}
	if (!port->mainCanvas()) {
		return;
	}
	// the main canvas: OBS's own scene list follows
	auto main_window = fiji::view::mainWindow();
	auto sd = main_window ? main_window->findChild<QDockWidget *>(QStringLiteral("scenesDock")) : nullptr;
	auto sl = sd ? sd->findChild<QListWidget *>(QStringLiteral("scenes")) : nullptr;
	if (!sl) {
		return;
	}
	sl->blockSignals(true);
	auto obsItem = sl->takeItem(idx);
	if (relative) {
		sl->insertItem(idx + offset, obsItem);
		sl->setCurrentRow(idx + offset);
	} else if (offset == 0) {
		sl->insertItem(offset, obsItem);
	} else {
		sl->insertItem(sl->count(), obsItem);
	}
	obsItem->setSelected(true);
	sl->blockSignals(false);
}

void ScenesDock::handleTabifiedDockWidgetActivated(QDockWidget *dockWidget)
{
	if (dockWidget->objectName() == "FijiSuiteMainCanvas" || dockWidget->objectName() == "previewDock") {
		SwitchToMainCanvas();
		return;
	}
	if (auto canvas_dock = dynamic_cast<CanvasDock *>(dockWidget->widget())) {
		SwitchToCanvas(canvas_dock->Controller()->uuid(), canvas_dock);
	}
}

void ScenesDock::handleFocusChange(QWidget *, QWidget *now)
{
	for (auto parent = now; parent != nullptr; parent = parent->parentWidget()) {
		if (parent->objectName() == "FijiSuiteMainCanvas" || parent->objectName() == "previewDock") {
			SwitchToMainCanvas();
			return;
		}
		if (auto canvas_dock = dynamic_cast<CanvasDock *>(parent)) {
			SwitchToCanvas(canvas_dock->Controller()->uuid(), canvas_dock);
			return;
		}
	}
}

void ScenesDock::SwitchToMainCanvas()
{
	canvasDock = nullptr;
	if (port->followMain()) {
		SwitchToCanvas(QString(), nullptr);
	}
}

// `canvasUuid` empty: the port already follows the main canvas.
void ScenesDock::SwitchToCanvas(const QString &canvasUuid, CanvasDock *dock)
{
	if (!canvasUuid.isEmpty()) {
		canvasDock = dock;
		if (!port->follow(canvasUuid)) {
			return;
		}
	}
	emit canvasFollowed(port->canvasUuid(), canvasDock.data());
	sceneList->clear();
	if (!port->following()) {
		return;
	}
	sceneList->blockSignals(true);
	if (canvasDock) {
		const QStringList linked = port->linkedSceneNames();
		for (const auto &name : canvasDock->SceneNames()) {
			auto sli = new QListWidgetItem(name, sceneList);
			sli->setIcon(QIcon(linked.contains(name) ? ":/fiji/media/linked.svg" : ":/fiji/media/unlinked.svg"));
			sceneList->addItem(sli);
		}
	} else {
		for (const auto &scene : port->scenes()) {
			auto sli = new QListWidgetItem(scene.name, sceneList);
			sli->setData(Qt::UserRole, scene.uuid);
			sceneList->addItem(sli);
		}
		if (!port->mainCanvas()) {
			UpdateLinkedScenes();
		}
	}
	sceneList->blockSignals(false);
	UpdateCurrentScene();
}

void ScenesDock::UpdateLinkedScenes()
{
	for (int i = 0; i < sceneList->count(); i++) {
		sceneList->item(i)->setIcon(QIcon(":/fiji/media/unlinked.svg"));
	}
	for (const auto &name : port->linkedSceneNames()) {
		for (auto &si : sceneList->findItems(name, Qt::MatchExactly)) {
			si->setIcon(QIcon(":/fiji/media/linked.svg"));
		}
	}
}

void ScenesDock::ShowScenesContextMenu(QListWidgetItem *widget_item)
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
	menu.addAction(obsText("Remove"), [this] { RemoveCurrentScene(); });
	menu.addAction(obsText("Rename"), [this] { RenameCurrentScene(true); });
	auto orderMenu = menu.addMenu(obsText("Basic.MainMenu.Edit.Order"));
	orderMenu->addAction(obsText("Basic.MainMenu.Edit.Order.MoveUp"), [this] { ChangeSceneIndex(true, -1, 0); });
	orderMenu->addAction(obsText("Basic.MainMenu.Edit.Order.MoveDown"),
			     [this] { ChangeSceneIndex(true, 1, sceneList->count() - 1); });
	orderMenu->addAction(obsText("Basic.MainMenu.Edit.Order.MoveToTop"), [this] { ChangeSceneIndex(false, 0, 0); });
	orderMenu->addAction(obsText("Basic.MainMenu.Edit.Order.MoveToBottom"),
			     [this] { ChangeSceneIndex(false, 1, sceneList->count() - 1); });
	menu.addAction(obsText("Screenshot.Scene"), [this] {
		if (auto item = sceneList->currentItem())
			port->screenshot(uuidOf(item), item->text());
	});
	menu.addAction(obsText("Filters"), [this] {
		if (auto item = sceneList->currentItem())
			port->openFilters(uuidOf(item), item->text());
	});

	const QString scene_name = widget_item->text();
	const QString scene_uuid = uuidOf(widget_item);
	const auto override_ = port->sceneOverride(scene_uuid, scene_name);
	auto tom = menu.addMenu(obsText("TransitionOverride"));
	auto duration = new FocusScrollSpinBox(tom);
	duration->setMinimum(50);
	duration->setSuffix(" ms");
	duration->setMaximum(20000);
	duration->setSingleStep(50);
	duration->setValue(override_.duration);
	connect(duration, (void (QSpinBox::*)(int))&QSpinBox::valueChanged, this,
		[this, scene_name, scene_uuid](int dur) { port->setOverrideDuration(scene_uuid, scene_name, dur); });
	auto action = tom->addAction(obsText("None"));
	action->setCheckable(true);
	action->setChecked(override_.transition.isEmpty());
	connect(action, &QAction::triggered, this,
		[this, scene_name, scene_uuid] { port->setOverrideTransition(scene_uuid, scene_name, QString()); });
	for (const auto &name : port->overrideChoices(override_.transition)) {
		auto a2 = tom->addAction(name.isEmpty() ? obsText("None") : name);
		a2->setCheckable(true);
		a2->setChecked(!name.isEmpty() && name == override_.transition);
		connect(a2, &QAction::triggered, this,
			[this, scene_name, scene_uuid, a2] { port->setOverrideTransition(scene_uuid, scene_name, a2->text()); });
	}
	auto durationAction = new QWidgetAction(tom);
	durationAction->setDefaultWidget(duration);
	tom->addSeparator();
	tom->addAction(durationAction);

	if (canvasDock) {
		auto linkedScenesMenu = menu.addMenu(moduleText("LinkedScenes"));
		connect(linkedScenesMenu, &QMenu::aboutToShow, this, [linkedScenesMenu, this] {
			linkedScenesMenu->clear();
			const QString current = sceneList->currentItem() ? sceneList->currentItem()->text() : QString();
			for (const auto &candidate : port->linkCandidates(current)) {
				auto *checkBox = new QCheckBox(candidate.name, linkedScenesMenu);
				checkBox->setChecked(candidate.linked);
				const QString uuid = candidate.uuid;
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
				connect(checkBox, &QCheckBox::checkStateChanged, this, [this, uuid, checkBox] {
#else
				connect(checkBox, &QCheckBox::stateChanged, this, [this, uuid, checkBox] {
#endif
					port->setLinkedScene(uuid, checkBox->isChecked() && sceneList->currentItem()
									     ? sceneList->currentItem()->text()
									     : QString());
					UpdateLinkedScenes();
				});
				auto *checkableAction = new QWidgetAction(linkedScenesMenu);
				checkableAction->setDefaultWidget(checkBox);
				linkedScenesMenu->addAction(checkableAction);
			}
		});
		menu.addAction(moduleText("OnMainCanvas"),
			       [this, scene_name, scene_uuid] { port->showOnMain(scene_uuid, scene_name); });
	}

	a = menu.addAction(obsText("ShowInMultiview"), [this, scene_name, scene_uuid](bool checked) {
		port->setShowInMultiview(scene_uuid, scene_name, checked);
	});
	a->setCheckable(true);
	a->setChecked(override_.showInMultiview);
	menu.exec(QCursor::pos());
}

void ScenesDock::SetGridMode(bool checked)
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

bool ScenesDock::IsGridMode()
{
	return sceneList->viewMode() == QListView::IconMode;
}

void ScenesDock::AddScene(QString duplicate, bool ask_name)
{
	std::string name = port->freeSceneName(duplicate).toUtf8().constData();
	for (;;) {
		if (ask_name && !NameDialog::AskForName(this, moduleText("SceneName"), name)) {
			return;
		}
		if (port->sceneExists(QString::fromStdString(name))) {
			if (!ask_name) {
				return;
			}
			continue;
		}
		port->addScene(QString::fromStdString(name), duplicate);
		return;
	}
}

void ScenesDock::RemoveCurrentScene()
{
	auto item = sceneList->currentItem();
	if (!item) {
		return;
	}
	const QString name = port->sceneName(uuidOf(item), item->text());
	if (name.isEmpty()) {
		return;
	}
	QMessageBox mb(QMessageBox::Question, obsText("ConfirmRemove.Title"), obsText("ConfirmRemove.Text").arg(name),
		       QMessageBox::StandardButtons(QMessageBox::Yes | QMessageBox::No));
	mb.setDefaultButton(QMessageBox::NoButton);
	if (mb.exec() == QMessageBox::Yes) {
		port->removeScene(uuidOf(item), item->text());
	}
}

void ScenesDock::RenameCurrentScene(bool alsoGlobal)
{
	const auto item = sceneList->currentItem();
	if (!item) {
		return;
	}
	const QString uuid = uuidOf(item);
	const QString oldName = item->text();
	std::string name = oldName.toUtf8().constData();
	for (;;) {
		if (!NameDialog::AskForName(this, moduleText("SceneName"), name)) {
			return;
		}
		if (port->rename(uuid, oldName, QString::fromStdString(name), alsoGlobal) != ScenesPort::RenameResult::Taken) {
			return;
		}
	}
}

void ScenesDock::UpdateCurrentScene()
{
	const QString current = port->current();
	if (current.isEmpty()) {
		return;
	}
	auto found = sceneList->findItems(current, Qt::MatchExactly);
	if (found.isEmpty() || sceneList->currentItem() == found.first()) {
		return;
	}
	sceneList->setCurrentItem(found.first());
}

void ScenesDock::FinishedLoading()
{
	auto main_window = fiji::view::mainWindow();
	if (!main_window) {
		return;
	}
	QMenu *dockMenu = main_window->menuBar()->findChild<QMenu *>("menuDocks");
	QMenu *dockSubMenu = nullptr;
	if (dockMenu) {
		auto actions = dockMenu->actions();
		for (qsizetype i = 0; i < actions.count(); ++i) {
			if (actions[i]->objectName() == "resetDocks") {
				dockSubMenu = new QMenu(moduleText("OriginalDocks"), dockMenu);
				dockMenu->insertSeparator(actions[i + 1]);
				dockMenu->insertMenu(actions[i + 1], dockSubMenu);
				break;
			}
		}
	}
	const QList<QString> dockNames = {"scenesDock", "sourcesDock", "transitionsDock", "controlsDock"};
	for (auto &dockName : dockNames) {
		auto dock = main_window->findChild<QDockWidget *>(dockName);
		if (!dock) {
			continue;
		}
		dock->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetFloatable | QDockWidget::DockWidgetMovable);
		auto dockAction = dock->toggleViewAction();
		if (dockAction && dockSubMenu) {
			dockMenu->removeAction(dockAction);
			dockSubMenu->addAction(dockAction);
		}
	}
	if (port->following()) {
		return;
	}
	SwitchToMainCanvas();
}

void ScenesDock::UpdateCanvasFromDockList(QList<QDockWidget *> visible_canvas_docks)
{
	if (canvasDock) {
		if (std::find(canvas_docks.begin(), canvas_docks.end(), canvasDock.data()) == canvas_docks.end()) {
			canvasDock = nullptr;
			return;
		}
		if (!visible_canvas_docks.contains(qobject_cast<QDockWidget *>(canvasDock->parentWidget()))) {
			handleFocusChange(nullptr, visible_canvas_docks.first()->widget());
		}
		return;
	}
	auto main_window = fiji::view::mainWindow();
	auto main_dock = main_window ? main_window->findChild<QDockWidget *>(QStringLiteral("FijiSuiteMainCanvas")) : nullptr;
	if (!main_dock && main_window) {
		main_dock = main_window->findChild<QDockWidget *>(QStringLiteral("previewDock"));
	}
	if (main_dock && !visible_canvas_docks.contains(main_dock)) {
		handleFocusChange(nullptr, visible_canvas_docks.first()->widget());
	}
}

void ScenesDock::MainSceneChanged()
{
	UpdateCurrentScene();
}
