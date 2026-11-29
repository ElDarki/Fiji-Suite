#pragma once

// VIEW layer: widgets that show a live OBS picture. The view asks for them by id and the app makes them (an OBS
// display drawing that canvas), so views never touch OBS rendering. Without a factory they are empty widgets.

#include <QString>

#include <functional>

class QWidget;
class QMainWindow;

namespace fiji::view {

enum class PictureKind { Canvas, Source };
// `black`: a black background instead of the theme's (projectors)
using PictureFactory = std::function<QWidget *(PictureKind kind, const QString &id, bool black, QWidget *parent)>;
void setPictureFactory(PictureFactory factory);
QWidget *canvasPicture(const QString &canvasId, QWidget *parent, bool black = false); // a canvas's program
QWidget *sourcePicture(const QString &sourceUuid, QWidget *parent, bool black = false);

// OBS's main window, for views that place themselves in it or find its docks (set by the app).
void setMainWindow(QMainWindow *window);
QMainWindow *mainWindow();

} // namespace fiji::view
