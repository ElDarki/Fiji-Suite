#pragma once

// CONTROLLER layer: the decks at work. Runs the deck actions through the dispatcher (the bridge, the local deck
// server, obs-websocket and the hotkeys all post them), drives the deck engine's clock, keeps the key states, and
// hands the steps that act on OBS to obs::DeckSteps. What the outside world should hear about (a key started or
// stopped, a "say in chat" or "notify" step, the decks changed) comes out as signals; the composition turns them into
// the plugin's events. Lives on the UI thread.
//
// Actions: deck.list {} -> {decks}; deck.save {deck} -> {deck}; deck.delete {id}; deck.press / deck.fire {button,
// vars?}; deck.release {button}; deck.stop {button | "all"}; deck.triggers {} -> {triggers}; deck.state {} ->
// {running: [ids], keys: {id: state}, on: [ids]}.
//
// A toggle key ("toggle": true) flips with each press or fire: turning it on runs its steps, turning it off runs its
// release list. deck.release leaves a toggle alone (letting go of the key does not switch it back).

#include "../model/deck-engine.hpp"
#include "command-dispatcher.hpp"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <functional>

namespace fiji::model {
class DeckModel;
}
namespace fiji::state {
class DeckKeys;
class DeckToggles;
} // namespace fiji::state
namespace fiji::obs {
class DeckSteps;
class DeckHotkeys;
} // namespace fiji::obs

namespace fiji::controller {

class DeckController final : public QObject, public CommandHandler, private decks::Host {
	Q_OBJECT

public:
	DeckController(model::DeckModel &model, state::DeckKeys &keys, state::DeckToggles &toggles, obs::DeckSteps &steps,
		       obs::DeckHotkeys &hotkeys, QObject *parent = nullptr);
	~DeckController() override;

	// Loads the decks, hands them to the engine and registers their hotkeys.
	void start();
	// OBS is exiting: stops every key and sound, and lets go of the hotkeys.
	void shutdown();

	QStringList actions() const override;
	CommandResult handle(const Command &command) override;

	// What a key event tells the pages and the bot (contract 1.4: "on" only for a toggle key).
	bool isToggle(const QString &button) const;
	bool isOn(const QString &button) const;
	bool isRunning(const QString &button) const { return engine_.isRunning(button); }

	// For tests: a hand-driven clock (ms) instead of the real one; the ticker then stays off.
	void setClock(std::function<qint64()> now);
	void tick();

signals:
	void decksChanged();
	void keyChanged(const QString &button, bool running);
	void toggleChanged(const QString &button, bool on);
	void say(const QString &text);
	void notice(const QString &text);

private:
	void execute(const QJsonObject &step) override;
	void buttonStateChanged(const QString &button, bool running) override;
	void changed();
	void wake();
	qint64 now() const;

	model::DeckModel &model_;
	state::DeckKeys &keys_;
	state::DeckToggles &toggles_;
	obs::DeckSteps &steps_;
	obs::DeckHotkeys &hotkeys_;
	decks::Engine engine_;
	QTimer ticker_;
	QElapsedTimer clock_;
	std::function<qint64()> handClock_;
};

} // namespace fiji::controller
