#include "property-session.hpp"

#include <obs-frontend-api.h>
#include <obs.hpp>

#include <QMetaObject>

namespace fiji::obs {

namespace {

model::Field fieldOf(obs_property_t *property, obs_data_t *settings);

// The fields of a properties list, in order. Each property's "modified" callback runs right after its field is
// read, as OBS's own properties view does, so later fields see the visibility it sets.
QList<model::Field> fieldsOf(obs_properties_t *properties, obs_data_t *settings)
{
	QList<model::Field> fields;
	for (obs_property_t *property = obs_properties_first(properties); property; obs_property_next(&property)) {
		fields.append(fieldOf(property, settings));
		obs_property_modified(property, settings);
	}
	return fields;
}

model::Field fieldOf(obs_property_t *property, obs_data_t *settings)
{
	model::Field f;
	const char *name = obs_property_name(property);
	f.name = QString::fromUtf8(name);
	f.label = QString::fromUtf8(obs_property_description(property));
	f.tooltip = QString::fromUtf8(obs_property_long_description(property));
	f.visible = obs_property_visible(property);
	f.enabled = obs_property_enabled(property);

	switch (obs_property_get_type(property)) {
	case OBS_PROPERTY_BOOL:
		f.kind = model::FieldKind::Bool;
		f.value = obs_data_get_bool(settings, name);
		break;
	case OBS_PROPERTY_INT:
		f.kind = model::FieldKind::Int;
		f.slider = obs_property_int_type(property) == OBS_NUMBER_SLIDER;
		f.min = obs_property_int_min(property);
		f.max = obs_property_int_max(property);
		f.step = obs_property_int_step(property);
		f.suffix = QString::fromUtf8(obs_property_int_suffix(property));
		f.value = qlonglong(obs_data_get_int(settings, name));
		break;
	case OBS_PROPERTY_FLOAT:
		f.kind = model::FieldKind::Float;
		f.slider = obs_property_float_type(property) == OBS_NUMBER_SLIDER;
		f.min = obs_property_float_min(property);
		f.max = obs_property_float_max(property);
		f.step = obs_property_float_step(property);
		f.suffix = QString::fromUtf8(obs_property_float_suffix(property));
		f.value = obs_data_get_double(settings, name);
		break;
	case OBS_PROPERTY_TEXT: {
		const auto textType = obs_property_text_type(property);
		f.value = QString::fromUtf8(obs_data_get_string(settings, name));
		if (textType == OBS_TEXT_MULTILINE) {
			f.kind = model::FieldKind::MultilineText;
		} else if (textType == OBS_TEXT_INFO) {
			f.kind = model::FieldKind::Info;
			const auto info = obs_property_text_info_type(property);
			f.level = info == OBS_TEXT_INFO_WARNING ? model::InfoLevel::Warning
				  : info == OBS_TEXT_INFO_ERROR ? model::InfoLevel::Error
								  : model::InfoLevel::Normal;
			f.wordWrap = obs_property_text_info_word_wrap(property);
		} else {
			f.kind = textType == OBS_TEXT_PASSWORD ? model::FieldKind::Password : model::FieldKind::Text;
		}
		break;
	}
	case OBS_PROPERTY_LIST: {
		f.kind = model::FieldKind::List;
		const auto format = obs_property_list_format(property);
		f.format = format == OBS_COMBO_FORMAT_INT     ? model::ListFormat::Int
			   : format == OBS_COMBO_FORMAT_FLOAT ? model::ListFormat::Float
							      : model::ListFormat::String;
		f.editable = obs_property_list_type(property) == OBS_COMBO_TYPE_EDITABLE;
		const size_t count = obs_property_list_item_count(property);
		for (size_t i = 0; i < count; i++) {
			QVariant value;
			if (format == OBS_COMBO_FORMAT_INT) {
				value = qlonglong(obs_property_list_item_int(property, i));
			} else if (format == OBS_COMBO_FORMAT_FLOAT) {
				value = obs_property_list_item_float(property, i);
			} else if (format == OBS_COMBO_FORMAT_STRING) {
				value = QString::fromUtf8(obs_property_list_item_string(property, i));
			}
			f.items.append({QString::fromUtf8(obs_property_list_item_name(property, i)), value});
		}
		if (format == OBS_COMBO_FORMAT_INT) {
			f.value = qlonglong(obs_data_get_int(settings, name));
		} else if (format == OBS_COMBO_FORMAT_FLOAT) {
			f.value = obs_data_get_double(settings, name);
		} else if (format == OBS_COMBO_FORMAT_STRING) {
			f.value = QString::fromUtf8(obs_data_get_string(settings, name));
		}
		break;
	}
	case OBS_PROPERTY_GROUP:
		f.kind = model::FieldKind::Group;
		f.checkable = obs_property_group_type(property) == OBS_GROUP_CHECKABLE;
		f.value = f.checkable ? obs_data_get_bool(settings, name) : true;
		f.children = fieldsOf(obs_property_group_content(property), settings);
		break;
	case OBS_PROPERTY_COLOR:
	case OBS_PROPERTY_COLOR_ALPHA:
		f.kind = obs_property_get_type(property) == OBS_PROPERTY_COLOR ? model::FieldKind::Color
										: model::FieldKind::ColorAlpha;
		f.value = qlonglong(obs_data_get_int(settings, name));
		break;
	case OBS_PROPERTY_BUTTON:
		f.kind = model::FieldKind::Button;
		if (obs_property_button_type(property) == OBS_BUTTON_URL) {
			f.url = QString::fromUtf8(obs_property_button_url(property));
		}
		break;
	case OBS_PROPERTY_PATH: {
		f.kind = model::FieldKind::Path;
		const auto pathType = obs_property_path_type(property);
		f.pathKind = pathType == OBS_PATH_DIRECTORY ? model::PathKind::Directory
			     : pathType == OBS_PATH_FILE_SAVE ? model::PathKind::SaveFile
							      : model::PathKind::File;
		f.filter = QString::fromUtf8(obs_property_path_filter(property));
		f.defaultPath = QString::fromUtf8(obs_property_path_default_path(property));
		f.value = QString::fromUtf8(obs_data_get_string(settings, name));
		break;
	}
	default:
		f.kind = model::FieldKind::Unsupported; // fonts, editable lists, frame rates
		break;
	}
	return f;
}

// Each field's visibility as OBS says now.
void visibilityNow(obs_properties_t *properties, QHash<QString, bool> &out)
{
	for (obs_property_t *property = obs_properties_first(properties); property; obs_property_next(&property)) {
		out.insert(QString::fromUtf8(obs_property_name(property)), obs_property_visible(property));
		if (obs_property_get_type(property) == OBS_PROPERTY_GROUP) {
			if (obs_properties_t *content = obs_property_group_content(property)) {
				visibilityNow(content, out);
			}
		}
	}
}

} // namespace

// For the encoder forms (settings-catalog.cpp): a properties list as a form, and its fields' visibility now.
model::PropertyForm buildForm(obs_properties_t *properties, obs_data_t *settings)
{
	model::PropertyForm form;
	form.hasSource = true;
	form.darkTheme = obs_frontend_is_theme_dark();
	form.fields = fieldsOf(properties, settings);
	return form;
}

void visibilityOf(obs_properties_t *properties, QHash<QString, bool> &out)
{
	visibilityNow(properties, out);
}

PropertySession::PropertySession(QObject *parent) : QObject(parent) {}

PropertySession::~PropertySession()
{
	release();
}

void PropertySession::release()
{
	if (source_) {
		if (OBSSourceAutoRelease previous = obs_weak_source_get_source(source_)) {
			auto sh = obs_source_get_signal_handler(previous);
			signal_handler_disconnect(sh, "update_properties", update_properties, this);
			signal_handler_disconnect(sh, "remove", properties_remove, this);
			signal_handler_disconnect(sh, "destroy", properties_remove, this);
		}
		obs_weak_source_release(source_);
		source_ = nullptr;
	}
	if (properties_) {
		obs_properties_destroy(properties_);
		properties_ = nullptr;
	}
}

void PropertySession::show(obs_source_t *source)
{
	release();
	form_ = model::PropertyForm();
	form_.darkTheme = obs_frontend_is_theme_dark();
	if (!source) {
		visible_.clear();
		emit formChanged(form_);
		return;
	}
	source_ = obs_source_get_weak_source(source);
	form_.hasSource = true;
	form_.title = QString::fromUtf8(obs_source_get_name(source));
	if (obs_source_get_type(source) == OBS_SOURCE_TYPE_FILTER) {
		if (obs_source_t *parent = obs_filter_get_parent(source)) {
			form_.title = QString::fromUtf8(obs_source_get_name(parent)) + QStringLiteral(" → ") + form_.title;
		}
	}
	form_.typeName = QString::fromUtf8(obs_source_get_display_name(obs_source_get_id(source)));

	properties_ = obs_source_properties(source);
	if (properties_) {
		auto sh = obs_source_get_signal_handler(source);
		signal_handler_connect(sh, "update_properties", update_properties, this);
		signal_handler_connect(sh, "remove", properties_remove, this);
		signal_handler_connect(sh, "destroy", properties_remove, this);
		OBSDataAutoRelease settings = obs_source_get_settings(source);
		form_.fields = fieldsOf(properties_, settings);
	}
	visible_ = model::visibilityOf(form_.fields);
	emit formChanged(form_);
}

void PropertySession::setValue(const QString &field, const QVariant &value)
{
	if (!properties_ || !source_) {
		return;
	}
	obs_property_t *property = obs_properties_get(properties_, field.toUtf8().constData());
	OBSSourceAutoRelease source = obs_weak_source_get_source(source_);
	if (!property || !source) {
		return;
	}
	OBSDataAutoRelease settings = obs_source_get_settings(source);
	const QByteArray name = field.toUtf8();
	const char *n = name.constData();
	bool same = false;
	switch (obs_property_get_type(property)) {
	case OBS_PROPERTY_BOOL:
	case OBS_PROPERTY_GROUP:
		same = obs_data_get_bool(settings, n) == value.toBool();
		if (!same) {
			obs_data_set_bool(settings, n, value.toBool());
		}
		break;
	case OBS_PROPERTY_INT:
	case OBS_PROPERTY_COLOR:
	case OBS_PROPERTY_COLOR_ALPHA:
		same = obs_data_get_int(settings, n) == value.toLongLong();
		if (!same) {
			obs_data_set_int(settings, n, value.toLongLong());
		}
		break;
	case OBS_PROPERTY_FLOAT:
		same = obs_data_get_double(settings, n) == value.toDouble();
		if (!same) {
			obs_data_set_double(settings, n, value.toDouble());
		}
		break;
	case OBS_PROPERTY_LIST:
		switch (obs_property_list_format(property)) {
		case OBS_COMBO_FORMAT_INT:
			same = obs_data_get_int(settings, n) == value.toLongLong();
			if (!same) {
				obs_data_set_int(settings, n, value.toLongLong());
			}
			break;
		case OBS_COMBO_FORMAT_FLOAT:
			same = obs_data_get_double(settings, n) == value.toDouble();
			if (!same) {
				obs_data_set_double(settings, n, value.toDouble());
			}
			break;
		default:
			same = QString::fromUtf8(obs_data_get_string(settings, n)) == value.toString();
			if (!same) {
				obs_data_set_string(settings, n, value.toString().toUtf8().constData());
			}
			break;
		}
		break;
	default: // text, path
		same = QString::fromUtf8(obs_data_get_string(settings, n)) == value.toString();
		if (!same) {
			obs_data_set_string(settings, n, value.toString().toUtf8().constData());
		}
		break;
	}
	if (same) {
		return;
	}
	if (obs_property_modified(property, settings)) {
		refreshVisibility();
	}
	obs_source_update(source, settings);
}

void PropertySession::press(const QString &field)
{
	if (!properties_ || !source_) {
		return;
	}
	obs_property_t *property = obs_properties_get(properties_, field.toUtf8().constData());
	OBSSourceAutoRelease source = obs_weak_source_get_source(source_);
	if (property && obs_property_button_clicked(property, source)) {
		refreshVisibility();
	}
}

void PropertySession::refreshVisibility()
{
	QHash<QString, bool> now;
	visibilityNow(properties_, now);
	const auto changes = model::visibilityChanges(visible_, now);
	visible_ = now;
	if (!changes.isEmpty()) {
		emit visibilityChanged(changes);
	}
}

// ---- OBS's signals (any thread): the form is rebuilt on the UI thread -----------------------------------------
void PropertySession::update_properties(void *data, calldata_t *cd)
{
	auto self = static_cast<PropertySession *>(data);
	OBSSource source = static_cast<obs_source_t *>(calldata_ptr(cd, "source"));
	QMetaObject::invokeMethod(
		self,
		[self, source] {
			if (self->source_ && obs_weak_source_references_source(self->source_, source)) {
				self->show(source);
			}
		},
		Qt::QueuedConnection);
}

void PropertySession::properties_remove(void *data, calldata_t *cd)
{
	auto self = static_cast<PropertySession *>(data);
	auto source = static_cast<obs_source_t *>(calldata_ptr(cd, "source"));
	if (!self->source_ || !obs_weak_source_references_source(self->source_, source)) {
		return;
	}
	QMetaObject::invokeMethod(
		self,
		[self] {
			OBSSourceAutoRelease next = self->fallback ? self->fallback() : nullptr;
			if (next && self->source_ && obs_weak_source_references_source(self->source_, next)) {
				next = nullptr; // the selection is the source that went
			}
			self->show(next);
		},
		Qt::QueuedConnection);
}

} // namespace fiji::obs
