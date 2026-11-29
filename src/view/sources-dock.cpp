#include "sources-dock.hpp"
#include "source-tree.hpp"
#include "sources-panel.hpp"

#include <QGuiApplication>
#include <QScreen>
#include <QVBoxLayout>

using fiji::model::SceneItem;
using fiji::model::SceneItemsPort;

SourcesDock::SourcesDock(SceneItemsPort *port_, QWidget *parent) : QFrame(parent), port(port_)
{
	setObjectName("FijiSuiteSourcesDock");
	auto layout = new QVBoxLayout(this);
	setLayout(layout);
	panel = new fiji::view::SourcesPanel(port, {true, this}, this);
	layout->addWidget(panel);

	// the followed scene changing in OBS
	auto sourceList = panel->tree();
	connect(port, &SceneItemsPort::sceneChanged, sourceList, &SourceTree::RefreshItems);
	connect(port, &SceneItemsPort::itemAdded, this, [this](SceneItem item, bool) {
		panel->tree()->Add(item);
		port->selectOnly(item);
	});
	connect(port, &SceneItemsPort::sceneReordered, this, [this] {
		if (!panel->tree()->IgnoreReorder())
			panel->tree()->ReorderItems();
	});
	connect(port, &SceneItemsPort::sceneRefreshed, this, [this] {
		if (!panel->tree()->IgnoreReorder())
			panel->tree()->RefreshItems();
	});
}

SourcesDock::~SourcesDock() = default;

void SourcesDock::OpenSourceProjector()
{
	int monitor = sender()->property("monitor").toInt();
	if (monitor > 9 || monitor > QGuiApplication::screens().size() - 1) {
		return;
	}
	if (auto item = panel->currentItem()) {
		port->openObsProjector(item, monitor);
	}
}
