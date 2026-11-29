#pragma once

// OBS adapter: the obs_display drawing into a window (a view::DisplayWidget's, joined by the app). It makes the
// display when the window is exposed, follows its size and colour space, and lets callers add draw callbacks.
// Free of obs.h; QtGui only (QWindow), no widgets.

#include <QColor>
#include <QObject>
#include <QSize>

class QWindow;
struct obs_display;

namespace fiji::obs {

class Display : public QObject {
	Q_OBJECT

public:
	explicit Display(QObject *parent = nullptr);
	~Display() override;

	obs_display *get() const { return display_; }
	void setEnabled(bool enabled);

public slots:
	void want(QWindow *window, const QSize &pixels);
	void resize(const QSize &pixels);
	void hidden();
	void lost();
	void back();
	void updateColorSpace();
	void setBackground(const QColor &color);

signals:
	void created(); // add the draw callbacks again: each new display starts without them

private:
	void release();

	obs_display *display_ = nullptr;
	QWindow *window_ = nullptr;
	QSize pixels_;
	bool destroying_ = false;
	unsigned int background_ = 0xFF4C4C4C;
};

} // namespace fiji::obs
