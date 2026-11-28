#pragma once

// VIEW layer: the Properties dock. The name and type of the shown source, and its settings form.

#include <QFrame>

class QLabel;

namespace fiji::controller {
class PropertiesController;
}

namespace fiji::view {

class PropertyFormWidget;

class PropertiesDock : public QFrame {
	Q_OBJECT

public:
	explicit PropertiesDock(controller::PropertiesController &controller, QWidget *parent = nullptr);

private:
	void rebuild();

	controller::PropertiesController &controller_;
	QLabel *title_ = nullptr;
	QLabel *type_ = nullptr;
	PropertyFormWidget *form_ = nullptr;
};

} // namespace fiji::view
