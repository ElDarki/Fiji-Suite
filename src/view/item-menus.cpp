#include "item-menus.hpp"
#include "icons.hpp"
#include "name-dialog.hpp"
#include "projector.hpp"
#include "source-tree.hpp"
#include "text.hpp"
#include "widgets/focus-scroll-spinbox.hpp"

#include <QAction>
#include <QColorDialog>
#include <QGridLayout>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QStyle>
#include <QWidgetAction>

#include <map>

namespace fiji::view {

using model::SceneItem;
using model::SceneItemsPort;

namespace {

void insertSorted(QMenu *menu, QAction *action)
{
	QAction *after = nullptr;
	for (QAction *existing : menu->actions()) {
		if (existing->text().compare(action->text(), Qt::CaseInsensitive) >= 0) {
			after = existing;
			break;
		}
	}
	menu->insertAction(after, action);
}

QIcon typeIcon(const QString &type)
{
	if (type == QStringLiteral("scene")) {
		return sceneIcon();
	}
	if (type == QStringLiteral("group")) {
		return groupIcon();
	}
	return sourceTypeIcon(type);
}

// Fills a type's submenu when it opens: "New" (not for canvas-bound types or scenes) and the existing sources.
void fillTypeMenu(QMenu *menu, SceneItemsPort *port, const QString &type)
{
	menu->clear();
	const bool canvasBound = port->requiresCanvas(type);
	QPointer<SceneItemsPort> guard(port);
	const auto groups = port->existingSources(type);
	auto addSources = [&guard, port](QMenu *into, const QVector<model::ExistingSource> &list) {
		for (const auto &s : list) {
			auto a = new QAction(s.name, into);
			const QString uuid = s.uuid;
			// The receiver is the port, not the menu: a menu shown with exec() on the stack is destroyed as soon as
			// exec() returns, which would drop a queued call bound to it before it ran.
			QObject::connect(
				a, &QAction::triggered, port,
				[guard, uuid] {
					if (guard)
						guard->addExisting(uuid);
				},
				Qt::QueuedConnection);
			a->setEnabled(s.enabled);
			insertSorted(into, a);
		}
	};
	if (canvasBound) {
		for (const auto &group : groups) {
			auto sub = new QMenu(group.first, menu);
			addSources(sub, group.second);
			menu->addMenu(sub);
		}
		return;
	}
	for (const auto &group : groups) {
		addSources(menu, group.second);
	}
	if (type != QStringLiteral("scene")) {
		auto newItem = new QAction(obsText("New"), menu);
		QObject::connect(
			newItem, &QAction::triggered, port,
			[guard, type] {
				if (guard)
					guard->addNew(type);
			},
			Qt::QueuedConnection);
		QList<QAction *> actions = menu->actions();
		QAction *first = actions.size() ? actions.first() : nullptr;
		menu->insertAction(first, newItem);
		menu->insertSeparator(first);
	}
}

void addType(QMenu *popup, SceneItemsPort *port, const QString &type, const QString &name)
{
	auto item = new QAction(name, popup);
	item->setIcon(typeIcon(type));
	item->setData(type);
	auto menu = new QMenu(popup);
	item->setMenu(menu);
	QPointer<SceneItemsPort> guard(port);
	QObject::connect(menu, &QMenu::aboutToShow, menu, [menu, guard, type] {
		if (guard)
			fillTypeMenu(menu, guard, type);
	});
	insertSorted(popup, item);
}

} // namespace

QMenu *addSourceMenu(SceneItemsPort *port, QWidget *parent)
{
	auto popup = new QMenu(obsText("Add"), parent);
	auto deprecated = new QMenu(obsText("Deprecated"), popup);
	bool foundValues = false;
	bool foundDeprecated = false;
	for (const auto &type : port->sourceTypes()) {
		if (type.deprecated) {
			addType(deprecated, port, type.id, type.name);
			foundDeprecated = true;
		} else {
			addType(popup, port, type.id, type.name);
		}
		foundValues = true;
	}
	addType(popup, port, QStringLiteral("scene"), obsText("Basic.Scene"));
	addType(popup, port, QStringLiteral("group"), obsText("Group"));
	if (!foundDeprecated) {
		delete deprecated;
		deprecated = nullptr;
	}
	if (!foundValues) {
		delete popup;
		return nullptr;
	}
	if (foundDeprecated) {
		popup->addSeparator();
		popup->addMenu(deprecated);
	}
	return popup;
}

void renameItem(QWidget *parent, SceneItemsPort *port, SceneItem item)
{
	if (!item) {
		return;
	}
	std::string name = port->info(item).name.toUtf8().constData();
	for (;;) {
		if (!NameDialog::AskForName(parent, moduleText("SourceName"), name)) {
			return;
		}
		const auto result = port->rename(item, QString::fromStdString(name));
		if (result == SceneItemsPort::RenameResult::Renamed || result == SceneItemsPort::RenameResult::Same) {
			return;
		}
	}
}

void removeItemsAsking(QWidget *parent, SceneItemsPort *port, const QVector<SceneItem> &items)
{
	if (items.isEmpty()) {
		return;
	}
	const QString text = items.size() > 1 ? obsText("ConfirmRemove.TextMultiple").arg(QString::number(items.size()))
					      : obsText("ConfirmRemove.Text").arg(port->info(items.first()).name);
	QMessageBox box(parent);
	box.setText(text);
	QPushButton *yes = box.addButton(obsText("Yes"), QMessageBox::YesRole);
	box.setDefaultButton(yes);
	box.addButton(obsText("No"), QMessageBox::NoRole);
	box.setIcon(QMessageBox::Question);
	box.setWindowTitle(obsText("ConfirmRemove.Title"));
	box.exec();
	if (box.clickedButton() == yes) {
		port->removeItems(items);
	}
}

static QMenu *visibilityTransitionMenu(bool show, SceneItemsPort *port, SceneItem item, const model::ItemMenuState &state)
{
	auto menu = new QMenu(obsText(show ? "ShowTransition" : "HideTransition"));
	const QString current = show ? state.showTransition : state.hideTransition;
	QPointer<SceneItemsPort> guard(port);

	auto duration = new FocusScrollSpinBox(menu);
	duration->setMinimum(50);
	duration->setSuffix(" ms");
	duration->setMaximum(20000);
	duration->setSingleStep(50);
	duration->setValue(show ? state.showDuration : state.hideDuration);
	QObject::connect(duration, (void (QSpinBox::*)(int))&QSpinBox::valueChanged, menu, [guard, item, show](int ms) {
		if (guard)
			guard->setItemTransitionDuration(item, show, ms);
	});

	auto choose = [guard, item, show](const QString &id) {
		return [guard, item, show, id] {
			if (guard)
				guard->setItemTransition(item, show, id);
		};
	};
	QAction *a = menu->addAction(obsText("None"));
	a->setCheckable(true);
	a->setChecked(current.isEmpty());
	QObject::connect(a, &QAction::triggered, menu, choose(QString()));
	for (const auto &type : port->transitionTypes()) {
		a = menu->addAction(type.displayName);
		a->setCheckable(true);
		a->setChecked(type.id == current);
		QObject::connect(a, &QAction::triggered, menu, choose(type.id));
	}

	auto durationAction = new QWidgetAction(menu);
	durationAction->setDefaultWidget(duration);
	menu->addSeparator();
	menu->addAction(durationAction);
	if (show ? state.showConfigurable : state.hideConfigurable) {
		menu->addSeparator();
		menu->addAction(obsText("Properties"), menu, [guard, item, show] {
			if (guard)
				guard->openItemTransitionProperties(item, show);
		});
	}
	return menu;
}

void addItemActions(QMenu *popup, SceneItemsPort *port, SceneItem item, QWidget *dialogParent, QObject *projectorTarget)
{
	using Order = SceneItemsPort::Order;
	using Transform = SceneItemsPort::Transform;
	QPointer<SceneItemsPort> guard(port);
	QObject *context = projectorTarget ? projectorTarget : popup;
	auto run = [guard](std::function<void(SceneItemsPort *)> f) {
		return [guard, f] {
			if (guard)
				f(guard.data());
		};
	};

	popup->addAction(obsText("Rename"), context, run([dialogParent, item](SceneItemsPort *p) { renameItem(dialogParent, p, item); }));
	popup->addAction(obsText("Remove"), context, run([dialogParent, item](SceneItemsPort *p) {
				 QMessageBox mb(QMessageBox::Question, obsText("ConfirmRemove.Title"),
						obsText("ConfirmRemove.Text").arg(p->info(item).name),
						QMessageBox::StandardButtons(QMessageBox::Yes | QMessageBox::No), dialogParent);
				 mb.setDefaultButton(QMessageBox::NoButton);
				 if (mb.exec() == QMessageBox::Yes)
					 p->removeItems({item});
			 }));

	popup->addSeparator();
	auto orderMenu = popup->addMenu(obsText("Basic.MainMenu.Edit.Order"));
	auto order = [&](const char *key, Order o) {
		orderMenu->addAction(obsText(key), context, run([item, o](SceneItemsPort *p) { p->setOrder(item, o); }));
	};
	order("Basic.MainMenu.Edit.Order.MoveUp", Order::Up);
	order("Basic.MainMenu.Edit.Order.MoveDown", Order::Down);
	orderMenu->addSeparator();
	order("Basic.MainMenu.Edit.Order.MoveToTop", Order::Top);
	order("Basic.MainMenu.Edit.Order.MoveToBottom", Order::Bottom);

	auto transformMenu = popup->addMenu(obsText("Basic.MainMenu.Edit.Transform"));
	auto transform = [&](const char *key, Transform t) {
		transformMenu->addAction(obsText(key), context, run([item, t](SceneItemsPort *p) { p->transform(item, t); }));
	};
	transformMenu->addAction(obsText("Basic.MainMenu.Edit.Transform.EditTransform"),
				 run([item](SceneItemsPort *p) { p->editTransform(item); }));
	transform("Basic.MainMenu.Edit.Transform.ResetTransform", Transform::Reset);
	transformMenu->addSeparator();
	transform("Basic.MainMenu.Edit.Transform.Rotate90CW", Transform::Rotate90CW);
	transform("Basic.MainMenu.Edit.Transform.Rotate90CCW", Transform::Rotate90CCW);
	transform("Basic.MainMenu.Edit.Transform.Rotate180", Transform::Rotate180);
	transformMenu->addSeparator();
	transform("Basic.MainMenu.Edit.Transform.FlipHorizontal", Transform::FlipH);
	transform("Basic.MainMenu.Edit.Transform.FlipVertical", Transform::FlipV);
	transformMenu->addSeparator();
	transform("Basic.MainMenu.Edit.Transform.FitToScreen", Transform::Fit);
	transform("Basic.MainMenu.Edit.Transform.StretchToScreen", Transform::Stretch);
	transform("Basic.MainMenu.Edit.Transform.CenterToScreen", Transform::Center);
	transform("Basic.MainMenu.Edit.Transform.VerticalCenter", Transform::VCenter);
	transform("Basic.MainMenu.Edit.Transform.HorizontalCenter", Transform::HCenter);

	popup->addSeparator();
	const auto state = port->menuState(item);

	// OBS's scale types: disable 0, point 1, bicubic 2, bilinear 3, lanczos 4, area 5
	auto scaleMenu = popup->addMenu(obsText("ScaleFiltering"));
	const std::pair<const char *, int> filters[] = {{"Disable", 0},
							{"ScaleFiltering.Point", 1},
							{"ScaleFiltering.Bilinear", 3},
							{"ScaleFiltering.Bicubic", 2},
							{"ScaleFiltering.Lanczos", 4},
							{"ScaleFiltering.Area", 5}};
	for (const auto &f : filters) {
		const int value = f.second;
		auto a = scaleMenu->addAction(obsText(f.first), context,
					      run([item, value](SceneItemsPort *p) { p->setScaleFilter(item, value); }));
		a->setCheckable(true);
		a->setChecked(state.scaleFilter == value);
	}

	auto blendingMenu = popup->addMenu(obsText("BlendingMode"));
	const char *modes[] = {"BlendingMode.Normal", "BlendingMode.Additive", "BlendingMode.Subtract", "BlendingMode.Screen",
			       "BlendingMode.Multiply", "BlendingMode.Lighten", "BlendingMode.Darken"};
	for (int i = 0; i < 7; i++) {
		auto a = blendingMenu->addAction(obsText(modes[i]), context,
						 run([item, i](SceneItemsPort *p) { p->setBlendingMode(item, i); }));
		a->setCheckable(true);
		a->setChecked(state.blendingMode == i);
	}
	auto methodMenu = popup->addMenu(obsText("BlendingMethod"));
	const char *methods[] = {"BlendingMethod.Default", "BlendingMethod.SrgbOff"};
	for (int i = 0; i < 2; i++) {
		auto a = methodMenu->addAction(obsText(methods[i]), run([item, i](SceneItemsPort *p) { p->setBlendingMethod(item, i); }));
		a->setCheckable(true);
		a->setChecked(state.blendingMethod == i);
	}

	popup->addSeparator();
	popup->addMenu(visibilityTransitionMenu(true, port, item, state));
	popup->addMenu(visibilityTransitionMenu(false, port, item, state));

	popup->addSeparator();
	auto projectorMenu = popup->addMenu(obsText("Projector.Open.Source"));
	if (projectorTarget) {
		Projector::AddMonitorMenu(projectorMenu, projectorTarget, SLOT(OpenSourceProjector()));
		projectorMenu->addSeparator();
		auto a = projectorMenu->addAction(obsText("Projector.Window"));
		QObject::connect(a, &QAction::triggered, projectorTarget,
				 [projectorTarget] { QMetaObject::invokeMethod(projectorTarget, "OpenSourceProjector"); });
		a->setProperty("monitor", -1);
	}

	popup->addAction(obsText("Screenshot.Source"), context, run([item](SceneItemsPort *p) { p->screenshot(item); }));
	popup->addSeparator();
	popup->addAction(obsText("Filters"), context, run([item](SceneItemsPort *p) { p->openFilters(item); }));
	auto a = popup->addAction(obsText("Properties"), context, run([item](SceneItemsPort *p) { p->openProperties(item); }));
	a->setEnabled(state.configurable);
}

void addCopyPasteActions(QMenu *popup, SceneItemsPort *port, SceneItem item)
{
	QPointer<SceneItemsPort> guard(port);
	auto run = [guard](std::function<void(SceneItemsPort *)> f) {
		return [guard, f] {
			if (guard)
				f(guard.data());
		};
	};
	if (port->canCopyItems()) {
		auto copy = popup->addAction(obsText("Copy"), run([item](SceneItemsPort *p) { p->copyItem(item); }));
		copy->setEnabled(item != 0);
		auto paste = popup->addAction(obsText("PasteReference"), run([](SceneItemsPort *p) { p->paste(false); }));
		paste->setEnabled(port->canPaste(false));
		paste = popup->addAction(obsText("PasteDuplicate"), run([](SceneItemsPort *p) { p->paste(true); }));
		paste->setEnabled(port->canPaste(true));
	}

	popup->addSeparator();
	const auto state = item ? port->menuState(item) : model::ItemMenuState{};
	auto a = popup->addAction(moduleText("CopyProperties"), run([item](SceneItemsPort *p) { p->copyProperties(item); }));
	a->setEnabled(item && state.plainSource);
	a = popup->addAction(moduleText("PasteProperties"), run([item](SceneItemsPort *p) { p->pasteProperties(item); }));
	a->setEnabled(item && port->canPasteProperties(item));
	a = popup->addAction(moduleText("CopyTransform"), run([item](SceneItemsPort *p) { p->copyTransform(item); }));
	a->setEnabled(item != 0);
	a = popup->addAction(moduleText("PasteTransform"), run([item](SceneItemsPort *p) { p->pasteTransform(item); }));
	a->setEnabled(item != 0 && port->hasCopiedTransform());
	a = popup->addAction(moduleText("CopyFilters"), run([item](SceneItemsPort *p) { p->copyFilters(item); }));
	a->setEnabled(item && state.hasFilters);
	a = popup->addAction(moduleText("PasteFilters"), run([item](SceneItemsPort *p) { p->pasteFilters(item); }));
	a->setEnabled(item && port->hasCopiedFilters());
}

void addGroupActions(QMenu *popup, SourceTree *tree)
{
	if (tree->MultipleBaseSelected()) {
		popup->addAction(obsText("Basic.Main.GroupItems"), tree, &SourceTree::GroupSelectedItems);
		popup->addSeparator();
	} else if (tree->GroupsSelected()) {
		popup->addAction(obsText("Basic.Main.Ungroup"), tree, &SourceTree::UngroupSelectedGroups);
		popup->addSeparator();
	}
}

static void repolish(QWidget *w)
{
	w->style()->unpolish(w);
	w->style()->polish(w);
}

void addColorMenu(QMenu *popup, SourceTree *tree, int row, QWidget *dialogParent)
{
	auto port = tree->Port();
	const SceneItem item = tree->Get(row);
	if (!port || !item) {
		return;
	}
	QPointer<SourceTree> treeGuard(tree);
	const int preset = port->info(item).colorPreset;
	auto colorMenu = popup->addMenu(obsText("ChangeBG"));
	colorMenu->setStyleSheet(QString("*[bgColor=\"1\"]{background-color:rgba(255,68,68,33%);}"
					 "*[bgColor=\"2\"]{background-color:rgba(255,255,68,33%);}"
					 "*[bgColor=\"3\"]{background-color:rgba(68,255,68,33%);}"
					 "*[bgColor=\"4\"]{background-color:rgba(68,255,255,33%);}"
					 "*[bgColor=\"5\"]{background-color:rgba(68,68,255,33%);}"
					 "*[bgColor=\"6\"]{background-color:rgba(255,68,255,33%);}"
					 "*[bgColor=\"7\"]{background-color:rgba(68,68,68,33%);}"
					 "*[bgColor=\"8\"]{background-color:rgba(255,255,255,33%);}"));

	auto clear = colorMenu->addAction(obsText("Clear"), colorMenu, [treeGuard, row, item] {
		if (!treeGuard || !treeGuard->Port())
			return;
		if (auto treeItem = treeGuard->GetItemWidget(row)) {
			treeItem->setStyleSheet("background: none");
			treeItem->setProperty("bgColor", 0);
			repolish(treeItem);
		}
		treeGuard->Port()->setColor(item, 0, QString());
	});
	clear->setCheckable(true);
	clear->setChecked(preset == 0);

	auto custom = colorMenu->addAction(obsText("CustomColor"), colorMenu, [treeGuard, row, item, dialogParent] {
		if (!treeGuard || !treeGuard->Port())
			return;
		SourceTreeItem *treeItem = treeGuard->GetItemWidget(row);
		if (!treeItem)
			return;
		const auto info = treeGuard->Port()->info(item);
		const int oldPreset = info.colorPreset;
		const QString oldSheet = treeItem->styleSheet();
		QPointer<SourceTreeItem> rowGuard(treeItem);

		auto liveChangeColor = [rowGuard](const QColor &color) {
			if (!color.isValid() || !rowGuard)
				return;
			rowGuard->setStyleSheet("background: " + color.name(QColor::HexArgb));
		};
		auto changedColor = [rowGuard, treeGuard, item](const QColor &color) {
			if (!color.isValid())
				return;
			if (rowGuard) {
				rowGuard->setStyleSheet("background: " + color.name(QColor::HexArgb));
				repolish(rowGuard);
			}
			if (treeGuard && treeGuard->Port())
				treeGuard->Port()->setColor(item, 1, color.name(QColor::HexArgb));
		};
		auto rejected = [rowGuard, oldPreset, oldSheet]() {
			if (!rowGuard)
				return;
			if (oldPreset == 1) {
				rowGuard->setStyleSheet(oldSheet);
				rowGuard->setProperty("bgColor", 0);
			} else if (oldPreset == 0) {
				rowGuard->setStyleSheet("background: none");
				rowGuard->setProperty("bgColor", 0);
			} else {
				rowGuard->setStyleSheet("");
				rowGuard->setProperty("bgColor", oldPreset - 1);
			}
			repolish(rowGuard);
		};

		QColorDialog::ColorDialogOptions options = QColorDialog::ShowAlphaChannel;
		const QString customColor = !info.color.isEmpty() ? info.color : QStringLiteral("#55FF0000");
#ifdef __linux__
		// TODO: Revisit hang on Ubuntu with native dialog
		options |= QColorDialog::DontUseNativeDialog;
#endif
		auto colorDialog = new QColorDialog(dialogParent);
		colorDialog->setOptions(options);
		colorDialog->setCurrentColor(QColor(customColor));
		QObject::connect(colorDialog, &QColorDialog::currentColorChanged, colorDialog, liveChangeColor);
		QObject::connect(colorDialog, &QColorDialog::colorSelected, colorDialog, changedColor);
		QObject::connect(colorDialog, &QColorDialog::rejected, colorDialog, rejected);
		colorDialog->open();
	});
	custom->setCheckable(true);
	custom->setChecked(preset == 1);

	colorMenu->addSeparator();
	auto colorWidgetAction = new QWidgetAction(colorMenu);
	auto colorSelect = new QWidget(colorMenu);
	auto colorGridLayout = new QGridLayout(colorSelect);
	colorSelect->setLayout(colorGridLayout);
	colorWidgetAction->setDefaultWidget(colorSelect);
	for (int i = 1; i < 9; i++) {
		auto colorButton = new QPushButton();
		colorButton->setObjectName(QStringLiteral("preset") + QString::number(i));
		colorButton->setMinimumSize(QSize(22, 22));
		colorButton->setMaximumSize(QSize(22, 22));
		if (preset == i + 1) {
			colorButton->setStyleSheet("border: 2px solid black");
		}
		colorButton->setProperty("bgColor", i);
		colorGridLayout->addWidget(colorButton, (i - 1) / 4, (i - 1) % 4, 1, 1);
		QObject::connect(colorButton, &QPushButton::released, colorButton, [treeGuard, row, item, colorButton, i] {
			if (!treeGuard || !treeGuard->Port())
				return;
			if (auto treeItem = treeGuard->GetItemWidget(row)) {
				treeItem->setStyleSheet("");
				treeItem->setProperty("bgColor", i);
				repolish(treeItem);
			}
			treeGuard->Port()->setColor(item, i + 1, QString());
			for (int j = 1; j < 9; j++) {
				if (auto b = colorButton->parentWidget()->findChild<QPushButton *>(QStringLiteral("preset") + QString::number(j)))
					b->setStyleSheet("border: 1px solid black");
			}
			colorButton->setStyleSheet("border: 2px solid black");
		});
	}
	colorMenu->addAction(colorWidgetAction);
}

} // namespace fiji::view
