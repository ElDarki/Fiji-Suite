#pragma once

// VIEW layer: a projector window showing a canvas, a scene or a source, windowed or full screen on a monitor. The
// picture comes from view::canvasPicture()/sourcePicture(); the app tells it when the source is renamed or removed
// (RenameProjector, SourceGone) and sets OBS's projector options once (SetOptions).

#include <QRect>
#include <QString>
#include <QWidget>

#include <functional>

class QMenu;
class QScreen;

bool IsAlwaysOnTop(QWidget *window);
void SetAlwaysOnTop(QWidget *window, bool enable);

namespace fiji::view {

struct ProjectorTarget {
	enum class Kind { Canvas, Scene, Source };
	Kind kind = Kind::Canvas;
	QString id;   // canvas or source uuid
	QString name; // its name, for the title
	std::function<QSize()> canvasSize; // for "resize to content"; may be empty
};

struct ProjectorOptions {
	std::function<bool()> alwaysOnTop; // OBS's "projectors always on top"
	std::function<bool()> hideCursor;  // OBS's "hide the cursor over projectors"
	std::function<bool()> closeExisting; // OBS's "close projectors on the same monitor"
};

class Projector : public QWidget {
	Q_OBJECT

public:
	Projector(ProjectorTarget target, int monitor, std::function<void(Projector *projector)> deleteProjector);
	~Projector() override;

	static void SetOptions(ProjectorOptions options);
	static bool CloseExisting();
	// How views open one: a canvas's program (sourceUuid empty) or a source; set by the app.
	using Factory = std::function<Projector *(const QString &canvasUuid, const QString &sourceUuid, int monitor,
						  std::function<void(Projector *)> deleteProjector)>;
	static void SetFactory(Factory factory);
	static Projector *Open(const QString &canvasUuid, const QString &sourceUuid, int monitor,
			       std::function<void(Projector *)> deleteProjector);
	// One "monitor" action per screen, each with the screen's index in the "monitor" property.
	static void AddMonitorMenu(QMenu *parent, QObject *target, const char *slot);

	int GetMonitor();
	QString GetSourceName() const;
	QString GetSourceUuid() const;
	void SetHideCursor();
	bool IsAlwaysOnTop() const;
	bool IsAlwaysOnTopOverridden() const;
	void SetIsAlwaysOnTop(bool isAlwaysOnTop, bool isOverridden);

public slots:
	void RenameProjector(QString oldName, QString newName);
	void SourceGone();

private slots:
	void EscapeTriggered();
	void OpenFullScreenProjector();
	void ResizeToContent();
	void OpenWindowedProjector();
	void AlwaysOnTopToggled(bool alwaysOnTop);
	void ScreenRemoved(QScreen *screen_);

private:
	void mousePressEvent(QMouseEvent *event) override;
	void closeEvent(QCloseEvent *event) override;
	void UpdateProjectorTitle(QString name = "");
	void SetMonitor(int monitor);

	ProjectorTarget target;
	QWidget *picture = nullptr;
	bool isAlwaysOnTop;
	bool isAlwaysOnTopOverridden = false;
	int savedMonitor = -1;
	QRect prevGeometry;
	QScreen *screen = nullptr;
	std::function<void(Projector *projector)> deleteProjector = nullptr;
};

} // namespace fiji::view
