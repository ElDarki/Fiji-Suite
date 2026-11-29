#include "properties-controller.hpp"

#include "../obs/property-session.hpp"

namespace fiji::controller {

PropertiesController::PropertiesController(obs::PropertySession &session, QObject *parent)
	: QObject(parent),
	  session_(session)
{
	connect(&session_, &obs::PropertySession::formChanged, this, &PropertiesController::formChanged);
	connect(&session_, &obs::PropertySession::visibilityChanged, this, &PropertiesController::visibilityChanged);
}

const model::PropertyForm &PropertiesController::form() const
{
	return session_.form();
}

void PropertiesController::setValue(const QString &field, const QVariant &value)
{
	session_.setValue(field, value);
}

void PropertiesController::press(const QString &field)
{
	session_.press(field);
}

} // namespace fiji::controller
