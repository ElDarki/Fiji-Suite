#include "picture.hpp"

#include <QMainWindow>
#include <QPointer>
#include <QWidget>

namespace fiji::view {

namespace {
PictureFactory &factory()
{
	static PictureFactory instance;
	return instance;
}
QPointer<QMainWindow> &window()
{
	static QPointer<QMainWindow> instance;
	return instance;
}
} // namespace

void setPictureFactory(PictureFactory f)
{
	factory() = std::move(f);
}

static QWidget *picture(PictureKind kind, const QString &id, QWidget *parent, bool black)
{
	if (factory()) {
		if (auto widget = factory()(kind, id, black, parent)) {
			return widget;
		}
	}
	return new QWidget(parent);
}

QWidget *canvasPicture(const QString &canvasId, QWidget *parent, bool black)
{
	return picture(PictureKind::Canvas, canvasId, parent, black);
}

QWidget *sourcePicture(const QString &sourceUuid, QWidget *parent, bool black)
{
	return picture(PictureKind::Source, sourceUuid, parent, black);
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
