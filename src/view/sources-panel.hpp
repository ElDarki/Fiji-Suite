#pragma once

// VIEW layer: a scene's source list with its toolbar (add, remove, filters, properties, move up and down) and its
// context menu: the Sources dock's body, and the sources part of every canvas dock.

#include "../model/scene-items.hpp"

#include <QWidget>

class SourceTree;

namespace fiji::view {

class SourcesPanel : public QWidget {
	Q_OBJECT

public:
	struct Options {
		bool colorMenu = true;              // the row colour submenu
		QObject *projectorTarget = nullptr; // has OpenSourceProjector(); no projector menu without one
	};

	SourcesPanel(model::SceneItemsPort *port, Options options, QWidget *parent = nullptr);

	SourceTree *tree() const { return sourceList; }
	model::SceneItem currentItem();
	int topSelectedRow();
	void showContextMenu(model::SceneItem item);

private:
	model::SceneItemsPort *port;
	Options options;
	SourceTree *sourceList;
};

} // namespace fiji::view
