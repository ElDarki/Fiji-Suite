#pragma once

// STATE layer: which toggle keys are switched on. A toggle key ("toggle": true, docs/decks.md) flips with each
// press: the press that turns it on runs its steps, the one that turns it off runs its release list. Views (the deck
// pages, the bot) show a key that is on with the teal fill. Kept in memory only: every toggle starts off when OBS
// starts. Qt Core only.
//
//   state   press   forget / clear
//   OFF     ON      -
//   ON      OFF     OFF

#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>

namespace fiji::state {

class DeckToggles : public QObject {
	Q_OBJECT

public:
	explicit DeckToggles(QObject *parent = nullptr);

	bool isOn(const QString &button) const { return on_.contains(button); }
	// Switches the key on or off; emits toggled when that changes something.
	void set(const QString &button, bool on);
	void forget(const QString &button); // the key was deleted, or is no longer a toggle
	void clear();
	QStringList on() const; // sorted, so answers stay stable

signals:
	void toggled(const QString &button, bool on);

private:
	QSet<QString> on_;
};

} // namespace fiji::state
