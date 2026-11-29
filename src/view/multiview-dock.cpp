#include "multiview-dock.hpp"
#include "icons.hpp"

#include "picture.hpp"
#include "text.hpp"
#include <cmath>
#include <QContextMenuEvent>
#include <QDockWidget>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMainWindow>
#include <QMenu>
#include <QScreen>
#include <QStyle>
#include "../model/display-fit.hpp"

// The multiview's controller (set by the app).
static fiji::controller::MultiviewController *controller = nullptr;

static std::list<MultiviewDock *> multiviews;
// The multiview currently covering OBS's centre area, and whether the main preview was on before it.
static MultiviewDock *overPreview = nullptr;
static bool previewWasEnabled = true;

CanvasTile::CanvasTile(const fiji::controller::MultiviewCanvas &canvas, QWidget *parent)
	: QFrame(parent),
	  info(canvas),
	  outputs(canvas.name, canvas.main),
	  display(fiji::view::canvasPicture(canvas.id, this)),
	  title(new QLabel(this)),
	  chipsLayout(new QVBoxLayout)
{
	setObjectName(QStringLiteral("canvasTile"));
	// the border is the on-air light: liveColor (red unless the theme says otherwise) while any output on this
	// canvas is live
	ApplyBorderStyle();
	setProperty("live", false);

	auto layout = new QVBoxLayout;
	layout->setContentsMargins(4, 4, 4, 4);
	layout->setSpacing(4);

	title->setAlignment(Qt::AlignCenter);
	layout->addWidget(title);

	display->setMinimumSize(QSize(120, 68));
	display->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	layout->addWidget(display, 1);

	chipsLayout->setContentsMargins(0, 0, 0, 0);
	chipsLayout->setSpacing(2);
	layout->addLayout(chipsLayout);

	setLayout(layout);
	clock.start();
	UpdateTitle();
}

void CanvasTile::UpdateTitle()
{
	auto text = info.main ? fiji::view::moduleText("MainCanvas") : info.name;
	const QSize size = info.baseSize ? info.baseSize() : QSize();
	if (!size.isEmpty()) {
		text += QStringLiteral("  %1x%2").arg(size.width()).arg(size.height());
	}
	if (info.studioMode && info.studioMode()) {
		text += QStringLiteral("  ·  ") + fiji::view::moduleText("StudioMode");
	}
	if (title->text() != text) {
		title->setText(text);
	}
}

static QIcon output_icon(const fiji::model::Chip &s)
{
	if (s.type == QStringLiteral("record")) {
		return QIcon(QStringLiteral(":/fiji/media/record.svg"));
	} else if (s.type == QStringLiteral("backtrack")) {
		return QIcon(QStringLiteral(":/fiji/media/backtrack_off.svg"));
	} else if (s.type == QStringLiteral("virtual_cam")) {
		return QIcon(QStringLiteral(":/fiji/media/virtual_cam_off.svg"));
	} else if (s.type == QStringLiteral("ffmpeg")) {
		return QIcon(QStringLiteral(":/fiji/media/ffmpeg_off.svg"));
	} else if (s.server.isEmpty()) {
		return QIcon(QStringLiteral(":/fiji/media/stream.svg"));
	}
	return fiji::view::platformIcon(s.server);
}

void CanvasTile::ApplyBorderStyle()
{
	setStyleSheet(QStringLiteral("#canvasTile{border:2px solid transparent;border-radius:4px;}"
				     "#canvasTile[live=\"true\"]{border-color:%1;}")
			      .arg(liveColor.name()));
}

void CanvasTile::SetLiveColor(const QColor &color)
{
	if (!color.isValid() || color == liveColor)
		return;
	liveColor = color;
	ApplyBorderStyle();
}

void CanvasTile::SetWarningColor(const QColor &color)
{
	if (!color.isValid() || color == warningColor)
		return;
	warningColor = color;
	for (auto &entry : chips) {
		if (!entry.second.text->styleSheet().isEmpty())
			entry.second.text->setStyleSheet(QStringLiteral("color:%1;").arg(warningColor.name()));
	}
}

void CanvasTile::UpdateOutputs(const QList<fiji::model::MultiviewOutput> &states)
{
	UpdateTitle();

	const auto update = outputs.update(states, clock.elapsed());
	for (const auto &name : update.gone) {
		auto it = chips.find(name);
		if (it != chips.end()) {
			chipsLayout->removeWidget(it->second.row);
			delete it->second.row;
			chips.erase(it);
		}
	}

	for (const auto &s : update.chips) {
		auto found = chips.find(s.name);
		if (found == chips.end()) {
			Chip chip;
			chip.row = new QWidget(this);
			auto rowLayout = new QHBoxLayout;
			rowLayout->setContentsMargins(0, 0, 0, 0);
			rowLayout->setSpacing(6);
			chip.icon = new QLabel(chip.row);
			chip.icon->setPixmap(output_icon(s).pixmap(16, 16));
			rowLayout->addWidget(chip.icon);
			chip.text = new QLabel(chip.row);
			rowLayout->addWidget(chip.text, 1);
			chip.row->setLayout(rowLayout);
			chipsLayout->addWidget(chip.row);
			found = chips.emplace(s.name, chip).first;
		}
		auto &chip = found->second;

		QString text = s.name;
		const auto sep = QStringLiteral("  ·  ");
		switch (s.state) {
		case fiji::model::ChipState::Reconnecting:
			text += sep + fiji::view::moduleText("OutputReconnecting");
			break;
		case fiji::model::ChipState::Live:
			text += sep + fiji::view::moduleText("OutputLive") + QStringLiteral(" ") +
				fiji::model::liveTime(s.liveSeconds);
			if (s.showRate) {
				text += sep + QStringLiteral("%1 kb/s").arg(s.kbps);
			}
			if (s.droppedPercent >= 0) {
				text += sep + fiji::view::moduleText("OutputDropped").arg(s.droppedPercent, 0, 'f', 1);
			}
			break;
		case fiji::model::ChipState::Idle:
			text += sep + fiji::view::moduleText("OutputIdle");
			break;
		}
		if (chip.text->text() != text) {
			chip.text->setText(text);
		}
		const auto style = s.warning ? QStringLiteral("color:%1;").arg(warningColor.name()) : QString();
		if (chip.text->styleSheet() != style) {
			chip.text->setStyleSheet(style);
		}
		chip.text->setEnabled(s.state != fiji::model::ChipState::Idle);
	}

	if (update.live != live) {
		live = update.live;
		setProperty("live", live);
		style()->unpolish(this);
		style()->polish(this);
	}
}

void CanvasTile::mouseDoubleClickEvent(QMouseEvent *event)
{
	QFrame::mouseDoubleClickEvent(event);
	if (info.dockName.isEmpty()) {
		return;
	}
	const auto main_window = fiji::view::mainWindow();
	auto dock = main_window ? main_window->findChild<QDockWidget *>(info.dockName) : nullptr;
	if (dock) {
		dock->show();
		dock->raise();
	}
}

MultiviewDock::MultiviewDock(QWidget *parent, bool window_) : QFrame(parent), grid(new QGridLayout), window(window_)
{
	grid->setContentsMargins(4, 4, 4, 4);
	grid->setSpacing(4);
	setLayout(grid);
	setFocusPolicy(Qt::StrongFocus);

	multiviews.push_back(this);
	// The dock is created while OBS is still loading; its tiles are built by RebuildAll() once the
	// canvases exist. A window is opened later, when everything is there.
	if (window) {
		Rebuild();
	}

	connect(&refreshTimer, &QTimer::timeout, this, [this] { Refresh(); });
	refreshTimer.start(1000);
}

MultiviewDock::~MultiviewDock()
{
	multiviews.remove(this);
	if (overPreview == this) {
		overPreview = nullptr;
		if (controller && controller->setPreviewEnabled) {
			controller->setPreviewEnabled(previewWasEnabled);
		}
	}
}

void MultiviewDock::ToggleOverMainPreview()
{
	if (overPreview) {
		overPreview->close(); // deletes it, which turns the main preview back on
		return;
	}
	const auto main_window = fiji::view::mainWindow();
	auto central = main_window ? main_window->centralWidget() : nullptr;
	if (!central) {
		return;
	}
	// The main preview is switched off while it is covered, so it neither renders underneath nor
	// shows through; it goes back to how it was when the multiview is closed.
	previewWasEnabled = controller && controller->previewEnabled ? controller->previewEnabled() : true;
	if (controller && controller->setPreviewEnabled) {
		controller->setPreviewEnabled(false);
	}
	auto view = new MultiviewDock(central, true);
	overPreview = view;
	view->setAttribute(Qt::WA_DeleteOnClose);
	view->setAutoFillBackground(true);
	view->setGeometry(central->rect());
	central->installEventFilter(view);
	view->show();
	view->raise();
	view->setFocus();
}

// Keeps the multiview the size of the centre area it covers.
bool MultiviewDock::eventFilter(QObject *watched, QEvent *event)
{
	if (event->type() == QEvent::Resize && watched == parentWidget()) {
		setGeometry(parentWidget()->rect());
	}
	return QFrame::eventFilter(watched, event);
}

void MultiviewDock::Clear()
{
	for (auto tile : tiles) {
		grid->removeWidget(tile);
		delete tile;
	}
	tiles.clear();
}

void MultiviewDock::Rebuild()
{
	Clear();

	if (controller && controller->canvases) {
		for (const auto &canvas : controller->canvases()) {
			tiles.push_back(new CanvasTile(canvas, this));
		}
	}

	// as square a grid as the number of canvases allows
	const int columns = fiji::model::multiviewColumns(int(tiles.size()));
	for (size_t i = 0; i < tiles.size(); i++) {
		grid->addWidget(tiles[i], int(i) / columns, int(i) % columns);
	}
	Refresh();
}

void MultiviewDock::Refresh()
{
	if (!controller || !controller->outputs || tiles.empty()) {
		return;
	}
	const QList<fiji::model::MultiviewOutput> states = controller->outputs();
	for (auto tile : tiles) {
		tile->UpdateOutputs(states);
	}
}

void MultiviewDock::contextMenuEvent(QContextMenuEvent *event)
{
	QMenu menu(this);
	if (window) {
		menu.addAction(fiji::view::obsText("Close"), this, [this] { close(); });
	} else {
		auto over = menu.addAction(fiji::view::moduleText("MultiviewOverPreview"), this,
					    [] { ToggleOverMainPreview(); });
		over->setCheckable(true);
		over->setChecked(overPreview != nullptr);
		auto fullscreen = menu.addMenu(fiji::view::moduleText("MultiviewFullscreen"));
		const auto screens = QGuiApplication::screens();
		for (int i = 0; i < screens.size(); i++) {
			auto screen = screens[i];
			const auto geometry = screen->geometry();
			const auto text = QStringLiteral("%1: %2x%3").arg(i + 1).arg(geometry.width()).arg(geometry.height());
			fullscreen->addAction(text, this, [screen] {
				// its own top-level window; Esc or the right-click menu closes it
				auto view = new MultiviewDock(nullptr, true);
				view->setAttribute(Qt::WA_DeleteOnClose);
				view->setWindowTitle(fiji::view::moduleText("FijiSuiteMultiview"));
				view->setGeometry(screen->geometry());
				view->showFullScreen();
			});
		}
	}
	menu.exec(event->globalPos());
}

void MultiviewDock::keyPressEvent(QKeyEvent *event)
{
	if (window && event->key() == Qt::Key_Escape) {
		close();
		return;
	}
	QFrame::keyPressEvent(event);
}

void MultiviewDock::SetController(fiji::controller::MultiviewController *c)
{
	controller = c;
}

void MultiviewDock::RebuildAll()
{
	for (auto view : multiviews) {
		view->Rebuild();
	}
}

void MultiviewDock::ClearAll()
{
	for (auto view : multiviews) {
		view->Clear();
	}
}

void MultiviewDock::CloseWindows()
{
	// closing deletes the window, which removes it from the list
	const auto views = multiviews;
	for (auto view : views) {
		if (view->window) {
			view->close();
		}
	}
}
