#pragma once

// VIEW layer: one of the plugin's outputs in the Outputs dock: its platform icon, name and canvas, the start/stop
// button (with the replay buffer's save button), a running time, and a right-click menu for its group.

#include <QDateTime>
#include <QFrame>
#include <QTimer>

class QLabel;
class QPushButton;
class QContextMenuEvent;

namespace fiji::controller {
class OutputsController;
}

namespace fiji::view {

class OutputWidget : public QFrame {
	Q_OBJECT

public:
	OutputWidget(controller::OutputsController &controller, const QString &name, QWidget *parent = nullptr);

	QString name() const { return name_; }
	void refresh();    // the settings changed (canvas, colour)
	void checkActive(); // twice a second
	void press();      // as a click on the start/stop button (its hotkeys too)

signals:
	void groupsChanged();

protected:
	void contextMenuEvent(QContextMenuEvent *event) override;

private:
	bool start(bool automated);
	void clicked();

	controller::OutputsController &controller_;
	QString name_;
	QString type_;
	QPushButton *button_ = nullptr;
	QPushButton *extra_ = nullptr;
	QLabel *canvas_ = nullptr;
	QTimer timer_;
};

} // namespace fiji::view
