#pragma once
// OBS layer: the canvas preview's editor. It draws the preview and program views of a Fiji canvas (the scene, the
// selection, handles, spacing helpers and labels) and turns mouse and key input on the preview into scene item
// edits: select, box-select, move, stretch, crop, rotate, nudge, with OBS's snapping. All libobs and graphics state
// lives in the .cpp; the dock hands it plain Qt input events and tells it what to show through CanvasEditorShared.

#include <QKeyEvent>
#include <QMouseEvent>
#include <QSize>
#include <QWheelEvent>

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

struct obs_scene;
struct obs_canvas;
struct obs_data;
struct obs_display;
struct obs_scene_item;

namespace fiji::obs {

// What the dock decides and the editor reads (both see the same object).
struct CanvasEditorShared {
	obs_data *settings = nullptr; // the canvas's settings; null for the main canvas
	obs_scene *scene = nullptr;   // the scene the preview shows and edits
	obs_canvas *canvas = nullptr;
	uint32_t canvas_width = 0;
	uint32_t canvas_height = 0;
	bool locked = false;
	bool drawSpacingHelpers = true;
	bool scrollMode = false;
	bool fixedScaling = false;
	bool studioMode = false;
	float zoom = 1.0f;
	float scrollX = 0.5f;
	float scrollY = 0.5f;
	float previewScale = 1.0f; // written by the editor while drawing
};

class CanvasEditor {
public:
	// What the editor asks of the widget showing the preview.
	struct Host {
		std::function<QSize()> previewSize; // the preview widget's size
		std::function<QSize()> shownSize;     // the size of the source the preview shows
		std::function<QSize()> shownBaseSize; // its base size (what snapping uses)
		std::function<Qt::CursorShape()> cursorShape;
		std::function<void(Qt::CursorShape)> setCursor;
		std::function<void()> unsetCursor;
	};
	enum class CenterType { Scene, Vertical, Horizontal };
	enum class MoveDir { Up, Down, Left, Right };

	CanvasEditor(CanvasEditorShared &shared, Host host);
	~CanvasEditor();
	CanvasEditor(const CanvasEditor &) = delete;
	CanvasEditor &operator=(const CanvasEditor &) = delete;

	bool mousePress(QMouseEvent *event);
	bool mouseRelease(QMouseEvent *event);
	bool mouseMove(QMouseEvent *event);
	bool mouseLeave();
	bool wheel(QWheelEvent *event);
	bool keyPress(QKeyEvent *event);
	bool keyRelease(QKeyEvent *event);
	bool isMouseDown() const;
	// the items under the mouse, which the source list highlights (guarded by selectMutex)
	std::mutex *selectMutex();
	std::vector<obs_scene_item *> *hoveredItems();

	void attachPreview(obs_display *display);
	void detachPreview(obs_display *display);
	void attachProgram(obs_display *display);
	void detachProgram(obs_display *display);

	void nudge(int dist, MoveDir dir);

	// Item tools for menus; they act on the selected items of `scene`.
	static obs_scene_item *selectedItem(obs_scene *scene);
	static void centerSelected(CenterType type, obs_scene *scene);
	static void rotateSelected(obs_scene *scene, float degrees);
	static void scaleSelected(obs_scene *scene, float x, float y);
	static void fitSelected(obs_scene *scene, bool fill); // fit to the screen (keeping aspect) or stretch to it

private:
	struct Impl;
	std::unique_ptr<Impl> d;
};

} // namespace fiji::obs
