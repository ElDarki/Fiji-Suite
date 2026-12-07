#include "reaction-settings.hpp"

#include <algorithm>
#include <cmath>

namespace fiji::model {

namespace {

double clamp(double value, double low, double high)
{
	if (std::isnan(value)) {
		return low;
	}
	return std::min(high, std::max(low, value));
}

void sanitizePose(ReactionPose &pose)
{
	pose.x = clamp(pose.x, -4000, 4000);
	pose.y = clamp(pose.y, -4000, 4000);
	pose.scale = clamp(pose.scale, 0.05, 10);
}

} // namespace

void ReactionSettings::sanitize()
{
	sanitizePose(idle);
	sanitizePose(talking);
	sanitizePose(loud);
	bounce.strength = clamp(bounce.strength, 0, 2);
	bounce.maxHeight = clamp(bounce.maxHeight, 0, 1000);
	bounce.smoothing = clamp(bounce.smoothing, 0, 1);
	glow.strength = clamp(glow.strength, 0, 2);
	thresholds.talkDb = clamp(thresholds.talkDb, -80, -1); // at 0 dB nothing would ever move
	thresholds.loudDb = clamp(thresholds.loudDb, thresholds.talkDb, 0); // never below the talking level
	thresholds.hysteresisDb = clamp(thresholds.hysteresisDb, 0, 20);
	thresholds.holdMs = static_cast<int>(clamp(thresholds.holdMs, 0, 5000));
}

double levelFromDb(double db, double floorDb)
{
	if (std::isnan(db) || std::isnan(floorDb) || floorDb >= 0) {
		return 0;
	}
	return clamp((db - floorDb) / (0.0 - floorDb), 0, 1);
}

double bounceHeight(double level, const ReactionBounce &bounce)
{
	if (!bounce.enabled) {
		return 0;
	}
	return clamp(level, 0, 1) * bounce.strength * bounce.maxHeight;
}

double glowAmount(double level, const ReactionGlow &glow)
{
	if (!glow.enabled) {
		return 0;
	}
	return clamp(level * glow.strength, 0, 1);
}

double easeToward(double current, double target, int dtMs, double smoothing)
{
	if (smoothing <= 0 || dtMs <= 0) {
		return smoothing <= 0 ? target : current;
	}
	const double tauMs = clamp(smoothing, 0, 1) * 300.0; // 300 ms is the slowest setting
	const double alpha = 1.0 - std::exp(-static_cast<double>(dtMs) / tauMs);
	return current + (target - current) * alpha;
}

} // namespace fiji::model
