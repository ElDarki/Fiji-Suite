#pragma once

// APP layer: a view::DisplayWidget with the obs::Display that draws into it, joined. For the docks that still hold
// both a widget and OBS drawing (canvas, canvas clone, multiview tiles, projectors) until each is split into a view
// and an OBS renderer.

#include "../obs/display.hpp"
#include "../view/display-widget.hpp"

namespace fiji::app {

class ObsDisplayWidget : public view::DisplayWidget {
	Q_OBJECT

public:
	explicit ObsDisplayWidget(QWidget *parent = nullptr, Qt::WindowFlags flags = Qt::WindowFlags());

	obs_display *GetDisplay() const { return display_->get(); }
	obs::Display *display() const { return display_; }

signals:
	void DisplayCreated(fiji::app::ObsDisplayWidget *widget);
	void DisplayResized();

private:
	obs::Display *display_;
};

} // namespace fiji::app
