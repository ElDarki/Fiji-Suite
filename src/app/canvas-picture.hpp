#pragma once

// APP layer: a canvas's live program picture, for view::canvasPicture(). It holds the canvas weakly, so an open
// picture never keeps a removed canvas alive.

#include "obs-display-widget.hpp"

struct obs_weak_canvas;

namespace fiji::app {

class CanvasPicture : public ObsDisplayWidget {
	Q_OBJECT

public:
	// `canvasId` is the canvas's uuid
	CanvasPicture(const QString &canvasId, QWidget *parent = nullptr);
	~CanvasPicture() override;

private:
	static void draw(void *data, uint32_t cx, uint32_t cy);
	obs_weak_canvas *canvas_ = nullptr;
};

} // namespace fiji::app
