#pragma once

// STATE layer: the voice state of a reactive image. One class per state, each with enter()/exit(); the transitions live
// in the state classes, not in if chains in the source or the dock. Plain C++ (no Qt event loop, no OBS), ticked with
// the time since the last tick, so the OBS source can run it on the graphics thread.
//
// Levels are decibels (0 dB is full scale, very quiet is far below -60).
//   IDLE    -> TALKING  level >= talkDb                      (-> LOUD straight away when level >= loudDb and useLoud)
//   TALKING -> LOUD     level >= loudDb, useLoud
//   TALKING -> IDLE     level < talkDb - hysteresisDb for holdMs
//   LOUD    -> TALKING  level < loudDb - hysteresisDb for holdMs   (or at once when useLoud is switched off)
// force() pins a state for previews (the source's "try it" buttons); release() hands control back to the level.

#include <memory>

namespace fiji::state {

enum class ReactionState { Idle, Talking, Loud };

struct ReactionTuning {
	double talkDb = -48;
	double loudDb = -30;
	double hysteresisDb = 3;
	int holdMs = 250;
	bool useLoud = false;
};

class ReactionStateMachine;

class ReactionPhase {
public:
	virtual ~ReactionPhase() = default;
	virtual ReactionState id() const = 0;
	virtual void enter(ReactionStateMachine &machine) const;
	virtual void exit(ReactionStateMachine &machine) const;
	// The state this one wants to be in for `level` (itself when it stays).
	virtual ReactionState next(const ReactionStateMachine &machine, double level) const = 0;
};

class ReactionStateMachine {
public:
	ReactionStateMachine();
	~ReactionStateMachine();

	void setTuning(const ReactionTuning &tuning) { tuning_ = tuning; }
	const ReactionTuning &tuning() const { return tuning_; }

	ReactionState state() const { return current_; }
	// Milliseconds spent in the current state (drives a .gif that plays once).
	int msInState() const { return inStateMs_; }
	// How long the level has stayed below the current state's exit point.
	int quietMs() const { return quietMs_; }

	// Advances the clock and decides. True when the state changed.
	bool tick(double db, int dtMs);
	void force(ReactionState state);
	void release() { forced_ = false; }
	bool forced() const { return forced_; }

private:
	friend class ReactionPhase;
	void enterState(ReactionState state);

	ReactionTuning tuning_;
	ReactionState current_ = ReactionState::Idle;
	int inStateMs_ = 0;
	int quietMs_ = 0;
	bool forced_ = false;
};

} // namespace fiji::state
