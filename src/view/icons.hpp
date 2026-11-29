#pragma once

// VIEW layer: icons. The plain ones are made here; the ones OBS's theme decides (scenes, groups, each source type)
// come from a source the composition installs at load (obs::obsIcon), so views never ask OBS themselves.

#include <QColor>
#include <QIcon>
#include <QString>
#include <functional>

namespace fiji::view {

enum class ObsIcon { Scene, Group, Image, SourceType, Default };
using IconSource = std::function<QIcon(ObsIcon kind, const QString &sourceType)>;
void setIconSource(IconSource source);

QIcon sceneIcon();
QIcon groupIcon();
QIcon imageIcon();
QIcon defaultIcon(); // OBS's icon for things without one of their own
QIcon sourceTypeIcon(const QString &sourceType); // OBS's icon for a source type ("image_source", "browser_source", ...)

QIcon twoStateIcon(const QString &fileOn, const QString &fileOff);
QIcon platformIcon(const QString &server); // the streaming platform's logo, from the ingest address
QIcon emojiIcon(const QString &text, const QColor &color);

} // namespace fiji::view
