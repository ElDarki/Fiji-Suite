#include "icons.hpp"

#include "../model/stream-platforms.hpp"

#include <QFont>
#include <QPainter>
#include <QPixmap>

namespace fiji::view {

namespace {
IconSource iconSource;

QIcon fromObs(ObsIcon kind, const QString &type = QString())
{
	return iconSource ? iconSource(kind, type) : QIcon();
}
} // namespace

void setIconSource(IconSource source)
{
	iconSource = std::move(source);
}

QIcon sceneIcon()
{
	return fromObs(ObsIcon::Scene);
}

QIcon groupIcon()
{
	return fromObs(ObsIcon::Group);
}

QIcon imageIcon()
{
	return fromObs(ObsIcon::Image);
}

QIcon defaultIcon()
{
	return fromObs(ObsIcon::Default);
}

QIcon sourceTypeIcon(const QString &sourceType)
{
	return fromObs(ObsIcon::SourceType, sourceType);
}

QIcon twoStateIcon(const QString &fileOn, const QString &fileOff)
{
	QIcon icon(fileOff);
	icon.addFile(fileOn, QSize(), QIcon::Normal, QIcon::On);
	return icon;
}

QIcon platformIcon(const QString &server)
{
	return QIcon(QStringLiteral(":/fiji/media/%1.png").arg(model::platformOf(server)));
}

QIcon emojiIcon(const QString &text, const QColor &color)
{
	QPixmap pixmap(32, 32);
	pixmap.fill(Qt::transparent);
	QPainter painter(&pixmap);
	QFont font = painter.font();
	font.setPixelSize(32);
	font.setBold(true);
	painter.setFont(font);
	painter.setPen(color);
	painter.drawText(pixmap.rect(), Qt::AlignCenter, text);
	return QIcon(pixmap);
}

} // namespace fiji::view
