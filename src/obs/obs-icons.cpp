#include "obs-icons.hpp"

#include <obs-frontend-api.h>
#include <obs.h>
#include <util/platform.h>

#include <QObject>
#include <QVariant>
#ifndef _WIN32
#include <dlfcn.h>
#endif

namespace fiji::obs {

namespace {

QObject *mainWindow()
{
	return static_cast<QObject *>(obs_frontend_get_main_window());
}

QIcon property(const char *name)
{
	auto window = mainWindow();
	return window ? window->property(name).value<QIcon>() : QIcon();
}

// OBS's own functions for a plugin source type's dark and light icons, looked up once (they are not in every
// libobs's headers).
static bool obs_source_get_dark_icon_func_initialized = false;
static const char *(*obs_source_get_dark_icon_func)(const char *id) = nullptr;
static bool obs_source_get_light_icon_func_initialized = false;
static const char *(*obs_source_get_light_icon_func)(const char *id) = nullptr;


QIcon iconOf(enum obs_icon_type icon_type, const char *id)
{
	const auto main_window = mainWindow();
	if (!main_window) {
		return QIcon();
	}
	switch (icon_type) {
	case OBS_ICON_TYPE_IMAGE:
		return main_window->property("imageIcon").value<QIcon>();
	case OBS_ICON_TYPE_COLOR:
		return main_window->property("colorIcon").value<QIcon>();
	case OBS_ICON_TYPE_SLIDESHOW:
		return main_window->property("slideshowIcon").value<QIcon>();
	case OBS_ICON_TYPE_AUDIO_INPUT:
		return main_window->property("audioInputIcon").value<QIcon>();
	case OBS_ICON_TYPE_AUDIO_OUTPUT:
		return main_window->property("audioOutputIcon").value<QIcon>();
	case OBS_ICON_TYPE_DESKTOP_CAPTURE:
		return main_window->property("desktopCapIcon").value<QIcon>();
	case OBS_ICON_TYPE_WINDOW_CAPTURE:
		return main_window->property("windowCapIcon").value<QIcon>();
	case OBS_ICON_TYPE_GAME_CAPTURE:
		return main_window->property("gameCapIcon").value<QIcon>();
	case OBS_ICON_TYPE_CAMERA:
		return main_window->property("cameraIcon").value<QIcon>();
	case OBS_ICON_TYPE_TEXT:
		return main_window->property("textIcon").value<QIcon>();
	case OBS_ICON_TYPE_MEDIA:
		return main_window->property("mediaIcon").value<QIcon>();
	case OBS_ICON_TYPE_BROWSER:
		return main_window->property("browserIcon").value<QIcon>();
	case OBS_ICON_TYPE_CUSTOM:
		if (!id || !*id) {
			return main_window->property("defaultIcon").value<QIcon>();
		}
		if (obs_frontend_is_theme_dark()) {
			if (!obs_source_get_dark_icon_func_initialized) {
#ifdef _WIN32
				void *dl = os_dlopen("obs");
#else
				void *dl = dlopen(nullptr, RTLD_LAZY);
#endif
				obs_source_get_dark_icon_func =
					(const char *(*)(const char *))os_dlsym(dl, "obs_source_get_dark_icon");
				os_dlclose(dl);
				obs_source_get_dark_icon_func_initialized = true;
			}
			if (obs_source_get_dark_icon_func) {
				const char *path = obs_source_get_dark_icon_func(id);
				if (path && *path) {
					QIcon icon(path);
					bfree((void *)path);
					return icon;
				} else if (path) {
					bfree((void *)path);
				}
			}
		} else {
			if (!obs_source_get_light_icon_func_initialized) {
#ifdef _WIN32
				void *dl = os_dlopen("obs");
#else
				void *dl = dlopen(nullptr, RTLD_LAZY);
#endif
				obs_source_get_light_icon_func =
					(const char *(*)(const char *))os_dlsym(dl, "obs_source_get_light_icon");
				os_dlclose(dl);
				obs_source_get_light_icon_func_initialized = true;
			}
			if (obs_source_get_light_icon_func) {
				const char *path = obs_source_get_light_icon_func(id);
				if (path && *path) {
					QIcon icon(path);
					bfree((void *)path);
					return icon;
				} else if (path) {
					bfree((void *)path);
				}
			}
		}
		return main_window->property("defaultIcon").value<QIcon>();
	case OBS_ICON_TYPE_PROCESS_AUDIO_OUTPUT:
		return main_window->property("audioProcessOutputIcon").value<QIcon>();
	default:
		return main_window->property("defaultIcon").value<QIcon>();
	}
}

} // namespace

QIcon sceneIcon()
{
	return property("sceneIcon");
}

QIcon groupIcon()
{
	return property("groupIcon");
}

QIcon defaultIcon()
{
	return property("defaultIcon");
}

QIcon imageIcon()
{
	return iconOf(OBS_ICON_TYPE_IMAGE, nullptr);
}

QIcon sourceTypeIcon(const QString &sourceType)
{
	const QByteArray id = sourceType.toUtf8();
	return iconOf(obs_source_get_icon_type(id.constData()), id.constData());
}

} // namespace fiji::obs
