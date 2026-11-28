#pragma once

// VIEW layer: a settings form drawn from a model::PropertyForm's fields (check boxes, spin boxes and sliders, text,
// lists, groups, colours, buttons, paths), as OBS's own properties view draws them. It reports changes by field
// name; whoever owns the form (a controller) applies them and may say which fields to show or hide.

#include "../model/property-form.hpp"

#include <QHash>
#include <QWidget>

class QFormLayout;

namespace fiji::view {

class PropertyFormWidget : public QWidget {
	Q_OBJECT

public:
	explicit PropertyFormWidget(QWidget *parent = nullptr);

	void setFields(const QList<model::Field> &fields, bool darkTheme);
	void clear();
	void applyVisibility(const QHash<QString, bool> &changes);

signals:
	void valueChanged(const QString &field, const QVariant &value);
	void pressed(const QString &field);

private:
	void addField(const model::Field &field, QFormLayout *layout);
	void place(const model::Field &field, QFormLayout *layout, QWidget *label, QWidget *widget);

	QFormLayout *layout_;
	bool darkTheme_ = false;
	struct Placed {
		QWidget *label = nullptr;
		QWidget *widget = nullptr;
	};
	QHash<QString, Placed> placed_;
};

} // namespace fiji::view
