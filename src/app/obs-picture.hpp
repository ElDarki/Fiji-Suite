#pragma once

// APP layer: a live OBS picture for view::canvasPicture()/sourcePicture(): a canvas's program or a source, drawn
// into an OBS display. It holds its canvas or source weakly, so an open picture never keeps a removed one alive.

#include "obs-display-widget.hpp"

struct obs_weak_canvas;
struct obs_weak_source;

namespace fiji::app {

class ObsPicture : public ObsDisplayWidget {
	Q_OBJECT

public:
	// `id` is the canvas's or source's uuid; `black` paints the background black (projectors)
	ObsPicture(bool source, const QString &id, bool black, QWidget *parent = nullptr);
	~ObsPicture() override;

private:
	static void draw(void *data, uint32_t cx, uint32_t cy);
	obs_weak_canvas *canvas_ = nullptr;
	obs_weak_source *source_ = nullptr;
};

} // namespace fiji::app
