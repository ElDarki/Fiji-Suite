#include "property-form-widget.hpp"

#include "color.hpp"
#include "text.hpp"
#include "widgets/double-slider.hpp"
#include "widgets/focus-scroll-spinbox.hpp"
#include "widgets/slider-ignore-scroll.hpp"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDesktopServices>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QUrl>

namespace fiji::view {

using model::Field;
using model::FieldKind;

PropertyFormWidget::PropertyFormWidget(QWidget *parent) : QWidget(parent), layout_(new QFormLayout(this))
{
	layout_->setContentsMargins(0, 0, 0, 0);
}

void PropertyFormWidget::clear()
{
	for (int i = layout_->rowCount() - 1; i >= 0; i--) {
		layout_->removeRow(i);
	}
	placed_.clear();
}

void PropertyFormWidget::setFields(const QList<Field> &fields, bool darkTheme)
{
	clear();
	darkTheme_ = darkTheme;
	for (const auto &field : fields) {
		addField(field, layout_);
	}
}

void PropertyFormWidget::applyVisibility(const QHash<QString, bool> &changes)
{
	for (auto it = changes.constBegin(); it != changes.constEnd(); ++it) {
		const auto placed = placed_.value(it.key());
		if (placed.widget) {
			placed.widget->setVisible(it.value());
		}
		if (placed.label) {
			placed.label->setVisible(it.value());
		}
	}
}

void PropertyFormWidget::place(const Field &field, QFormLayout *layout, QWidget *label, QWidget *widget)
{
	if (label) {
		layout->addRow(label, widget);
	} else {
		layout->addRow(widget);
	}
	if (!field.visible) {
		widget->setVisible(false);
		if (label) {
			label->setVisible(false);
		}
	}
	placed_.insert(field.name, {label, widget});
}

void PropertyFormWidget::addField(const Field &field, QFormLayout *layout)
{
	const QString name = field.name;
	auto changed = [this, name](const QVariant &value) { emit valueChanged(name, value); };

	switch (field.kind) {
	case FieldKind::Bool: {
		auto box = new QCheckBox(field.label);
		box->setChecked(field.value.toBool());
		connect(box, &QCheckBox::toggled, this, [changed](bool on) { changed(on); });
		place(field, layout, nullptr, box);
		break;
	}
	case FieldKind::Int: {
		auto spin = new FocusScrollSpinBox();
		spin->setEnabled(field.enabled);
		spin->setMinimum(int(field.min));
		spin->setMaximum(int(field.max));
		spin->setSingleStep(int(field.step));
		spin->setValue(int(field.value.toLongLong()));
		spin->setToolTip(field.tooltip);
		spin->setSuffix(field.suffix);
		QWidget *widget = spin;
		if (field.slider) {
			widget = new QWidget;
			auto row = new QHBoxLayout(widget);
			auto slider = new SliderIgnoreScroll();
			slider->setMinimum(int(field.min));
			slider->setMaximum(int(field.max));
			slider->setPageStep(int(field.step));
			slider->setValue(int(field.value.toLongLong()));
			slider->setOrientation(Qt::Horizontal);
			slider->setEnabled(field.enabled);
			row->addWidget(slider);
			row->addWidget(spin);
			connect(slider, &QSlider::valueChanged, spin, &QSpinBox::setValue);
			connect(spin, &QSpinBox::valueChanged, slider, &QSlider::setValue);
		}
		connect(spin, &QSpinBox::valueChanged, this, [changed](int v) { changed(qlonglong(v)); });
		place(field, layout, new QLabel(field.label), widget);
		break;
	}
	case FieldKind::Float: {
		auto spin = new FocusScrollDoubleSpinBox();
		spin->setEnabled(field.enabled);
		spin->setMinimum(field.min);
		spin->setMaximum(field.max);
		spin->setSingleStep(field.step);
		spin->setValue(field.value.toDouble());
		spin->setToolTip(field.tooltip);
		spin->setSuffix(field.suffix);
		QWidget *widget = spin;
		if (field.slider) {
			widget = new QWidget;
			auto row = new QHBoxLayout(widget);
			auto slider = new DoubleSlider();
			slider->setDoubleConstraints(field.min, field.max, field.step, field.value.toDouble());
			slider->setOrientation(Qt::Horizontal);
			slider->setEnabled(field.enabled);
			row->addWidget(slider);
			row->addWidget(spin);
			connect(slider, &DoubleSlider::valueChanged, spin, &QDoubleSpinBox::setValue);
			connect(spin, &QDoubleSpinBox::valueChanged, slider, &DoubleSlider::setValue);
		}
		connect(spin, &QDoubleSpinBox::valueChanged, this, [changed](double v) { changed(v); });
		place(field, layout, new QLabel(field.label), widget);
		break;
	}
	case FieldKind::MultilineText: {
		auto edit = new QPlainTextEdit;
		edit->document()->setDefaultStyleSheet("font { white-space: pre; }");
		edit->setTabStopDistance(40);
		edit->setPlainText(field.value.toString());
		connect(edit, &QPlainTextEdit::textChanged, this, [changed, edit] { changed(edit->toPlainText()); });
		place(field, layout, new QLabel(field.label), edit);
		break;
	}
	case FieldKind::Info: {
		auto info = new QLabel(field.value.toString());
		QLabel *label = nullptr;
		if (info->text().isEmpty() && field.tooltip.isEmpty()) {
			info->setText(field.label);
		} else {
			label = new QLabel(field.label);
		}
		if (!field.tooltip.isEmpty() && !info->text().isEmpty()) {
			const QString icon = !darkTheme_ ? QStringLiteral(":/res/images/help.svg")
							 : QStringLiteral(":/res/images/help_light.svg");
			info->setText(QStringLiteral("<html>%1 <img src='%2' style=' vertical-align: bottom; ' /></html>")
					      .arg(info->text(), icon));
			info->setToolTip(field.tooltip);
		} else if (!field.tooltip.isEmpty()) {
			info->setText(field.tooltip);
		}
		info->setOpenExternalLinks(true);
		info->setWordWrap(field.wordWrap);
		if (field.level == model::InfoLevel::Warning) {
			info->setProperty("class", "text-warning");
		} else if (field.level == model::InfoLevel::Error) {
			info->setProperty("class", "text-danger");
		}
		place(field, layout, label, info);
		break;
	}
	case FieldKind::Text:
	case FieldKind::Password: {
		auto edit = new QLineEdit();
		edit->setText(field.value.toString());
		if (field.kind == FieldKind::Password) {
			edit->setEchoMode(QLineEdit::Password);
		}
		connect(edit, &QLineEdit::textChanged, this, [changed](const QString &text) { changed(text); });
		place(field, layout, new QLabel(field.label), edit);
		break;
	}
	case FieldKind::List: {
		auto combo = new QComboBox();
		combo->setMaxVisibleItems(40);
		combo->setToolTip(field.tooltip);
		for (const auto &item : field.items) {
			combo->addItem(item.label, item.value);
		}
		const bool editableText = field.editable && field.format == model::ListFormat::String;
		if (field.editable) {
			combo->setEditable(true);
		}
		if (editableText) {
			combo->lineEdit()->setText(field.value.toString());
			connect(combo, &QComboBox::currentTextChanged, this, [changed](const QString &text) { changed(text); });
		} else {
			const int index = combo->findData(field.value);
			if (index != -1) {
				combo->setCurrentIndex(index);
			}
			connect(combo, &QComboBox::currentIndexChanged, this, [changed, combo] { changed(combo->currentData()); });
		}
		place(field, layout, new QLabel(field.label), combo);
		break;
	}
	case FieldKind::Group: {
		auto group = new QGroupBox(field.label);
		group->setCheckable(field.checkable);
		group->setChecked(field.checkable ? field.value.toBool() : true);
		group->setAccessibleName("group");
		group->setEnabled(field.enabled);
		auto inner = new QFormLayout;
		group->setLayout(inner);
		place(field, layout, nullptr, group);
		for (const auto &child : field.children) {
			addField(child, inner);
		}
		connect(group, &QGroupBox::toggled, this, [changed](bool on) { changed(on); });
		break;
	}
	case FieldKind::Color:
	case FieldKind::ColorAlpha: {
		const bool alpha = field.kind == FieldKind::ColorAlpha;
		const QColor::NameFormat format = alpha ? QColor::HexArgb : QColor::HexRgb;
		QColor color = color_from_int(field.value.toLongLong());
		if (!alpha) {
			color.setAlpha(255);
		}
		auto button = new QPushButton(obsText("Basic.PropertiesWindow.SelectColor"));
		button->setEnabled(field.enabled);
		auto swatch = new QLabel;
		swatch->setEnabled(field.enabled);
		swatch->setFrameStyle(QFrame::Sunken | QFrame::Panel);
		swatch->setAutoFillBackground(true);
		swatch->setAlignment(Qt::AlignCenter);
		swatch->setToolTip(field.label);
		auto paint = [swatch, format](const QColor &c) {
			const QPalette palette(c);
			swatch->setText(c.name(format));
			swatch->setPalette(palette);
			swatch->setStyleSheet(QStringLiteral("background-color :%1; color: %2;")
						      .arg(palette.color(QPalette::Window).name(format))
						      .arg(palette.color(QPalette::WindowText).name(format)));
		};
		paint(color);
		auto widget = new QWidget;
		auto row = new QHBoxLayout(widget);
		row->setContentsMargins(0, 0, 0, 0);
		row->addWidget(swatch);
		row->addWidget(button);
		auto current = std::make_shared<QColor>(color_from_int(field.value.toLongLong()));
		const QString title = field.label;
		connect(button, &QPushButton::clicked, this, [this, changed, paint, alpha, current, title] {
			QColorDialog::ColorDialogOptions options;
			if (alpha) {
				options |= QColorDialog::ShowAlphaChannel;
			}
#ifdef __linux__
			options |= QColorDialog::DontUseNativeDialog; // the native one can hang on Ubuntu
#endif
			QColor picked = QColorDialog::getColor(*current, this, title, options);
			if (!picked.isValid()) {
				return;
			}
			if (!alpha) {
				picked.setAlpha(255);
			}
			if (picked == *current) {
				return;
			}
			*current = picked;
			paint(picked);
			changed(qlonglong(color_to_int(picked)));
		});
		place(field, layout, new QLabel(field.label), widget);
		break;
	}
	case FieldKind::Button: {
		auto button = new QPushButton(field.label);
		button->setEnabled(field.enabled);
		const QString url = field.url;
		connect(button, &QPushButton::clicked, this, [this, name, url] {
			if (url.isEmpty()) {
				emit pressed(name);
				return;
			}
			if (!model::isOpenableUrl(url)) {
				return;
			}
			QString message = obsText("Basic.PropertiesView.UrlButton.Text") + "\n\n" +
					  obsText("Basic.PropertiesView.UrlButton.Text.Url").arg(url);
			if (QMessageBox::question(this, obsText("Basic.PropertiesView.UrlButton.OpenUrl"), message,
						  QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
				QDesktopServices::openUrl(QUrl(url, QUrl::StrictMode));
			}
		});
		place(field, layout, nullptr, button);
		break;
	}
	case FieldKind::Path: {
		auto edit = new QLineEdit();
		edit->setText(field.value.toString());
		edit->setReadOnly(true);
		edit->setToolTip(field.tooltip);
		auto button = new QPushButton(obsText("Browse"));
		auto widget = new QWidget;
		auto row = new QHBoxLayout(widget);
		row->addWidget(edit);
		row->addWidget(button);
		const Field f = field;
		connect(button, &QPushButton::clicked, this, [this, f, edit, changed] {
			const QString start = edit->text().isEmpty() ? f.defaultPath : edit->text();
			QString path;
			if (f.pathKind == model::PathKind::Directory) {
				path = QFileDialog::getExistingDirectory(this, f.label, start,
									 QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
			} else if (f.pathKind == model::PathKind::File) {
				path = QFileDialog::getOpenFileName(this, f.label, start, f.filter);
			} else {
				path = QFileDialog::getSaveFileName(this, f.label, start, f.filter);
			}
			if (path.isEmpty()) {
				return;
			}
			edit->setText(path);
			changed(path);
		});
		place(field, layout, new QLabel(field.label), widget);
		break;
	}
	case FieldKind::Unsupported:
		break;
	}
}

} // namespace fiji::view
