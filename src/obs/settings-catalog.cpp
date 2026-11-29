#include "settings-catalog.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <obs.hpp>
#include <util/config-file.h>
#include <util/platform.h>

#include <QFile>
#include <QJsonDocument>

// The model's copies of OBS's numbers must stay OBS's.
static_assert(fiji::model::VideoFormat::None == VIDEO_FORMAT_NONE && fiji::model::VideoFormat::I420 == VIDEO_FORMAT_I420 &&
		      fiji::model::VideoFormat::NV12 == VIDEO_FORMAT_NV12 && fiji::model::VideoFormat::BGRA == VIDEO_FORMAT_BGRA &&
		      fiji::model::VideoFormat::I444 == VIDEO_FORMAT_I444 && fiji::model::VideoFormat::I010 == VIDEO_FORMAT_I010 &&
		      fiji::model::VideoFormat::P010 == VIDEO_FORMAT_P010 && fiji::model::VideoFormat::P216 == VIDEO_FORMAT_P216 &&
		      fiji::model::VideoFormat::P416 == VIDEO_FORMAT_P416,
	      "model::VideoFormat");
static_assert(fiji::model::ColorSpace::Default == VIDEO_CS_DEFAULT && fiji::model::ColorSpace::Rec601 == VIDEO_CS_601 &&
		      fiji::model::ColorSpace::Rec709 == VIDEO_CS_709 && fiji::model::ColorSpace::SRGB == VIDEO_CS_SRGB &&
		      fiji::model::ColorSpace::Rec2100PQ == VIDEO_CS_2100_PQ &&
		      fiji::model::ColorSpace::Rec2100HLG == VIDEO_CS_2100_HLG,
	      "model::ColorSpace");
static_assert(fiji::model::ColorRange::Default == VIDEO_RANGE_DEFAULT && fiji::model::ColorRange::Partial == VIDEO_RANGE_PARTIAL &&
		      fiji::model::ColorRange::Full == VIDEO_RANGE_FULL,
	      "model::ColorRange");
static_assert(fiji::model::ScaleType::Disable == OBS_SCALE_DISABLE && fiji::model::ScaleType::Point == OBS_SCALE_POINT &&
		      fiji::model::ScaleType::Bicubic == OBS_SCALE_BICUBIC &&
		      fiji::model::ScaleType::Bilinear == OBS_SCALE_BILINEAR &&
		      fiji::model::ScaleType::Lanczos == OBS_SCALE_LANCZOS && fiji::model::ScaleType::Area == OBS_SCALE_AREA,
	      "model::ScaleType");
static_assert(fiji::model::MaxAudioMixes == MAX_AUDIO_MIXES && fiji::model::MaxOutputVideoEncoders == MAX_OUTPUT_VIDEO_ENCODERS,
	      "model limits");

namespace fiji::obs {

model::Data toModel(obs_data_t *data)
{
	if (!data) {
		return model::Data::null();
	}
	return model::Data::fromJson(QJsonDocument::fromJson(QByteArray(obs_data_get_json(data))).object());
}

obs_data_t *toObs(const model::Data &data)
{
	if (data.isNull()) {
		return nullptr;
	}
	return obs_data_create_from_json(QJsonDocument(data.toJson()).toJson(QJsonDocument::Compact).constData());
}

QString mainCanvasName()
{
	OBSCanvasAutoRelease main = obs_get_main_canvas();
	return main ? QString::fromUtf8(obs_canvas_get_name(main)) : QString();
}

static model::CanvasInfo infoOf(obs_canvas_t *canvas)
{
	model::CanvasInfo info;
	info.name = QString::fromUtf8(obs_canvas_get_name(canvas));
	obs_video_info ovi;
	if (obs_canvas_get_video_info(canvas, &ovi)) {
		info.width = int(ovi.base_width);
		info.height = int(ovi.base_height);
	}
	return info;
}

QList<model::CanvasInfo> canvases()
{
	QList<model::CanvasInfo> out;
	obs_enum_canvases(
		[](void *param, obs_canvas_t *canvas) {
			if (!obs_canvas_removed(canvas) && strcmp(obs_canvas_get_name(canvas), "Components") != 0) {
				static_cast<QList<model::CanvasInfo> *>(param)->append(infoOf(canvas));
			}
			return true;
		},
		&out);
	return out;
}

model::CanvasInfo canvasNamed(const QString &name)
{
	OBSCanvasAutoRelease canvas = obs_get_canvas_by_name(name.toUtf8().constData());
	return canvas ? infoOf(canvas) : model::CanvasInfo{name};
}

model::MainVideo mainVideo()
{
	obs_video_info ovi = {};
	model::MainVideo v;
	if (obs_get_video_info(&ovi)) {
		v.outputWidth = int(ovi.output_width);
		v.outputHeight = int(ovi.output_height);
		v.fps = ovi.fps_den > 0 ? double(ovi.fps_num) / double(ovi.fps_den) : 0.0;
	}
	return v;
}

QStringList sourceNames()
{
	QStringList names;
	obs_enum_all_sources(
		[](void *param, obs_source_t *source) {
			if (!obs_obj_is_private(source)) {
				static_cast<QStringList *>(param)->append(QString::fromUtf8(obs_source_get_name(source)));
			}
			return true;
		},
		&names);
	return names;
}

QList<model::EncoderType> encoderTypes(bool video)
{
	QList<model::EncoderType> types;
	const char *id;
	size_t idx = 0;
	while (obs_enum_encoder_types(idx++, &id)) {
		if (obs_get_encoder_type(id) != (video ? OBS_ENCODER_VIDEO : OBS_ENCODER_AUDIO)) {
			continue;
		}
		if ((obs_get_encoder_caps(id) & (OBS_ENCODER_CAP_DEPRECATED | OBS_ENCODER_CAP_INTERNAL)) != 0) {
			continue;
		}
		types.append({QString::fromUtf8(id), QString::fromUtf8(obs_encoder_get_display_name(id)),
			      QString::fromUtf8(obs_get_encoder_codec(id))});
	}
	return types;
}

model::Data encoderDefaults(const QString &id)
{
	OBSDataAutoRelease defaults = obs_encoder_defaults(id.toUtf8().constData());
	if (!defaults) {
		return model::Data();
	}
	OBSDataAutoRelease values = obs_data_get_defaults(defaults);
	return toModel(values);
}

bool multitrackVideo()
{
	config_t *profile = obs_frontend_get_profile_config();
	return profile && config_get_bool(profile, "Stream1", "EnableMultitrackVideo");
}

bool customServerVodTrack()
{
	config_t *user = obs_frontend_get_user_config();
	return user && config_get_bool(user, "General", "EnableCustomServerVodTrack");
}

QString audioTrackName(int track)
{
	config_t *profile = obs_frontend_get_profile_config();
	const QByteArray key = QStringLiteral("Track%1Name").arg(track).toUtf8();
	const char *name = profile ? config_get_string(profile, "AdvOut", key.constData()) : nullptr;
	return QString::fromUtf8(name ? name : "");
}

bool userBool(const char *key)
{
	config_t *user = obs_frontend_get_user_config();
	return user && config_get_bool(user, "FijiSuite", key);
}

void setUserBool(const char *key, bool value)
{
	if (config_t *user = obs_frontend_get_user_config()) {
		config_set_bool(user, "FijiSuite", key, value);
		config_save_safe(user, "tmp", "bak");
	}
}

QString userString(const char *key)
{
	config_t *user = obs_frontend_get_user_config();
	const char *value = user ? config_get_string(user, "FijiSuite", key) : nullptr;
	return QString::fromUtf8(value ? value : "");
}

void setUserString(const char *key, const QString &value)
{
	if (config_t *user = obs_frontend_get_user_config()) {
		config_set_string(user, "FijiSuite", key, value.toUtf8().constData());
		config_save_safe(user, "tmp", "bak");
	}
}

static QJsonObject rtmpServicesFile(const char *file)
{
	obs_module_t *module = obs_get_module("rtmp-services");
	char *path = module ? obs_module_get_config_path(module, file) : nullptr;
	char *absolute = path ? os_get_abs_path_ptr(path) : nullptr;
	QJsonObject json;
	if (absolute) {
		QFile f(QString::fromUtf8(absolute));
		if (f.open(QIODevice::ReadOnly)) {
			json = QJsonDocument::fromJson(f.readAll()).object();
		}
	}
	bfree(absolute);
	bfree(path);
	return json;
}

model::DataArray streamServices()
{
	return model::DataArray::fromJson(rtmpServicesFile("services.json").value("services").toArray());
}

QList<QPair<QString, QString>> twitchIngests()
{
	QList<QPair<QString, QString>> ingests;
	for (const auto &v : rtmpServicesFile("twitch_ingests.json").value("ingests").toArray()) {
		const auto o = v.toObject();
		QString url = o.value("url_template").toString();
		url.replace(QStringLiteral("/{stream_key}"), QString());
		ingests.append({o.value("name").toString(), url});
	}
	return ingests;
}

// ---- encoder forms ------------------------------------------------------------------------------------------
// (the form building lives in property-session.cpp; this keeps an obs_data mirror of the shared settings)
model::PropertyForm buildForm(obs_properties_t *properties, obs_data_t *settings); // property-session.cpp
void visibilityOf(obs_properties_t *properties, QHash<QString, bool> &out);       // property-session.cpp

struct EncoderForm::Impl {
	obs_properties_t *properties = nullptr;
	OBSData mirror;
	model::Data settings = model::Data::null();
	QHash<QString, bool> visible;
	~Impl()
	{
		if (properties) {
			obs_properties_destroy(properties);
		}
	}
};

EncoderForm::EncoderForm(QObject *parent) : QObject(parent), d(std::make_unique<Impl>()) {}

EncoderForm::~EncoderForm() = default;

model::PropertyForm EncoderForm::build(const QString &encoder, model::Data settings)
{
	if (d->properties) {
		obs_properties_destroy(d->properties);
	}
	d->settings = settings;
	OBSDataAutoRelease mirror = toObs(settings);
	d->mirror = mirror.Get();
	d->properties = obs_get_encoder_properties(encoder.toUtf8().constData());
	model::PropertyForm form;
	if (d->properties) {
		form = buildForm(d->properties, d->mirror);
	}
	d->settings.apply(toModel(d->mirror)); // the callbacks may have set values
	d->visible = model::visibilityOf(form.fields);
	return form;
}

void EncoderForm::setValue(const QString &field, const QVariant &value)
{
	if (!d->properties || !d->mirror) {
		return;
	}
	obs_property_t *property = obs_properties_get(d->properties, field.toUtf8().constData());
	if (!property) {
		return;
	}
	const QByteArray name = field.toUtf8();
	switch (obs_property_get_type(property)) {
	case OBS_PROPERTY_BOOL:
	case OBS_PROPERTY_GROUP:
		obs_data_set_bool(d->mirror, name.constData(), value.toBool());
		break;
	case OBS_PROPERTY_INT:
	case OBS_PROPERTY_COLOR:
	case OBS_PROPERTY_COLOR_ALPHA:
		obs_data_set_int(d->mirror, name.constData(), value.toLongLong());
		break;
	case OBS_PROPERTY_FLOAT:
		obs_data_set_double(d->mirror, name.constData(), value.toDouble());
		break;
	case OBS_PROPERTY_LIST:
		if (obs_property_list_format(property) == OBS_COMBO_FORMAT_INT) {
			obs_data_set_int(d->mirror, name.constData(), value.toLongLong());
		} else if (obs_property_list_format(property) == OBS_COMBO_FORMAT_FLOAT) {
			obs_data_set_double(d->mirror, name.constData(), value.toDouble());
		} else {
			obs_data_set_string(d->mirror, name.constData(), value.toString().toUtf8().constData());
		}
		break;
	default:
		obs_data_set_string(d->mirror, name.constData(), value.toString().toUtf8().constData());
		break;
	}
	if (obs_property_modified(property, d->mirror)) {
		QHash<QString, bool> now;
		visibilityOf(d->properties, now);
		const auto changes = model::visibilityChanges(d->visible, now);
		d->visible = now;
		if (!changes.isEmpty()) {
			emit visibilityChanged(changes);
		}
	}
	d->settings.apply(toModel(d->mirror));
}

} // namespace fiji::obs
