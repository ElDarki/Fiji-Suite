#include "display.hpp"

#include <obs.h>
#include <obs-config.h>

#include <QWindow>

#if !defined(_WIN32) && !defined(__APPLE__)
#include <obs-nix-platform.h>
#endif

#ifdef ENABLE_WAYLAND
#include <QGuiApplication>
#if QT_VERSION < QT_VERSION_CHECK(6, 9, 0)
#include <qpa/qplatformnativeinterface.h>
#endif
#endif

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#endif

namespace fiji::obs {

namespace {

bool windowFor(QWindow *window, gs_window &gswindow)
{
	bool success = true;
#ifdef _WIN32
	gswindow.hwnd = (HWND)window->winId();
#elif __APPLE__
	gswindow.view = (id)window->winId();
#else
	switch (obs_get_nix_platform()) {
	case OBS_NIX_PLATFORM_X11_EGL:
		gswindow.id = (uint32_t)window->winId();
		gswindow.display = obs_get_nix_platform_display();
		break;
#ifdef ENABLE_WAYLAND
	case OBS_NIX_PLATFORM_WAYLAND: {
#if QT_VERSION < QT_VERSION_CHECK(6, 9, 0)
		QPlatformNativeInterface *native = QGuiApplication::platformNativeInterface();
		gswindow.display = native->nativeResourceForWindow("surface", window);
#else
		gswindow.display = (void *)window->winId();
#endif
		success = gswindow.display != nullptr;
		break;
	}
#endif
	default:
		success = false;
		break;
	}
#endif
	return success;
}

// OBS packs colours as 0xAABBGGRR.
unsigned int packed(const QColor &color)
{
	return (unsigned(color.alpha()) << 24) | (unsigned(color.blue()) << 16) | (unsigned(color.green()) << 8) |
	       unsigned(color.red());
}

} // namespace

Display::Display(QObject *parent) : QObject(parent) {}

Display::~Display()
{
	release();
}

void Display::release()
{
	if (display_) {
		obs_display_destroy(display_);
		display_ = nullptr;
	}
}

void Display::setEnabled(bool enabled)
{
	if (display_) {
		obs_display_set_enabled(display_, enabled);
	}
}

void Display::want(QWindow *window, const QSize &pixels)
{
	window_ = window;
	pixels_ = pixels;
	if (display_ || destroying_ || !window || !window->isExposed()) {
		return;
	}
	gs_init_data info = {};
	info.cx = pixels.width();
	info.cy = pixels.height();
	info.format = GS_BGRA;
	info.zsformat = GS_ZS_NONE;
	if (!windowFor(window, info.window)) {
		return;
	}
	display_ = obs_display_create(&info, background_);
	emit created();
}

void Display::resize(const QSize &pixels)
{
	pixels_ = pixels;
	if (display_) {
		obs_display_resize(display_, pixels.width(), pixels.height());
	}
}

void Display::hidden()
{
#if !defined(_WIN32) && !defined(__APPLE__)
	release();
#endif
}

void Display::lost()
{
	release();
	destroying_ = true;
}

void Display::back()
{
	destroying_ = false;
	want(window_, pixels_);
}

void Display::updateColorSpace()
{
	if (display_) {
		obs_display_update_color_space(display_);
	}
}

void Display::setBackground(const QColor &color)
{
	background_ = packed(color);
	if (display_) {
		obs_display_set_background_color(display_, background_);
	}
}

} // namespace fiji::obs
