#include "reaction-profile.hpp"

#include "local-store.hpp"

#include <QJsonArray>
#include <QUuid>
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

QString key(const char *name)
{
	return QString::fromLatin1(name);
}

QJsonObject poseJson(const ReactionPose &pose)
{
	return {{key("image"), pose.image},
		{key("x"), pose.x},
		{key("y"), pose.y},
		{key("scale"), pose.scale},
		{key("loop"), pose.loop}};
}

ReactionPose poseFrom(const QJsonObject &o)
{
	ReactionPose pose;
	pose.image = o.value(key("image")).toString();
	pose.x = clamp(o.value(key("x")).toDouble(0), -4000, 4000);
	pose.y = clamp(o.value(key("y")).toDouble(0), -4000, 4000);
	pose.scale = clamp(o.value(key("scale")).toDouble(1.0), 0.05, 10);
	pose.loop = o.value(key("loop")).toBool(true);
	return pose;
}

} // namespace

QJsonObject ReactionProfile::toJson() const
{
	return {{key("id"), id},
		{key("name"), name},
		{key("audio_source"), audioSource},
		{key("use_loud"), useLoud},
		{key("idle"), poseJson(idle)},
		{key("talking"), poseJson(talking)},
		{key("loud"), poseJson(loud)},
		{key("bounce"),
		 QJsonObject{{key("enabled"), bounce.enabled},
			     {key("strength"), bounce.strength},
			     {key("max_height"), bounce.maxHeight},
			     {key("smoothing"), bounce.smoothing}}},
		{key("glow"),
		 QJsonObject{{key("enabled"), glow.enabled}, {key("strength"), glow.strength}, {key("color"), glow.color}}},
		{key("thresholds"),
		 QJsonObject{{key("talk"), thresholds.talk},
			     {key("loud"), thresholds.loud},
			     {key("hysteresis"), thresholds.hysteresis},
			     {key("hold_ms"), thresholds.holdMs}}}};
}

ReactionProfile ReactionProfile::fromJson(const QJsonObject &o)
{
	ReactionProfile p;
	p.id = o.value(key("id")).toString();
	p.name = o.value(key("name")).toString();
	p.audioSource = o.value(key("audio_source")).toString();
	p.useLoud = o.value(key("use_loud")).toBool(false);
	p.idle = poseFrom(o.value(key("idle")).toObject());
	p.talking = poseFrom(o.value(key("talking")).toObject());
	p.loud = poseFrom(o.value(key("loud")).toObject());

	const auto bounce = o.value(key("bounce")).toObject();
	p.bounce.enabled = bounce.value(key("enabled")).toBool(true);
	p.bounce.strength = clamp(bounce.value(key("strength")).toDouble(1.0), 0, 2);
	p.bounce.maxHeight = clamp(bounce.value(key("max_height")).toDouble(40), 0, 1000);
	p.bounce.smoothing = clamp(bounce.value(key("smoothing")).toDouble(0.5), 0, 1);

	const auto glow = o.value(key("glow")).toObject();
	p.glow.enabled = glow.value(key("enabled")).toBool(false);
	p.glow.strength = clamp(glow.value(key("strength")).toDouble(1.0), 0, 2);
	p.glow.color = glow.value(key("color")).toString(QStringLiteral("#ffffff"));

	const auto t = o.value(key("thresholds")).toObject();
	p.thresholds.talk = clamp(t.value(key("talk")).toDouble(0.2), 0, 1);
	p.thresholds.loud = clamp(t.value(key("loud")).toDouble(0.5), 0, 1);
	if (p.thresholds.loud < p.thresholds.talk) {
		p.thresholds.loud = p.thresholds.talk; // "loud" can never sit below "talking"
	}
	p.thresholds.hysteresis = clamp(t.value(key("hysteresis")).toDouble(0.02), 0, 0.5);
	p.thresholds.holdMs = static_cast<int>(clamp(t.value(key("hold_ms")).toDouble(250), 0, 5000));
	return p;
}

double levelFromDb(double db)
{
	if (std::isnan(db)) {
		return 0;
	}
	return clamp((db + 60.0) / 60.0, 0, 1);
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

ReactionProfiles::ReactionProfiles(LocalStore &store, QObject *parent) : QObject(parent), store_(store) {}

void ReactionProfiles::load()
{
	profiles_.clear();
	const auto root = store_.load(QLatin1String(kStoreKey));
	for (const auto &value : root.value(QStringLiteral("profiles")).toArray()) {
		auto profile = ReactionProfile::fromJson(value.toObject());
		if (!profile.id.isEmpty()) {
			profiles_.append(profile);
		}
	}
}

bool ReactionProfiles::persist()
{
	QJsonArray array;
	for (const auto &profile : profiles_) {
		array.append(profile.toJson());
	}
	saveOk_ = store_.save(QLatin1String(kStoreKey),
			      QJsonObject{{QStringLiteral("version"), 1}, {QStringLiteral("profiles"), array}});
	return saveOk_;
}

bool ReactionProfiles::find(const QString &id, ReactionProfile *out) const
{
	for (const auto &profile : profiles_) {
		if (profile.id == id) {
			if (out) {
				*out = profile;
			}
			return true;
		}
	}
	return false;
}

ReactionProfile ReactionProfiles::save(ReactionProfile profile)
{
	// round-trip through JSON so out-of-range values are clamped the same way as when loading
	profile = ReactionProfile::fromJson(profile.toJson());
	if (profile.id.isEmpty()) {
		profile.id = QUuid::createUuid().toString(QUuid::Id128).left(12);
	}
	if (profile.name.trimmed().isEmpty()) {
		profile.name = QStringLiteral("Reaction");
	}
	bool replaced = false;
	for (auto &existing : profiles_) {
		if (existing.id == profile.id) {
			existing = profile;
			replaced = true;
			break;
		}
	}
	if (!replaced) {
		profiles_.append(profile);
	}
	persist();
	emit profilesChanged();
	return profile;
}

bool ReactionProfiles::remove(const QString &id)
{
	for (int i = 0; i < profiles_.size(); ++i) {
		if (profiles_[i].id == id) {
			profiles_.removeAt(i);
			persist();
			emit profilesChanged();
			return true;
		}
	}
	return false;
}

} // namespace fiji::model
