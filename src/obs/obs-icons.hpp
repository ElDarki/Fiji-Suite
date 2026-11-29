#pragma once

// OBS adapter: the icons OBS's theme gives scenes, groups and each source type (its main window's icon properties,
// or a plugin source type's own dark/light icon). The app hands them to the view (view::setIconSource).

#include <QIcon>
#include <QString>

namespace fiji::obs {

QIcon sceneIcon();
QIcon groupIcon();
QIcon imageIcon();
QIcon defaultIcon();
QIcon sourceTypeIcon(const QString &sourceType);

} // namespace fiji::obs
