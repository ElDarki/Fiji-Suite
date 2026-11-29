// OBS adapter: the FFmpeg output's formats and encoders, read from the libavformat / libavcodec OBS ships (loaded
// when first asked, so the plugin does not link FFmpeg itself). Part of obs/settings-catalog.hpp.

#include "settings-catalog.hpp"

#include <util/platform.h>

#include <QHash>

// The few libav types and functions used, as libav declares them (FFmpeg 7: avformat-61 / avcodec-61, and 62).
extern "C" {
typedef enum {
	AV_CLASS_CATEGORY_NA = 0,
	AV_CLASS_CATEGORY_INPUT,
	AV_CLASS_CATEGORY_OUTPUT,
	AV_CLASS_CATEGORY_MUXER,
	AV_CLASS_CATEGORY_DEMUXER,
	AV_CLASS_CATEGORY_ENCODER,
	AV_CLASS_CATEGORY_DECODER,
	AV_CLASS_CATEGORY_FILTER,
	AV_CLASS_CATEGORY_BITSTREAM_FILTER,
	AV_CLASS_CATEGORY_SWSCALER,
	AV_CLASS_CATEGORY_SWRESAMPLER,
	AV_CLASS_CATEGORY_DEVICE_VIDEO_OUTPUT = 40,
	AV_CLASS_CATEGORY_DEVICE_VIDEO_INPUT,
	AV_CLASS_CATEGORY_DEVICE_AUDIO_OUTPUT,
	AV_CLASS_CATEGORY_DEVICE_AUDIO_INPUT,
	AV_CLASS_CATEGORY_DEVICE_OUTPUT,
	AV_CLASS_CATEGORY_DEVICE_INPUT,
	AV_CLASS_CATEGORY_NB ///< not part of ABI/API
} AVClassCategory;

typedef struct AVClass {
	const char *class_name;
	const char *(*item_name)(void *ctx);
	const struct AVOption *option;
	int version;
	int log_level_offset_offset;
	int parent_log_context_offset;
	AVClassCategory category;
	AVClassCategory (*get_category)(void *ctx);
	int (*query_ranges)(struct AVOptionRanges **, void *obj, const char *key, int flags);
	void *(*child_next)(void *obj, void *prev);
	const struct AVClass *(*child_class_iterate)(void **iter);
} AVClass;

enum AVCodecID {
	AV_CODEC_ID_NONE,
};

struct AVCodecTag;

typedef struct AVOutputFormat {
	const char *name;
	const char *long_name;
	const char *mime_type;
	const char *extensions;        /**< comma-separated filename extensions */
	enum AVCodecID audio_codec;    /**< default audio codec */
	enum AVCodecID video_codec;    /**< default video codec */
	enum AVCodecID subtitle_codec; /**< default subtitle codec */
	int flags;
	const struct AVCodecTag *const *codec_tag;
	const AVClass *priv_class; ///< AVClass for the private context
} AVOutputFormat;

#ifdef __GNUC__
#define AV_GCC_VERSION_AT_LEAST(x, y) (__GNUC__ > (x) || __GNUC__ == (x) && __GNUC_MINOR__ >= (y))
#define AV_GCC_VERSION_AT_MOST(x, y)  (__GNUC__ < (x) || __GNUC__ == (x) && __GNUC_MINOR__ <= (y))
#else
#define AV_GCC_VERSION_AT_LEAST(x, y) 0
#define AV_GCC_VERSION_AT_MOST(x, y)  0
#endif

#if AV_GCC_VERSION_AT_LEAST(3, 1)
#define attribute_deprecated __attribute__((deprecated))
#elif defined(_MSC_VER)
#define attribute_deprecated __declspec(deprecated)
#else
#define attribute_deprecated
#endif

typedef struct AVRational {
	int num; ///< Numerator
	int den; ///< Denominator
} AVRational;

typedef struct AVProfile {
	int profile;
	const char *name; ///< short name for the profile
} AVProfile;

enum AVMediaType {
	AVMEDIA_TYPE_UNKNOWN = -1, ///< Usually treated as AVMEDIA_TYPE_DATA
	AVMEDIA_TYPE_VIDEO,
	AVMEDIA_TYPE_AUDIO,
	AVMEDIA_TYPE_DATA, ///< Opaque data information usually continuous
	AVMEDIA_TYPE_SUBTITLE,
	AVMEDIA_TYPE_ATTACHMENT, ///< Opaque data information usually sparse
	AVMEDIA_TYPE_NB
};

typedef struct AVCodec {
	const char *name;
	const char *long_name;
	enum AVMediaType type;
	enum AVCodecID id;
	int capabilities;
	uint8_t max_lowres;                                          ///< maximum value for lowres supported by the decoder
	attribute_deprecated const AVRational *supported_framerates; ///< @deprecated use avcodec_get_supported_config()
	attribute_deprecated const void *pix_fmts;                   ///< @deprecated use avcodec_get_supported_config()
	attribute_deprecated const int *supported_samplerates;       ///< @deprecated use avcodec_get_supported_config()
	attribute_deprecated const void *sample_fmts;                ///< @deprecated use avcodec_get_supported_config()
	const AVClass *priv_class;                                   ///< AVClass for the private context
	const AVProfile *profiles; ///< array of recognized profiles, or NULL if unknown, array is terminated by {AV_PROFILE_UNKNOWN}
	const char *wrapper_name;
} AVCodec;

static const AVOutputFormat *(*av_muxer_iterate)(void **opaque) = NULL;
static unsigned int (*av_codec_get_tag)(const struct AVCodecTag *const *tags, enum AVCodecID id) = NULL;
static const AVCodec *(*av_codec_iterate)(void **opaque) = NULL;
static int (*av_codec_is_encoder)(const AVCodec *codec) = NULL;
}

namespace fiji::obs {

namespace {

void *openFirst(const char *const names[])
{
	for (int i = 0; names[i]; i++) {
		if (void *handle = os_dlopen(names[i])) {
			return handle;
		}
	}
	return nullptr;
}

void loadAvformat()
{
	if (av_muxer_iterate && av_codec_get_tag) {
		return;
	}
	const char *const names[] = {
#ifdef __APPLE__
		"avformat-62.dylib", "avformat-61.dylib",
#endif
		"avformat-62", "avformat-61", nullptr};
	if (void *handle = openFirst(names)) {
		av_muxer_iterate = (const AVOutputFormat *(*)(void **))os_dlsym(handle, "av_muxer_iterate");
		av_codec_get_tag =
			(unsigned int (*)(const struct AVCodecTag *const *, enum AVCodecID))os_dlsym(handle, "av_codec_get_tag");
		os_dlclose(handle);
	}
}

void loadAvcodec()
{
	if (av_codec_iterate && av_codec_is_encoder) {
		return;
	}
	const char *const names[] = {
#ifdef __APPLE__
		"avcodec-62.dylib", "avcodec-61.dylib",
#endif
		"avcodec-62", "avcodec-61", nullptr};
	if (void *handle = openFirst(names)) {
		av_codec_iterate = (const AVCodec *(*)(void **))os_dlsym(handle, "av_codec_iterate");
		av_codec_is_encoder = (int (*)(const AVCodec *))os_dlsym(handle, "av_codec_is_encoder");
		os_dlclose(handle);
	}
}

// what encoders() needs to know of a format, by its name
struct FormatCodecs {
	AVCodecID audio, video;
	const struct AVCodecTag *const *tags;
};
QHash<QString, FormatCodecs> formatCodecs;

} // namespace

QList<model::FfmpegFormat> ffmpegFormats()
{
	QList<model::FfmpegFormat> formats;
	loadAvformat();
	if (!av_muxer_iterate) {
		return formats;
	}
	void *i = nullptr;
	const AVOutputFormat *f;
	while ((f = av_muxer_iterate(&i)) != nullptr) {
		if (f->priv_class && (f->priv_class->category == AV_CLASS_CATEGORY_DEVICE_VIDEO_OUTPUT ||
				      f->priv_class->category == AV_CLASS_CATEGORY_DEVICE_AUDIO_OUTPUT ||
				      f->priv_class->category == AV_CLASS_CATEGORY_DEVICE_OUTPUT)) {
			continue;
		}
		model::FfmpegFormat format;
		format.name = QString::fromUtf8(f->name);
		format.mimeType = QString::fromUtf8(f->mime_type ? f->mime_type : "");
		format.longName = QString::fromUtf8(f->long_name ? f->long_name : "");
		format.extensions = QString::fromUtf8(f->extensions ? f->extensions : "");
		format.audio = f->audio_codec != AV_CODEC_ID_NONE;
		format.video = f->video_codec != AV_CODEC_ID_NONE;
		if (!format.audio && !format.video) {
			continue;
		}
		formatCodecs.insert(format.name, {f->audio_codec, f->video_codec, f->codec_tag});
		formats.append(format);
	}
	return formats;
}

QList<model::FfmpegCodec> ffmpegEncoders(const QString &format, bool ignoreCompatibility)
{
	QList<model::FfmpegCodec> codecs;
	loadAvformat();
	loadAvcodec();
	auto found = formatCodecs.constFind(format);
	if (found == formatCodecs.constEnd() || !av_codec_iterate || !av_codec_is_encoder || !av_codec_get_tag) {
		return codecs;
	}
	const FormatCodecs f = found.value();
	const AVCodec *codec;
	void *i = nullptr;
	bool audioDefault = false, videoDefault = false;
	while ((codec = av_codec_iterate(&i)) != nullptr) {
		if (!av_codec_is_encoder(codec)) {
			continue;
		}
		// codecs the format can hold (or its defaults), unless compatibility is ignored
		if (!ignoreCompatibility && !av_codec_get_tag(f.tags, codec->id) && codec->id != f.video &&
		    codec->id != f.audio) {
			continue;
		}
		if (codec->type != AVMEDIA_TYPE_VIDEO && codec->type != AVMEDIA_TYPE_AUDIO) {
			continue;
		}
		model::FfmpegCodec c;
		c.name = QString::fromUtf8(codec->name);
		c.longName = QString::fromUtf8(codec->long_name ? codec->long_name : "");
		c.id = int(codec->id);
		c.video = codec->type == AVMEDIA_TYPE_VIDEO;
		bool &taken = c.video ? videoDefault : audioDefault;
		if (!taken && codec->id == (c.video ? f.video : f.audio)) {
			c.isDefault = true;
			taken = true;
		}
		codecs.append(c);
	}
	return codecs;
}

} // namespace fiji::obs
