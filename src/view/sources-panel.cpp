#include "sources-panel.hpp"
#include "item-menus.hpp"
#include "source-tree.hpp"
#include "text.hpp"

#include <QAction>
#include <QCursor>
#include <QMenu>
#include <QToolBar>
#include <QVBoxLayout>

namespace fiji::view {

using model::SceneItem;
using model::SceneItemsPort;

SourcesPanel::SourcesPanel(SceneItemsPort *port_, Options options_, QWidget *parent)
	: QWidget(parent),
	  port(port_),
	  options(options_)
{
	auto sourcesGroupLayout = new QVBoxLayout(this);
	sourcesGroupLayout->setContentsMargins(0, 0, 0, 0);

	sourceList = new SourceTree(port, this);
	sourceList->setContentsMargins(0, 0, 0, 0);
	sourceList->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
	sourceList->setFrameShape(QFrame::NoFrame);
	sourceList->setFrameShadow(QFrame::Plain);
	sourceList->setSelectionMode(QAbstractItemView::ExtendedSelection);
	sourceList->setContextMenuPolicy(Qt::CustomContextMenu);
	sourceList->setDropIndicatorShown(true);
	sourceList->setDragEnabled(true);
	sourceList->setDragDropMode(QAbstractItemView::InternalMove);
	sourceList->setDefaultDropAction(Qt::TargetMoveAction);

	connect(sourceList, &SourceTree::customContextMenuRequested, this, [this] { showContextMenu(currentItem()); });

	auto renameAction = new QAction(sourceList);
#ifdef __APPLE__
	renameAction->setShortcut({Qt::Key_Return});
#else
	renameAction->setShortcut({Qt::Key_F2});
#endif
	renameAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
	connect(renameAction, &QAction::triggered, this, [this]() { renameItem(this, port, currentItem()); });
	sourceList->addAction(renameAction);

	sourcesGroupLayout->addWidget(sourceList);

	auto toolbar = new QToolBar();
	toolbar->setContentsMargins(0, 0, 0, 0);
	toolbar->setObjectName(QStringLiteral("sourcesToolbar"));
	toolbar->setIconSize(QSize(16, 16));
	toolbar->setFloatable(false);
	auto a = toolbar->addAction(QIcon(QString::fromUtf8(":/res/images/plus.svg")), obsText("AddSource"), [this] {
		if (auto menu = addSourceMenu(port, this)) {
			menu->exec(QCursor::pos());
			menu->deleteLater();
		}
	});
	toolbar->widgetForAction(a)->setProperty("themeID", QVariant(QString::fromUtf8("addIconSmall")));
	toolbar->widgetForAction(a)->setProperty("class", "icon-plus");

	a = toolbar->addAction(QIcon(":/res/images/minus.svg"), obsText("RemoveSource"),
			       [this] { removeItemsAsking(this, port, port->selectedItems()); });
	toolbar->widgetForAction(a)->setProperty("themeID", QVariant(QString::fromUtf8("removeIconSmall")));
	toolbar->widgetForAction(a)->setProperty("class", "icon-minus");
	a->setShortcutContext(Qt::WidgetWithChildrenShortcut);
#ifdef __APPLE__
	a->setShortcut({Qt::Key_Backspace});
#else
	a->setShortcut({Qt::Key_Delete});
#endif
	sourceList->addAction(a);
	toolbar->addSeparator();
	a = toolbar->addAction(QIcon(":/res/images/filter.svg"), obsText("SourceFilters"),
			       [this] { port->openFilters(currentItem()); });
	toolbar->widgetForAction(a)->setProperty("themeID", QVariant(QString::fromUtf8("filtersIcon")));
	toolbar->widgetForAction(a)->setProperty("class", "icon-filter");

	a = toolbar->addAction(QIcon(":/settings/images/settings/general.svg"), obsText("SourceProperties"),
			       [this] { port->openProperties(currentItem()); });
	toolbar->widgetForAction(a)->setProperty("themeID", QVariant(QString::fromUtf8("propertiesIconSmall")));
	toolbar->widgetForAction(a)->setProperty("class", "icon-gear");

	toolbar->addSeparator();
	a = toolbar->addAction(QIcon(":/res/images/up.svg"), obsText("MoveSourceUp"), [this] {
		if (auto item = currentItem())
			port->setOrder(item, SceneItemsPort::Order::Up);
	});
	toolbar->widgetForAction(a)->setProperty("themeID", QVariant(QString::fromUtf8("upArrowIconSmall")));
	toolbar->widgetForAction(a)->setProperty("class", "icon-up");
	a = toolbar->addAction(QIcon(":/res/images/down.svg"), obsText("MoveSourceDown"), [this] {
		if (auto item = currentItem())
			port->setOrder(item, SceneItemsPort::Order::Down);
	});
	toolbar->widgetForAction(a)->setProperty("themeID", QVariant(QString::fromUtf8("downArrowIconSmall")));
	toolbar->widgetForAction(a)->setProperty("class", "icon-down");

	sourcesGroupLayout->addWidget(toolbar);
}

SceneItem SourcesPanel::currentItem()
{
	return sourceList->Get(topSelectedRow());
}

int SourcesPanel::topSelectedRow()
{
	QModelIndexList selectedItems = sourceList->selectionModel()->selectedIndexes();
	return selectedItems.isEmpty() ? -1 : selectedItems[0].row();
}

void SourcesPanel::showContextMenu(SceneItem item)
{
	QMenu menu(this);
	if (auto add = addSourceMenu(port, &menu)) {
		menu.addMenu(add);
	}
	addGroupActions(&menu, sourceList);
	addCopyPasteActions(&menu, port, item);
	if (item) {
		if (options.colorMenu) {
			addColorMenu(&menu, sourceList, topSelectedRow(), this);
		}
		addItemActions(&menu, port, item, this, options.projectorTarget);
	}
	menu.exec(QCursor::pos());
}

} // namespace fiji::view
