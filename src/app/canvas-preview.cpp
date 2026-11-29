#include "canvas-preview.hpp"
#include "../obs/canvas-editor.hpp"
#include "../obs/canvas-scenes.hpp"
#include "../view/event-filter.hpp"

#include <obs.h>

#include <QAction>

namespace fiji::app {

CanvasPreview::CanvasPreview(obs::CanvasScenes &engine, QWidget *parent) : ObsDisplayWidget(parent), engine_(engine)
{
	editor_ = std::make_unique<obs::CanvasEditor>(
		engine.editorState(),
		obs::CanvasEditor::Host{[this] { return size(); }, [this] { return engine_.shownSize(); },
					[this] { return engine_.shownBaseSize(); }, [this] { return cursor().shape(); },
					[this](Qt::CursorShape shape) { setCursor(shape); }, [this] { unsetCursor(); }});

	filter_ = std::make_unique<OBSEventFilter>([this](QObject *, QEvent *event) {
		if (!engine_.editScene()) {
			return false;
		}
		switch (event->type()) {
		case QEvent::MouseButtonPress:
			return editor_->mousePress(static_cast<QMouseEvent *>(event));
		case QEvent::MouseButtonRelease: {
			auto mouse = static_cast<QMouseEvent *>(event);
			if (!editor_->isMouseDown() && mouse->button() == Qt::RightButton) {
				if (engine_.editorState().scrollMode) {
					setCursor(Qt::OpenHandCursor);
				}
				emit contextMenuRequested();
				return true;
			}
			return editor_->mouseRelease(mouse);
		}
		case QEvent::MouseMove:
			return editor_->mouseMove(static_cast<QMouseEvent *>(event));
		case QEvent::Leave:
			return editor_->mouseLeave();
		case QEvent::Wheel:
			return editor_->wheel(static_cast<QWheelEvent *>(event));
		case QEvent::KeyPress:
			return editor_->keyPress(static_cast<QKeyEvent *>(event));
		case QEvent::KeyRelease:
			return editor_->keyRelease(static_cast<QKeyEvent *>(event));
		default:
			return false;
		}
	});
	installEventFilter(filter_.get());
	connect(this, &ObsDisplayWidget::DisplayCreated, this, [this]() { editor_->attachPreview(GetDisplay()); });

	using MoveDir = obs::CanvasEditor::MoveDir;
	auto addNudge = [this](const QKeySequence &seq, MoveDir direction, int distance) {
		QAction *nudge = new QAction(this);
		nudge->setShortcut(seq);
		nudge->setShortcutContext(Qt::WidgetShortcut);
		addAction(nudge);
		connect(nudge, &QAction::triggered, this, [this, distance, direction]() { editor_->nudge(distance, direction); });
	};
	addNudge(Qt::Key_Up, MoveDir::Up, 1);
	addNudge(Qt::Key_Down, MoveDir::Down, 1);
	addNudge(Qt::Key_Left, MoveDir::Left, 1);
	addNudge(Qt::Key_Right, MoveDir::Right, 1);
	addNudge(Qt::SHIFT | Qt::Key_Up, MoveDir::Up, 10);
	addNudge(Qt::SHIFT | Qt::Key_Down, MoveDir::Down, 10);
	addNudge(Qt::SHIFT | Qt::Key_Left, MoveDir::Left, 10);
	addNudge(Qt::SHIFT | Qt::Key_Right, MoveDir::Right, 10);

	QAction *deleteAction = new QAction(this);
	connect(deleteAction, &QAction::triggered, this, &CanvasPreview::deleteRequested);
#ifdef __APPLE__
	deleteAction->setShortcut({Qt::Key_Backspace});
#else
	deleteAction->setShortcut({Qt::Key_Delete});
#endif
	deleteAction->setShortcutContext(Qt::WidgetShortcut);
	addAction(deleteAction);
}

CanvasPreview::~CanvasPreview()
{
	editor_->detachPreview(GetDisplay());
	if (program_) {
		editor_->detachProgram(program_->GetDisplay());
	}
}

QWidget *CanvasPreview::makeProgramView(QWidget *parent)
{
	program_ = new ObsDisplayWidget(parent);
	connect(program_, &ObsDisplayWidget::DisplayCreated, this, [this]() { editor_->attachProgram(program_->GetDisplay()); });
	return program_;
}

std::mutex *CanvasPreview::selectMutex()
{
	return editor_->selectMutex();
}

std::vector<obs_scene_item *> *CanvasPreview::hoveredItems()
{
	return editor_->hoveredItems();
}

void CanvasPreview::setPreviewEnabled(bool enabled)
{
	obs_display_set_enabled(GetDisplay(), enabled);
}

} // namespace fiji::app
