#include "frontend-settings.hpp"

#include <obs-frontend-api.h>
#include <util/config-file.h>

namespace fiji::obs {

namespace {
bool basicWindow(const char *key)
{
	config_t *config = obs_frontend_get_user_config();
	return config && config_get_bool(config, "BasicWindow", key);
}
} // namespace

bool warnBeforeStartingStream()
{
	return basicWindow("WarnBeforeStartingStream");
}

bool warnBeforeStoppingStream()
{
	return basicWindow("WarnBeforeStoppingStream");
}

bool warnBeforeStoppingRecord()
{
	return basicWindow("WarnBeforeStoppingRecord");
}

} // namespace fiji::obs
