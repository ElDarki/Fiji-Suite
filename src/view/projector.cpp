#include <QAction>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QMenu>
#include <QScreen>
#include <QWindow>
#include "projector.hpp"
#include "picture.hpp"
#include "text.hpp"
#include "../model/display-fit.hpp"
#include <QCloseEvent>
#include <QIcon>
#include <QTextStream>
#include <QVBoxLayout>
#ifdef _WIN32
#include <windows.h>
#endif

#if defined(_WIN32) && QT_VERSION < QT_VERSION_CHECK(6, 4, 0)
QString GetMonitorName(const QString &id);
#endif

namespace fiji::view {

namespace {
ProjectorOptions &options()
{
	static ProjectorOptions instance;
	return instance;
}
} // namespace

void Projector::SetOptions(ProjectorOptions o)
{
	options() = std::move(o);
}

bool Projector::CloseExisting()
{
	return options().closeExisting && options().closeExisting();
}

static Projector::Factory &factory()
{
	static Projector::Factory instance;
	return instance;
}

void Projector::SetFactory(Factory f)
{
	factory() = std::move(f);
}

Projector *Projector::Open(const QString &canvasUuid, const QString &sourceUuid, int monitor,
			   std::function<void(Projector *)> deleteProjector)
{
	return factory() ? factory()(canvasUuid, sourceUuid, monitor, std::move(deleteProjector)) : nullptr;
}

Projector::Projector(ProjectorTarget target_, int monitor, std::function<void(Projector *projector)> deleteProjector_)
	: QWidget(nullptr, Qt::Window),
	  target(std::move(target_)),
	  deleteProjector(deleteProjector_)
{
	picture = target.kind == ProjectorTarget::Kind::Canvas ? canvasPicture(target.id, this, true)
							      : sourcePicture(target.id, this, true);
	auto layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->addWidget(picture);
	winId(); // a native window now, so the property below has a window to go on

	isAlwaysOnTop = options().alwaysOnTop && options().alwaysOnTop();

	if (isAlwaysOnTop)
		setWindowFlags(Qt::WindowStaysOnTopHint);

	// Mark the window as a projector so SetDisplayAffinity
	// can skip it
	windowHandle()->setProperty("isOBSProjectorWindow", true);

#if defined(__linux__) || defined(__FreeBSD__) || defined(__DragonFly__)
	// Prevents resizing of projector windows
	setAttribute(Qt::WA_PaintOnScreen, false);
#endif

#ifdef __APPLE__
	setWindowIcon(QIcon::fromTheme("obs", QIcon(":/res/images/obs_256x256.png")));
#else
	setWindowIcon(QIcon::fromTheme("obs", QIcon(":/res/images/obs.png")));
#endif

	if (monitor == -1)
		resize(480, 270);
	else
		SetMonitor(monitor);

	UpdateProjectorTitle(target.name);

	QAction *action = new QAction(this);
	action->setShortcut(Qt::Key_Escape);
	addAction(action);
	connect(action, SIGNAL(triggered()), this, SLOT(EscapeTriggered()));

	setAttribute(Qt::WA_DeleteOnClose, true);

	//disable application quit when last window closed
	setAttribute(Qt::WA_QuitOnClose, false);

	//installEventFilter(CreateShortcutFilter());

	//connect(App(), &QGuiApplication::screenRemoved, this,	&Projector::ScreenRemoved);

	//App()->IncrementSleepInhibition();

	show();

	// We need it here to allow keyboard input in X11 to listen to Escape
	activateWindow();
}

Projector::~Projector()
{

	//App()->DecrementSleepInhibition();

	screen = nullptr;
}

void Projector::SetMonitor(int monitor)
{
	savedMonitor = monitor;
	auto screens = QGuiApplication::screens();
	if (monitor < 0 || monitor >= screens.size())
		screen = nullptr;
	else
		screen = screens[monitor];
	if (screen)
		setGeometry(screen->geometry());
	showFullScreen();
	SetHideCursor();
}

void Projector::SetHideCursor()
{
	if (savedMonitor == -1)
		return;

	bool hideCursor = options().hideCursor && options().hideCursor();

	if (hideCursor)
		setCursor(Qt::BlankCursor);
	else
		setCursor(Qt::ArrowCursor);
}

void Projector::mousePressEvent(QMouseEvent *event)
{
	QWidget::mousePressEvent(event);

	if (event->button() == Qt::RightButton) {
		QMenu popup(this);

		QMenu *projectorMenu = new QMenu(obsText("Fullscreen"));
		AddMonitorMenu(projectorMenu, this, SLOT(OpenFullScreenProjector()));
		popup.addMenu(projectorMenu);

		if (GetMonitor() > -1) {
			popup.addAction(obsText("Windowed"), this,
					SLOT(OpenWindowedProjector()));

		} else if (!this->isMaximized()) {
			popup.addAction(obsText("ResizeProjectorWindowToContent"), this,
					SLOT(ResizeToContent()));
		}

		QAction *alwaysOnTopButton =
			new QAction(obsText("Basic.MainMenu.View.AlwaysOnTop"), this);
		alwaysOnTopButton->setCheckable(true);
		alwaysOnTopButton->setChecked(isAlwaysOnTop);

		connect(alwaysOnTopButton, &QAction::toggled, this, &Projector::AlwaysOnTopToggled);

		popup.addAction(alwaysOnTopButton);

		popup.addAction(obsText("Close"), this, SLOT(EscapeTriggered()));
		popup.exec(QCursor::pos());
	}
}

void Projector::EscapeTriggered()
{
	if (deleteProjector)
		deleteProjector(this);
}

void Projector::UpdateProjectorTitle(QString name)
{

	QString title = obsText("Projector.Title") + " - ";
	if (target.kind == ProjectorTarget::Kind::Canvas) {
		title += target.name;
	} else if (target.kind == ProjectorTarget::Kind::Scene) {
		title += obsText("Projector.Title.Scene").arg(name.isEmpty() ? target.name : name);
	} else {
		title += obsText("Projector.Title.Source").arg(name.isEmpty() ? target.name : name);
	}

	setWindowTitle(title);
}

int Projector::GetMonitor()
{
	return savedMonitor;
}

QString Projector::GetSourceName() const
{
	return target.kind == ProjectorTarget::Kind::Canvas ? QString() : target.name;
}

QString Projector::GetSourceUuid() const
{
	return target.kind == ProjectorTarget::Kind::Canvas ? QString() : target.id;
}

void Projector::RenameProjector(QString oldName, QString newName)
{
	if (oldName == newName)
		return;
	target.name = newName;
	UpdateProjectorTitle(newName);
}

void Projector::OpenFullScreenProjector()
{
	if (!isFullScreen())
		prevGeometry = geometry();

	int monitor = sender()->property("monitor").toInt();
	SetMonitor(monitor);

	UpdateProjectorTitle();
}

void Projector::OpenWindowedProjector()
{
	showFullScreen();
	showNormal();
	setCursor(Qt::ArrowCursor);

	if (!prevGeometry.isNull())
		setGeometry(prevGeometry);
	else
		resize(480, 270);

	savedMonitor = -1;

	UpdateProjectorTitle();
	screen = nullptr;
}

void Projector::ResizeToContent()
{

	uint32_t targetCX = 1;
	uint32_t targetCY = 1;
	const QSize content = target.kind == ProjectorTarget::Kind::Canvas && target.canvasSize ? target.canvasSize() : QSize();
	if (!content.isEmpty()) {
		targetCX = uint32_t(content.width());
		targetCY = uint32_t(content.height());
	}
	int x, y, newX, newY;
	float scale;

	QSize size = this->size();
	fiji::model::scaleAndCenter(targetCX, targetCY, size.width(), size.height(), x, y, scale);

	newX = size.width() - (x * 2);
	newY = size.height() - (y * 2);
	resize(newX, newY);
}

void Projector::AlwaysOnTopToggled(bool onTop)
{
	SetIsAlwaysOnTop(onTop, true);
}

void Projector::closeEvent(QCloseEvent *event)
{
	EscapeTriggered();
	event->accept();
}

bool Projector::IsAlwaysOnTop() const
{
	return isAlwaysOnTop;
}

bool Projector::IsAlwaysOnTopOverridden() const
{
	return isAlwaysOnTopOverridden;
}

void Projector::SetIsAlwaysOnTop(bool onTop, bool isOverridden)
{
	isAlwaysOnTop = onTop;
	isAlwaysOnTopOverridden = isOverridden;

	SetAlwaysOnTop(this, onTop);
}

void Projector::ScreenRemoved(QScreen *screen_)
{
	if (GetMonitor() < 0 || !screen)
		return;

	if (screen == screen_)
		EscapeTriggered();
}

void Projector::SourceGone()
{
	EscapeTriggered();
}

} // namespace fiji::view

#ifdef _WIN32
bool IsAlwaysOnTop(QWidget *window)
{
	DWORD exStyle = GetWindowLong((HWND)window->winId(), GWL_EXSTYLE);
	return (exStyle & WS_EX_TOPMOST) != 0;
}
#else
bool IsAlwaysOnTop(QWidget *window)
{
	return (window->windowFlags() & Qt::WindowStaysOnTopHint) != 0;
}
#endif

#ifdef _WIN32
void SetAlwaysOnTop(QWidget *window, bool enable)
{
	HWND hwnd = (HWND)window->winId();
	SetWindowPos(hwnd, enable ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}
#else
void SetAlwaysOnTop(QWidget *window, bool enable)
{
	Qt::WindowFlags flags = window->windowFlags();

	if (enable) {
		flags |= Qt::WindowStaysOnTopHint;
	} else {
		flags &= ~Qt::WindowStaysOnTopHint;
	}

	window->setWindowFlags(flags);
	window->show();
}
#endif

#ifdef _WIN32
#if QT_VERSION < QT_VERSION_CHECK(6, 4, 0)
#define GENERIC_MONITOR_NAME QStringLiteral("Generic PnP Monitor")

struct MonitorData {
	const wchar_t *id;
	MONITORINFOEX info;
	bool found;
};

static BOOL CALLBACK GetMonitorCallback(HMONITOR monitor, HDC, LPRECT, LPARAM param)
{
	MonitorData *data = (MonitorData *)param;

	if (GetMonitorInfoW(monitor, &data->info)) {
		if (wcscmp(data->info.szDevice, data->id) == 0) {
			data->found = true;
			return false;
		}
	}

	return true;
}

QString GetMonitorName(const QString &id)
{
	MonitorData data = {};
	data.id = (const wchar_t *)id.utf16();
	data.info.cbSize = sizeof(data.info);

	EnumDisplayMonitors(nullptr, nullptr, GetMonitorCallback, (LPARAM)&data);
	if (!data.found) {
		return GENERIC_MONITOR_NAME;
	}

	UINT32 numPath, numMode;
	if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &numPath, &numMode) != ERROR_SUCCESS) {
		return GENERIC_MONITOR_NAME;
	}

	std::vector<DISPLAYCONFIG_PATH_INFO> paths(numPath);
	std::vector<DISPLAYCONFIG_MODE_INFO> modes(numMode);

	if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &numPath, paths.data(), &numMode, modes.data(), nullptr) != ERROR_SUCCESS) {
		return GENERIC_MONITOR_NAME;
	}

	DISPLAYCONFIG_TARGET_DEVICE_NAME target;
	bool found = false;

	paths.resize(numPath);
	for (size_t i = 0; i < numPath; ++i) {
		const DISPLAYCONFIG_PATH_INFO &path = paths[i];

		DISPLAYCONFIG_SOURCE_DEVICE_NAME s;
		s.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
		s.header.size = sizeof(s);
		s.header.adapterId = path.sourceInfo.adapterId;
		s.header.id = path.sourceInfo.id;

		if (DisplayConfigGetDeviceInfo(&s.header) == ERROR_SUCCESS &&
		    wcscmp(data.info.szDevice, s.viewGdiDeviceName) == 0) {
			target.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME;
			target.header.size = sizeof(target);
			target.header.adapterId = path.sourceInfo.adapterId;
			target.header.id = path.targetInfo.id;
			found = DisplayConfigGetDeviceInfo(&target.header) == ERROR_SUCCESS;
			break;
		}
	}

	if (!found) {
		return GENERIC_MONITOR_NAME;
	}

	return QString::fromWCharArray(target.monitorFriendlyDeviceName);
}
#endif
#endif

namespace fiji::view {

void Projector::AddMonitorMenu(QMenu *parent, QObject *target, const char *slot)
{

	QList<QScreen *> screens = QGuiApplication::screens();
	for (int i = 0; i < screens.size(); i++) {
		QScreen *screen = screens[i];
		QRect screenGeometry = screen->geometry();
		qreal ratio = screen->devicePixelRatio();
		QString name = "";
#if defined(_WIN32) && QT_VERSION < QT_VERSION_CHECK(6, 4, 0)
		QTextStream fullname(&name);
		fullname << GetMonitorName(screen->name());
		fullname << " (";
		fullname << (i + 1);
		fullname << ")";
#elif defined(__APPLE__) || defined(_WIN32)
		name = screen->name();
#else
		name = screen->model().simplified();

		if (name.length() > 1 && name.endsWith("-")) {
			name.chop(1);
		}
#endif
		name = name.simplified();

		if (name.length() == 0) {
			name = QString("%1 %2")
				       .arg(obsText("Display"))
				       .arg(QString::number(i + 1));
		}
		QString str = QString("%1: %2x%3 @ %4,%5")
				      .arg(name, QString::number(screenGeometry.width() * ratio),
					   QString::number(screenGeometry.height() * ratio), QString::number(screenGeometry.x()),
					   QString::number(screenGeometry.y()));

		QAction *a = parent->addAction(str, target, slot);
		a->setProperty("monitor", i);
	}
}

} // namespace fiji::view
