#include "canvas-picture.hpp"
#include "../model/display-fit.hpp"

#include <obs.h>

namespace fiji::app {

CanvasPicture::CanvasPicture(const QString &canvasId, QWidget *parent) : ObsDisplayWidget(parent)
{
	if (obs_canvas_t *canvas = obs_get_canvas_by_uuid(canvasId.toUtf8().constData())) {
		canvas_ = obs_canvas_get_weak_canvas(canvas);
		obs_canvas_release(canvas);
	}
	connect(this, &ObsDisplayWidget::DisplayCreated, this,
		[this]() { obs_display_add_draw_callback(GetDisplay(), draw, this); });
}

CanvasPicture::~CanvasPicture()
{
	obs_display_remove_draw_callback(GetDisplay(), draw, this);
	obs_weak_canvas_release(canvas_);
}

void CanvasPicture::draw(void *data, uint32_t cx, uint32_t cy)
{
	auto picture = static_cast<CanvasPicture *>(data);
	obs_canvas_t *canvas = obs_weak_canvas_get_canvas(picture->canvas_);
	if (!canvas) {
		return;
	}
	obs_video_info ovi = {};
	if (obs_canvas_removed(canvas) || !obs_canvas_get_video_info(canvas, &ovi) || !ovi.base_width ||
	    !ovi.base_height) {
		obs_canvas_release(canvas);
		return;
	}

	int x, y;
	float scale;
	fiji::model::scaleAndCenter(ovi.base_width, ovi.base_height, cx, cy, x, y, scale);

	gs_viewport_push();
	gs_projection_push();
	const bool previous = gs_set_linear_srgb(true);

	gs_ortho(0.0f, float(ovi.base_width), 0.0f, float(ovi.base_height), -100.0f, 100.0f);
	gs_set_viewport(x, y, int(scale * float(ovi.base_width)), int(scale * float(ovi.base_height)));
	obs_canvas_render(canvas);

	gs_set_linear_srgb(previous);
	gs_projection_pop();
	gs_viewport_pop();
	obs_canvas_release(canvas);
}

} // namespace fiji::app
