#include "canvas-docks.hpp"
#include "canvas-preview.hpp"
#include "../controller/canvas-controller.hpp"
#include "../obs/canvas-scenes.hpp"
#include "../obs/obs-scene-items.hpp"

namespace fiji::app {

static CanvasDock *build(obs::CanvasScenes *engine, QWidget *parent)
{
	auto controller = new controller::CanvasController(*engine);
	engine->setParent(controller); // goes with the controller, after the dock (and its preview)
	auto preview = new CanvasPreview(*engine);
	auto items = new obs::ObsSceneItems({}, preview->selectMutex(), preview->hoveredItems());
	items->setShownSource([engine] { return engine->shown(); });
	QObject::connect(engine, &obs::CanvasScenes::editSceneChanged, items, [items](obs_source *scene) { items->followScene(scene); });
	return new CanvasDock(controller, items, preview, preview->makeProgramView(nullptr), parent);
}

CanvasDock *makeCanvasDock(obs_data *settings, QWidget *parent)
{
	return build(new obs::CanvasScenes(settings), parent);
}

CanvasDock *makeCanvasDock(const QString &canvasName, QWidget *parent)
{
	return build(new obs::CanvasScenes(canvasName), parent);
}

} // namespace fiji::app
