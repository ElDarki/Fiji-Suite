#pragma once

// VIEW layer: the Sources dock: the source list (view::SourcesPanel) of the scene the Scenes dock has selected. Its
// model::SceneItemsPort follows that scene.

#include "../model/scene-items.hpp"

#include <QFrame>

namespace fiji::view {
class SourcesPanel;
}

class SourcesDock : public QFrame {
	Q_OBJECT

public:
	explicit SourcesDock(fiji::model::SceneItemsPort *port, QWidget *parent = nullptr);
	~SourcesDock() override;

private slots:
	void OpenSourceProjector();

private:
	fiji::model::SceneItemsPort *port;
	fiji::view::SourcesPanel *panel;
};
