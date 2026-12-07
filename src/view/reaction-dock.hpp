#pragma once

// VIEW layer: the Reactions dock, where a streamer sets up how an avatar reacts to their voice: one profile at a time
// (audio source, a picture or .gif per voice state with its own offset and scale, bounce, glow, thresholds) and "try it"
// buttons that pin the avatar to a state without talking. It watches model::ReactionProfiles and sends every change as
// a command to the dispatcher (reaction.save / delete / preview). The "Fiji Reactive Image" source then shows the profile.
// Texts and the list of audio sources come from the caller.

#include <QFrame>
#include <QString>
#include <QStringList>
#include <functional>

class QCheckBox;
class QHideEvent;
class QLabel;
class QComboBox;
class QDoubleSpinBox;
class QLineEdit;
class QSpinBox;

namespace fiji::model {
class ReactionProfiles;
struct ReactionProfile;
} // namespace fiji::model
namespace fiji::controller {
class CommandDispatcher;
struct CommandResult;
} // namespace fiji::controller

namespace fiji::view {

class ReactionDock : public QFrame {
	Q_OBJECT

public:
	using Texts = std::function<QString(const char *key)>;
	using AudioSources = std::function<QStringList()>;

	ReactionDock(model::ReactionProfiles &profiles, controller::CommandDispatcher &dispatcher, Texts texts,
		     AudioSources audioSources, QWidget *parent = nullptr);

	// OBS is exiting and the model and dispatcher are about to go: the dock stops touching them.
	void exiting();

protected:
	void hideEvent(QHideEvent *event) override; // a pinned preview must not outlive the dock

private:
	struct PoseEditor {
		QLineEdit *image = nullptr;
		QSpinBox *x = nullptr;
		QSpinBox *y = nullptr;
		QDoubleSpinBox *scale = nullptr;
		QCheckBox *loop = nullptr;
	};

	QWidget *buildPose(const QString &title, PoseEditor &editor);
	void rebuildList(const QString &select);
	void showProfile(const QString &id);
	model::ReactionProfile collect() const;
	void fill(const model::ReactionProfile &profile);
	void report(const controller::CommandResult &result); // shows a failure (a save the disk refused), or clears it
	void saveCurrent();
	void deleteCurrent();
	void preview(const QString &state);
	void setEditable(bool on);

	model::ReactionProfiles &profiles_;
	controller::CommandDispatcher &dispatcher_;
	Texts texts_;
	AudioSources audioSources_;

	bool exiting_ = false;
	QString currentId_;
	QComboBox *list_ = nullptr;
	QWidget *form_ = nullptr;
	QLineEdit *name_ = nullptr;
	QComboBox *source_ = nullptr;
	QCheckBox *useLoud_ = nullptr;
	PoseEditor idle_, talking_, loud_;
	QCheckBox *bounceOn_ = nullptr;
	QDoubleSpinBox *bounceStrength_ = nullptr;
	QSpinBox *bounceHeight_ = nullptr;
	QDoubleSpinBox *bounceSmoothing_ = nullptr;
	QCheckBox *glowOn_ = nullptr;
	QDoubleSpinBox *glowStrength_ = nullptr;
	QLineEdit *glowColor_ = nullptr;
	QDoubleSpinBox *talk_ = nullptr;
	QDoubleSpinBox *loudLevel_ = nullptr;
	QDoubleSpinBox *hysteresis_ = nullptr;
	QSpinBox *hold_ = nullptr;
	QLabel *status_ = nullptr;
};

} // namespace fiji::view
