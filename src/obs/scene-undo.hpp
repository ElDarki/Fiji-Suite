#pragma once

// OBS adapter: undo and redo for scene changes, the way OBS's own source list records them: a scene is saved with
// every source it holds before and after the change, and undoing loads the saved copy back. Free of obs.h.

#include <QString>

#include <string>

struct obs_scene;

namespace fiji::obs {

std::string backupScene(obs_scene *scene);
// OBS's undo/redo callback for a backupScene() copy.
void undoRedoScene(const char *json);
// True while undoRedoScene() is loading sources back.
bool undoingScene();
// Puts a change of `scene` between two backups on OBS's undo stack.
void addSceneUndo(const QString &name, const std::string &undo, const std::string &redo);
// Same for transform-only changes (obs_scene_save_transform_states copies).
void addTransformUndo(const QString &name, const std::string &undo, const std::string &redo);

} // namespace fiji::obs
