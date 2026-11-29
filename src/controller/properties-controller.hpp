#pragma once

// CONTROLLER layer: what the Properties dock does with the form it shows: change a value, press a button. The form
// itself comes from obs::PropertySession, passed on as it changes.

#include "../model/property-form.hpp"

#include <QObject>

namespace fiji::obs {
class PropertySession;
}

namespace fiji::controller {

class PropertiesController : public QObject {
	Q_OBJECT

public:
	explicit PropertiesController(obs::PropertySession &session, QObject *parent = nullptr);

	const model::PropertyForm &form() const;
	void setValue(const QString &field, const QVariant &value);
	void press(const QString &field);

signals:
	void formChanged(const fiji::model::PropertyForm &form);
	void visibilityChanged(const QHash<QString, bool> &changes);

private:
	obs::PropertySession &session_;
};

} // namespace fiji::controller
