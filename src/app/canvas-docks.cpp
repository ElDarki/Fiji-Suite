#include "canvas-docks.hpp"
#include "canvas-preview.hpp"
#include "../controller/canvas-controller.hpp"
#include "../controller/clone-controller.hpp"
#include "../obs/canvas-clone.hpp"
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

namespace {
// A clone's preview: an OBS display the clone engine draws into.
class ClonePreview : public ObsDisplayWidget {
public:
	explicit ClonePreview(obs::CanvasClone &engine) : engine_(engine)
	{
		connect(this, &ObsDisplayWidget::DisplayCreated, this, [this]() { engine_.attachPreview(GetDisplay()); });
	}
	~ClonePreview() override { engine_.detachPreview(GetDisplay()); }

private:
	obs::CanvasClone &engine_;
};
} // namespace

CanvasCloneDock *makeCanvasCloneDock(obs_data *settings, QWidget *parent)
{
	auto engine = new obs::CanvasClone(settings);
	auto controller = new controller::CloneController(*engine);
	engine->setParent(controller);
	return new CanvasCloneDock(controller, new ClonePreview(*engine), parent);
}

} // namespace fiji::app
