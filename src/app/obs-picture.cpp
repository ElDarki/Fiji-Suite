#include "obs-picture.hpp"
#include "../model/display-fit.hpp"

#include <obs.h>

namespace fiji::app {

ObsPicture::ObsPicture(bool source, const QString &id, bool black, QWidget *parent) : ObsDisplayWidget(parent)
{
	const QByteArray uuid = id.toUtf8();
	if (source) {
		if (obs_source_t *s = obs_get_source_by_uuid(uuid.constData())) {
			source_ = obs_source_get_weak_source(s);
			obs_source_release(s);
		}
	} else if (obs_canvas_t *canvas = obs_get_canvas_by_uuid(uuid.constData())) {
		canvas_ = obs_canvas_get_weak_canvas(canvas);
		obs_canvas_release(canvas);
	}
	connect(this, &ObsDisplayWidget::DisplayCreated, this, [this, black]() {
		obs_display_add_draw_callback(GetDisplay(), draw, this);
		if (black) {
			obs_display_set_background_color(GetDisplay(), 0x000000);
		}
	});
}

ObsPicture::~ObsPicture()
{
	obs_display_remove_draw_callback(GetDisplay(), draw, this);
	obs_weak_canvas_release(canvas_);
	obs_weak_source_release(source_);
}

void ObsPicture::draw(void *data, uint32_t cx, uint32_t cy)
{
	auto picture = static_cast<ObsPicture *>(data);
	obs_canvas_t *canvas = picture->canvas_ ? obs_weak_canvas_get_canvas(picture->canvas_) : nullptr;
	obs_source_t *source = picture->source_ ? obs_weak_source_get_source(picture->source_) : nullptr;
	uint32_t width = 0, height = 0;
	obs_video_info ovi = {};
	if (canvas && !obs_canvas_removed(canvas) && obs_canvas_get_video_info(canvas, &ovi)) {
		width = ovi.base_width;
		height = ovi.base_height;
	} else if (source) {
		width = obs_source_get_width(source);
		height = obs_source_get_height(source);
	}
	if (width && height) {
		int x, y;
		float scale;
		fiji::model::scaleAndCenter(width, height, cx, cy, x, y, scale);

		gs_viewport_push();
		gs_projection_push();
		const bool previous = gs_set_linear_srgb(true);
		gs_ortho(0.0f, float(width), 0.0f, float(height), -100.0f, 100.0f);
		gs_set_viewport(x, y, int(scale * float(width)), int(scale * float(height)));
		if (canvas) {
			obs_canvas_render(canvas);
		} else {
			obs_source_video_render(source);
		}
		gs_set_linear_srgb(previous);
		gs_projection_pop();
		gs_viewport_pop();
	}
	obs_canvas_release(canvas);
	obs_source_release(source);
}

} // namespace fiji::app
