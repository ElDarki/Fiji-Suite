#include "encoding.hpp"

namespace fiji::model {

bool audioEncoderFitsStream(const EncoderType &type)
{
	return type.codec.compare(QStringLiteral("aac"), Qt::CaseInsensitive) == 0 ||
	       type.codec.compare(QStringLiteral("opus"), Qt::CaseInsensitive) == 0;
}

bool videoEncoderFitsStream(const EncoderType &type)
{
	for (const char *codec : {"h264", "hevc", "av1"}) {
		if (type.codec.compare(QString::fromUtf8(codec), Qt::CaseInsensitive) == 0) {
			return true;
		}
	}
	return false;
}

QString FfmpegFormat::firstExtension() const
{
	return extensions.section(QLatin1Char(','), 0, 0);
}

QString FfmpegCodec::label() const
{
	return longName.isEmpty() ? name : QStringLiteral("%1 - %2").arg(name, longName);
}

} // namespace fiji::model
