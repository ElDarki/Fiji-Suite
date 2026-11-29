#pragma once

// VIEW layer: the menus of a source list (OBS's): Add, the item menu (rename, remove, order, transform, scale
// filtering, blending, show/hide transitions, projector, screenshot, filters, properties), copy and paste, groups
// and the row colour. Everything they do goes through the list's model::SceneItemsPort.

#include "../model/scene-items.hpp"

class QMenu;
class QObject;
class QWidget;
class SourceTree;

namespace fiji::view {

// The Add menu: each source type with "New" and the existing sources of that type; null when there are none.
QMenu *addSourceMenu(model::SceneItemsPort *port, QWidget *parent);
// `projectorTarget` has an OpenSourceProjector() slot reading the action's "monitor" property.
void addItemActions(QMenu *popup, model::SceneItemsPort *port, model::SceneItem item, QWidget *dialogParent,
		    QObject *projectorTarget);
void addCopyPasteActions(QMenu *popup, model::SceneItemsPort *port, model::SceneItem item);
void addGroupActions(QMenu *popup, SourceTree *tree);
// The row colour submenu for the list's row `row`.
void addColorMenu(QMenu *popup, SourceTree *tree, int row, QWidget *dialogParent);
// Asks for a new name until one is free, or the dialog is cancelled.
void renameItem(QWidget *parent, model::SceneItemsPort *port, model::SceneItem item);
// Asks before removing `items` (naming it when there is one) and removes them.
void removeItemsAsking(QWidget *parent, model::SceneItemsPort *port, const QVector<model::SceneItem> &items);

} // namespace fiji::view
