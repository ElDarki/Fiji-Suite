#include "reaction-state.hpp"

#include <limits>

namespace fiji::state {

void ReactionPhase::enter(ReactionStateMachine &machine) const
{
	machine.inStateMs_ = 0;
	machine.quietMs_ = 0;
}

void ReactionPhase::exit(ReactionStateMachine &) const {}

namespace {

class IdlePhase final : public ReactionPhase {
public:
	ReactionState id() const override { return ReactionState::Idle; }
	ReactionState next(const ReactionStateMachine &machine, double level) const override
	{
		const auto &t = machine.tuning();
		if (level >= t.talkDb) {
			return t.useLoud && level >= t.loudDb ? ReactionState::Loud : ReactionState::Talking;
		}
		return ReactionState::Idle;
	}
};

class TalkingPhase final : public ReactionPhase {
public:
	ReactionState id() const override { return ReactionState::Talking; }
	ReactionState next(const ReactionStateMachine &machine, double level) const override
	{
		const auto &t = machine.tuning();
		if (t.useLoud && level >= t.loudDb) {
			return ReactionState::Loud;
		}
		if (level < t.talkDb - t.hysteresisDb && machine.quietMs() >= t.holdMs) {
			return ReactionState::Idle;
		}
		return ReactionState::Talking;
	}
};

class LoudPhase final : public ReactionPhase {
public:
	ReactionState id() const override { return ReactionState::Loud; }
	ReactionState next(const ReactionStateMachine &machine, double level) const override
	{
		const auto &t = machine.tuning();
		if (!t.useLoud) {
			return ReactionState::Talking;
		}
		if (level < t.loudDb - t.hysteresisDb && machine.quietMs() >= t.holdMs) {
			return ReactionState::Talking;
		}
		return ReactionState::Loud;
	}
};

const ReactionPhase &phaseOf(ReactionState state)
{
	static const IdlePhase idle;
	static const TalkingPhase talking;
	static const LoudPhase loud;
	switch (state) {
	case ReactionState::Talking:
		return talking;
	case ReactionState::Loud:
		return loud;
	default:
		return idle;
	}
}

// The level below which the state counts as "quiet" and the hold timer runs.
double exitLevel(const ReactionTuning &t, ReactionState state)
{
	switch (state) {
	case ReactionState::Talking:
		return t.talkDb - t.hysteresisDb;
	case ReactionState::Loud:
		return t.loudDb - t.hysteresisDb;
	default:
		return -std::numeric_limits<double>::infinity(); // idle never leaves by going quiet
	}
}

} // namespace

ReactionStateMachine::ReactionStateMachine()
{
	phaseOf(current_).enter(*this);
}

ReactionStateMachine::~ReactionStateMachine() = default;

void ReactionStateMachine::enterState(ReactionState state)
{
	phaseOf(current_).exit(*this);
	current_ = state;
	phaseOf(current_).enter(*this);
}

bool ReactionStateMachine::tick(double level, int dtMs)
{
	if (dtMs < 0) {
		dtMs = 0;
	}
	inStateMs_ += dtMs;
	if (forced_) {
		return false;
	}
	quietMs_ = level < exitLevel(tuning_, current_) ? quietMs_ + dtMs : 0;
	const ReactionState wanted = phaseOf(current_).next(*this, level);
	if (wanted == current_) {
		return false;
	}
	enterState(wanted);
	return true;
}

void ReactionStateMachine::force(ReactionState state)
{
	forced_ = true;
	if (state != current_) {
		enterState(state);
	}
}

} // namespace fiji::state
