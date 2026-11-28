#pragma once

// VIEW layer: the Outputs dock. OBS's own outputs (stream, recording, replay buffer, virtual camera), the plugin's
// outputs (view::OutputWidget), the output groups with their live counts, and a toolbar to set them up and start or
// stop them all. Everything happens through controller::OutputsController; the confirmations OBS asks for are here.

#include <QDateTime>
#include <QFrame>
#include <QTimer>
#include <functional>
#include <list>
#include <vector>

class QCheckBox;
class QLabel;
class QPushButton;
class QVBoxLayout;

namespace fiji::controller {
class OutputsController;
}

namespace fiji::view {

class OutputWidget;

class OutputDock : public QFrame {
	Q_OBJECT

public:
	OutputDock(controller::OutputsController &controller, QWidget *parent = nullptr);

	// Opens the plugin's settings at a tab, to make an output of a type (or none) (the app's config dialog).
	std::function<void(int tab, const char *type)> openSettings;
	std::function<void()> saveProfile; // after a group change

	void exiting() { exiting_ = true; }

public slots:
	// Also asked by obs-websocket (by name).
	void StartAll(bool streamOnly, bool recordOnly);
	void StopAll(bool streamOnly, bool recordOnly);
	void StartGroup(const QString &group);
	void StopGroup(const QString &group);

private:
	void rebuildOutputs();
	void rebuildGroups();
	void updateGroupStatus();
	void tick();
	void mainChanged(int kind, bool active);
	OutputWidget *rowNamed(const QString &name) const;

	controller::OutputsController &controller_;
	bool exiting_ = false;

	QVBoxLayout *mainLayout_ = nullptr;
	QVBoxLayout *outputsLayout_ = nullptr;
	QVBoxLayout *groupsLayout_ = nullptr;
	QLabel *platformIcon_ = nullptr;
	QLabel *streamCanvas_ = nullptr;
	QPushButton *streamButton_ = nullptr;
	QPushButton *recordButton_ = nullptr;
	QPushButton *backtrackToggle_ = nullptr;
	QCheckBox *backtrackCheck_ = nullptr;
	QPushButton *backtrackSave_ = nullptr;
	QPushButton *virtualCamButton_ = nullptr;
	QFrame *streamRow_ = nullptr;
	QFrame *recordRow_ = nullptr;
	QFrame *backtrackRow_ = nullptr;
	QFrame *virtualCamRow_ = nullptr;
	QString platformUrl_;
	QTimer timer_;
	std::vector<OutputWidget *> rows_;
	struct GroupRow {
		QString name;
		QFrame *row = nullptr;
		QLabel *label = nullptr;
	};
	std::list<GroupRow> groups_;
};

} // namespace fiji::view
