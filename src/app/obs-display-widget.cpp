#include "obs-display-widget.hpp"

namespace fiji::app {

ObsDisplayWidget::ObsDisplayWidget(QWidget *parent, Qt::WindowFlags flags)
	: view::DisplayWidget(parent, flags),
	  display_(new obs::Display(this))
{
	display_->setBackground(backgroundColor());
	connect(this, &view::DisplayWidget::surfaceWanted, display_, &obs::Display::want);
	connect(this, &view::DisplayWidget::surfaceResized, display_, &obs::Display::resize);
	connect(this, &view::DisplayWidget::surfaceHidden, display_, &obs::Display::hidden);
	connect(this, &view::DisplayWidget::surfaceLost, display_, &obs::Display::lost);
	connect(this, &view::DisplayWidget::surfaceBack, display_, &obs::Display::back);
	connect(this, &view::DisplayWidget::colorSpaceChanged, display_, &obs::Display::updateColorSpace);
	connect(this, &view::DisplayWidget::backgroundChanged, display_, &obs::Display::setBackground);
	connect(display_, &obs::Display::created, this, [this] { emit DisplayCreated(this); });
	connect(this, &view::DisplayWidget::resized, this, &ObsDisplayWidget::DisplayResized);
}

} // namespace fiji::app
