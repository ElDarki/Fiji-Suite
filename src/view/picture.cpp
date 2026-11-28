#include "picture.hpp"

#include <QMainWindow>
#include <QPointer>
#include <QWidget>

namespace fiji::view {

namespace {
CanvasPictureFactory &factory()
{
	static CanvasPictureFactory instance;
	return instance;
}
QPointer<QMainWindow> &window()
{
	static QPointer<QMainWindow> instance;
	return instance;
}
} // namespace

void setCanvasPictureFactory(CanvasPictureFactory f)
{
	factory() = std::move(f);
}

QWidget *canvasPicture(const QString &canvasId, QWidget *parent)
{
	if (factory()) {
		if (auto widget = factory()(canvasId, parent)) {
			return widget;
		}
	}
	return new QWidget(parent);
}

void setMainWindow(QMainWindow *w)
{
	window() = w;
}

QMainWindow *mainWindow()
{
	return window().data();
}

} // namespace fiji::view
