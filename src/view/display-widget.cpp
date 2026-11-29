#include "display-widget.hpp"

#include <QEvent>
#include <QPlatformSurfaceEvent>
#include <QResizeEvent>
#include <QScreen>
#include <QWindow>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#endif

namespace {

// The native surface's life: made again when it comes back or is exposed, dropped when it goes away.
class SurfaceEventFilter : public QObject {
public:
	explicit SurfaceEventFilter(OBSQTDisplay *display) : QObject(display), display_(display) {}

protected:
	bool eventFilter(QObject *obj, QEvent *event) override
	{
		const bool result = QObject::eventFilter(obj, event);
		switch (event->type()) {
		case QEvent::PlatformSurface:
			switch (static_cast<QPlatformSurfaceEvent *>(event)->surfaceEventType()) {
			case QPlatformSurfaceEvent::SurfaceCreated:
				emit display_->surfaceBack();
				break;
			case QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed:
				emit display_->surfaceLost();
				break;
			default:
				break;
			}
			break;
		case QEvent::Expose:
			emit display_->surfaceBack();
			break;
		default:
			break;
		}
		return result;
	}

private:
	OBSQTDisplay *display_;
};

} // namespace

OBSQTDisplay::OBSQTDisplay(QWidget *parent, Qt::WindowFlags flags) : QWidget(parent, flags)
{
	setAttribute(Qt::WA_PaintOnScreen);
	setAttribute(Qt::WA_StaticContents);
	setAttribute(Qt::WA_NoSystemBackground);
	setAttribute(Qt::WA_OpaquePaintEvent);
	setAttribute(Qt::WA_DontCreateNativeAncestors);
	setAttribute(Qt::WA_NativeWindow);

	connect(windowHandle(), &QWindow::visibleChanged, this, [this](bool visible) {
		if (!visible) {
			emit surfaceHidden();
			return;
		}
		emit surfaceWanted(windowHandle(), pixelSize());
		emit surfaceResized(pixelSize());
	});
	connect(windowHandle(), &QWindow::screenChanged, this, [this](QScreen *) {
		emit surfaceWanted(windowHandle(), pixelSize());
		emit surfaceResized(pixelSize());
	});
	windowHandle()->installEventFilter(new SurfaceEventFilter(this));
}

QSize OBSQTDisplay::pixelSize() const
{
	return size() * devicePixelRatioF();
}

void OBSQTDisplay::setBackgroundColor(const QColor &color)
{
	if (color.isValid() && color != background_) {
		background_ = color;
		emit backgroundChanged(color);
	}
}

QPaintEngine *OBSQTDisplay::paintEngine() const
{
	return nullptr;
}

void OBSQTDisplay::paintEvent(QPaintEvent *event)
{
	emit surfaceWanted(windowHandle(), pixelSize());
	QWidget::paintEvent(event);
}

void OBSQTDisplay::moveEvent(QMoveEvent *event)
{
	QWidget::moveEvent(event);
	emit colorSpaceChanged();
}

void OBSQTDisplay::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	emit surfaceWanted(windowHandle(), pixelSize());
	if (isVisible()) {
		emit surfaceResized(pixelSize());
	}
	emit resized();
}

bool OBSQTDisplay::nativeEvent(const QByteArray &, void *message, qintptr *)
{
#ifdef _WIN32
	const MSG &msg = *static_cast<MSG *>(message);
	if (msg.message == WM_DISPLAYCHANGE) {
		emit colorSpaceChanged();
	}
#else
	Q_UNUSED(message);
#endif
	return false;
}

