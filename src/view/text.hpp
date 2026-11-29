#pragma once

// VIEW layer: translated texts and the like, which the view may not ask OBS for itself. The composition (src/app)
// installs the sources at load: the plugin's locale (obs_module_text) and OBS's own (obs_frontend_get_locale_string).
// Until then, and for an unknown key, the key itself comes back, as OBS does.

#include <QString>
#include <functional>

namespace fiji::view {

using TextSource = std::function<QString(const char *key)>;

void setTextSources(TextSource module, TextSource obs);

QString moduleText(const char *key); // the plugin's own strings (data/locale)
QString obsText(const char *key);    // OBS's strings ("Add", "Rename", "Basic.TransitionDuration", ...)

} // namespace fiji::view
