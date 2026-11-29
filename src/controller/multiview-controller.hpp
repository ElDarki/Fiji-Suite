#pragma once

// CONTROLLER layer: what the multiview asks of the rest of the plugin. The app fills in the hooks: the canvases to
// show (with the dock each belongs to), the outputs' status, and OBS's own preview, which a multiview covering the
// centre area switches off while it is there.

#include "../model/multiview.hpp"

#include <QList>
#include <QSize>
#include <QString>

#include <functional>

namespace fiji::controller {

struct MultiviewCanvas {
	QString id;       // what view::canvasPicture() draws
	QString name;     // the canvas's name
	QString dockName; // object name of the dock showing it; empty for the main canvas
	bool main = false;
	std::function<QSize()> baseSize;  // empty once the canvas is gone
	std::function<bool()> studioMode; // whether its dock is in studio mode; may be empty
};

struct MultiviewController {
	std::function<QList<MultiviewCanvas>()> canvases;
	std::function<QList<model::MultiviewOutput>()> outputs;
	std::function<bool()> previewEnabled;
	std::function<void(bool)> setPreviewEnabled;
};

} // namespace fiji::controller
