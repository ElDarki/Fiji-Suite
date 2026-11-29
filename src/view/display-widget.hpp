#pragma once

// VIEW layer: a widget OBS can draw into. It has a native window and tells whoever draws into it (obs::Display,
// joined by the app) what happens to that window; it knows nothing about OBS itself.
// The background colour can be set by a theme: OBSQTDisplay { qproperty-displayBackgroundColor: #4c4c4c; }
// OBS's own themes do exactly that, matching the class by name, which is why the class keeps OBS's global name
// (a namespaced class would not match) and fiji::view::DisplayWidget is an alias.

#include <QColor>
#include <QSize>
#include <QWidget>

class QWindow;

class OBSQTDisplay : public QWidget {
	Q_OBJECT
	Q_PROPERTY(QColor displayBackgroundColor READ backgroundColor WRITE setBackgroundColor DESIGNABLE true)

public:
	explicit OBSQTDisplay(QWidget *parent = nullptr, Qt::WindowFlags flags = Qt::WindowFlags());

	QSize pixelSize() const; // the size in device pixels
	QColor backgroundColor() const { return background_; }
	void setBackgroundColor(const QColor &color);

	QPaintEngine *paintEngine() const override;

signals:
	// Make the surface if there is none yet (the window may not be exposed yet: check it).
	void surfaceWanted(QWindow *window, const QSize &pixels);
	void surfaceResized(const QSize &pixels);
	void surfaceHidden();         // the window was hidden
	void surfaceLost();           // the native surface is going away: drop it and wait
	void surfaceBack();           // ... it is back: make it again
	void colorSpaceChanged();     // moved to another screen, or the screen changed
	void backgroundChanged(const QColor &color);
	void resized();               // the widget's size changed (after surfaceResized)

protected:
	void paintEvent(QPaintEvent *event) override;
	void moveEvent(QMoveEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;

private:
	QColor background_ = QColor(0x4c, 0x4c, 0x4c);
};

namespace fiji::view {
using DisplayWidget = ::OBSQTDisplay;
} // namespace fiji::view
