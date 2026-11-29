#include "properties-dock.hpp"

#include "../controller/properties-controller.hpp"
#include "property-form-widget.hpp"
#include "text.hpp"

#include <QHBoxLayout>
#include <QLabel>
#include <QScrollArea>
#include <QVBoxLayout>

namespace fiji::view {

PropertiesDock::PropertiesDock(controller::PropertiesController &controller, QWidget *parent)
	: QFrame(parent),
	  controller_(controller)
{
	auto outer = new QVBoxLayout(this);
	auto scroll = new QScrollArea;
	scroll->setWidgetResizable(true);
	scroll->setLineWidth(0);
	scroll->setFrameShape(QFrame::NoFrame);
	outer->addWidget(scroll);

	auto content = new QWidget;
	content->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	auto inner = new QVBoxLayout(content);
	scroll->setWidget(content);

	auto header = new QHBoxLayout();
	header->setContentsMargins(0, 0, 0, 0);
	title_ = new QLabel(moduleText("NoSourceSelected"));
	header->addWidget(title_);
	type_ = new QLabel();
	type_->setAlignment(Qt::AlignRight);
	header->addWidget(type_, Qt::AlignRight);
	inner->addLayout(header);

	form_ = new PropertyFormWidget;
	inner->addWidget(form_);

	connect(form_, &PropertyFormWidget::valueChanged, this,
		[this](const QString &field, const QVariant &value) { controller_.setValue(field, value); });
	connect(form_, &PropertyFormWidget::pressed, this, [this](const QString &field) { controller_.press(field); });
	connect(&controller_, &controller::PropertiesController::formChanged, this, &PropertiesDock::rebuild);
	connect(&controller_, &controller::PropertiesController::visibilityChanged, form_, &PropertyFormWidget::applyVisibility);
	rebuild();
}

void PropertiesDock::rebuild()
{
	const auto &form = controller_.form();
	if (!form.hasSource) {
		title_->setText(moduleText("NoSourceSelected"));
		type_->setText(QString());
		form_->clear();
		return;
	}
	title_->setText(form.title);
	type_->setText(form.typeName);
	form_->setFields(form.fields, form.darkTheme);
}

} // namespace fiji::view
