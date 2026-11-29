#pragma once

// MODEL layer: what the output settings store about encoding, in plain data. The numbers are OBS's own (they are
// what the profile saves); obs/settings-catalog.cpp checks each against libobs at compile time.

#include <QList>
#include <QString>

namespace fiji::model {

// video_format
namespace VideoFormat {
constexpr int None = 0, I420 = 1, NV12 = 2, BGRA = 7, I444 = 10, I010 = 17, P010 = 18, P216 = 22, P416 = 23;
}
// video_colorspace
namespace ColorSpace {
constexpr int Default = 0, Rec601 = 1, Rec709 = 2, SRGB = 3, Rec2100PQ = 4, Rec2100HLG = 5;
}
// video_range_type
namespace ColorRange {
constexpr int Default = 0, Partial = 1, Full = 2;
}
// obs_scale_type
namespace ScaleType {
constexpr int Disable = 0, Point = 1, Bicubic = 2, Bilinear = 3, Lanczos = 4, Area = 5;
}
constexpr int MaxAudioMixes = 6;
constexpr int MaxOutputVideoEncoders = 10;

// An encoder OBS offers (not deprecated or internal).
struct EncoderType {
	QString id;
	QString name;  // display name
	QString codec; // "h264", "aac", ...
};
// For a stream (or an output with no type), only AAC and Opus audio encoders work.
bool audioEncoderFitsStream(const EncoderType &type);
// ... and only H.264, HEVC and AV1 video encoders.
bool videoEncoderFitsStream(const EncoderType &type);

// The FFmpeg output's formats and encoders (libavformat / libavcodec).
struct FfmpegFormat {
	QString name, mimeType, longName, extensions;
	bool audio = false, video = false;
	QString firstExtension() const; // "mp4" from "mp4,m4v"
};
struct FfmpegCodec {
	QString name, longName;
	int id = 0;
	bool video = false;
	bool isDefault = false; // the format's default codec
	QString label() const;  // "name - long name"
};

// OBS's main video settings (Settings → Video).
struct MainVideo {
	int outputWidth = 0, outputHeight = 0;
	double fps = 0;
};

// A canvas as the settings see it.
struct CanvasInfo {
	QString name;
	int width = 0, height = 0; // 0: unknown
};

} // namespace fiji::model
