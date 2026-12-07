#include "reactive-image-source.hpp"

#include "../model/reaction-profile.hpp"
#include "../obs/obs-audio-level.hpp"
#include "../state/reaction-state.hpp"

#include <obs-module.h>
#include <graphics/image-file.h>

#include <QColor>
#include <QFileInfo>
#include <QString>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

namespace fiji::app {

namespace {

constexpr const char *kSourceId = "fiji_reactive_image";
constexpr qint64 kMaxImageBytes = 64LL * 1024 * 1024; // a bigger file is refused, a .gif this size would eat the RAM
constexpr int kRetryMs = 1000;                        // how often a missing audio source is looked for again

// ---- the profiles and previews the sources read -----------------------------------------------------------
// A copy of the profiles, written on the UI thread and read under the lock by any thread: OBS runs a video source's
// update() on the graphics thread, so the sources must not touch the model itself.
std::mutex g_profilesLock;
QList<model::ReactionProfile> g_profiles;

// An empty id means the first profile: the properties list shows it selected, but OBS only saves a choice the user
// makes, so a new source would otherwise stay blank until the profile was picked again.
bool findProfile(const std::string &id, model::ReactionProfile *out)
{
	std::lock_guard<std::mutex> guard(g_profilesLock);
	if (id.empty() && !g_profiles.isEmpty()) {
		*out = g_profiles.first();
		return true;
	}
	for (const auto &profile : g_profiles) {
		if (profile.id.toStdString() == id) {
			*out = profile;
			return true;
		}
	}
	return false;
}

std::mutex g_previewLock;
std::unordered_map<std::string, int> g_preview; // profile id -> pinned state

int previewFor(const std::string &id)
{
	std::lock_guard<std::mutex> guard(g_previewLock);
	const auto found = g_preview.find(id);
	return found == g_preview.end() ? -1 : found->second;
}

// ---- one picture: libobs's gs_image_file_ex (OBS 33) ---------------------------------------------------------
// The libobs image struct lives on the heap so moving a Picture never moves it.
struct Picture {
	std::unique_ptr<gs_image_file_ex_t> file;
	std::string path;
	bool ready = false;
	bool done = false; // a .gif that plays once has reached its last frame

	bool load(const std::string &p)
	{
		path = p;
		if (p.empty()) {
			return false;
		}
		if (QFileInfo(QString::fromStdString(p)).size() > kMaxImageBytes) {
			blog(LOG_WARNING, "[Fiji Suite] reactive image: '%s' is bigger than 64 MiB, not loaded", p.c_str());
			return false;
		}
		file = std::make_unique<gs_image_file_ex_t>();
		std::memset(file.get(), 0, sizeof(*file));
		gs_image_file_ex_init(file.get(), p.c_str(), GS_IMAGE_ALPHA_PREMULTIPLY);
		if (!file->loaded) {
			release();
			blog(LOG_WARNING, "[Fiji Suite] reactive image: could not load '%s'", p.c_str());
			return false;
		}
		obs_enter_graphics();
		gs_image_file_ex_init_texture(file.get());
		obs_leave_graphics();
		ready = file->texture != nullptr;
		return ready;
	}

	void release()
	{
		if (file) {
			obs_enter_graphics();
			gs_image_file_ex_free(file.get());
			obs_leave_graphics();
		}
		file.reset();
		ready = false;
	}

	void restart()
	{
		if (!ready || !file->is_animated_gif) {
			return;
		}
		file->cur_time = 0;
		file->cur_frame = 0;
		file->cur_loop = 0;
		done = false;
		gs_image_file_ex_update_texture(file.get()); // already on the graphics thread (video_tick)
	}

	// Graphics thread.
	void tick(uint64_t ns, bool loop)
	{
		if (!ready || done || !file->is_animated_gif) {
			return;
		}
		const int before = file->cur_frame;
		if (gs_image_file_ex_tick(file.get(), ns)) {
			if (!loop && file->cur_frame < before) {
				file->cur_frame = before; // wrapped: stay on the last frame instead
				done = true;
				return;
			}
			gs_image_file_ex_update_texture(file.get());
		}
	}

	gs_texture_t *texture() const { return ready ? file->texture : nullptr; }
	uint32_t width() const { return ready ? file->cx : 0; }
	uint32_t height() const { return ready ? file->cy : 0; }
};

// premultiplied-alpha image with a glow: brightens toward `tint` by `glow` (0..1)
const char *kGlowEffect = R"(
uniform float4x4 ViewProj;
uniform texture2d image;
uniform float4 tint;
uniform float glow;

sampler_state def_sampler {
	Filter = Linear;
	AddressU = Clamp;
	AddressV = Clamp;
};

struct VertInOut {
	float4 pos : POSITION;
	float2 uv : TEXCOORD0;
};

VertInOut VSDefault(VertInOut vert_in)
{
	VertInOut vert_out;
	vert_out.pos = mul(float4(vert_in.pos.xyz, 1.0), ViewProj);
	vert_out.uv = vert_in.uv;
	return vert_out;
}

float4 PSGlow(VertInOut vert_in) : TARGET
{
	float4 c = image.Sample(def_sampler, vert_in.uv);
	c.rgb = min(c.rgb * (1.0 + glow * 0.5) + tint.rgb * c.a * glow * 0.45, float3(c.a, c.a, c.a));
	return c;
}

technique Draw
{
	pass
	{
		vertex_shader = VSDefault(vert_in);
		pixel_shader = PSGlow(vert_in);
	}
}
)";

struct ReactiveImage {
	obs_source_t *source = nullptr;

	std::mutex lock; // the profile, pictures and subscription; never taken by the audio callback
	std::string profileId;
	model::ReactionProfile profile;
	bool hasProfile = false;
	Picture pictures[3]; // idle, talking, loud
	std::unique_ptr<fiji::obs::AudioLevelSubscription> subscription;
	std::string subscribedTo;
	bool reloadPending = false;
	std::atomic<uint32_t> width{0};
	std::atomic<uint32_t> height{0};

	std::atomic<double> db{-100.0}; // written by the audio thread

	state::ReactionStateMachine machine;
	double shown = 0;     // eased level that drives the bounce and glow
	double pulse = 0;     // previews: a fake voice
	int retryMs = 0;
	int staleMs = 0; // time since the listener was last checked
	state::ReactionState lastState = state::ReactionState::Idle;
	int lastSlot = 0;

	gs_effect_t *effect = nullptr;
	fiji::obs::ObsAudioLevels levels;
};

state::ReactionTuning tuningOf(const model::ReactionProfile &p)
{
	state::ReactionTuning t;
	t.talk = p.thresholds.talk;
	t.loud = p.thresholds.loud;
	t.hysteresis = p.thresholds.hysteresis;
	t.holdMs = p.thresholds.holdMs;
	t.useLoud = p.useLoud;
	return t;
}

const model::ReactionPose &poseOf(const model::ReactionProfile &p, int index)
{
	return index == 0 ? p.idle : (index == 1 ? p.talking : p.loud);
}

// Which picture a state shows: "loud" falls back to "talking", and an empty slot falls back to idle.
int slotFor(const ReactiveImage &s, state::ReactionState which)
{
	int slot = which == state::ReactionState::Idle ? 0 : (which == state::ReactionState::Talking ? 1 : 2);
	if (slot == 2 && !s.pictures[2].ready) {
		slot = 1;
	}
	if (slot == 1 && !s.pictures[1].ready) {
		slot = 0;
	}
	return slot;
}

const char *getName(void *)
{
	return obs_module_text("ReactiveImage");
}

constexpr uint32_t kNoProfileSize = 256; // a source with no profile keeps a size so it can still be selected

// Runs on the graphics thread (OBS defers a video source's update there), and on the UI thread from create().
void update(void *data, obs_data_t *settings)
{
	auto *s = static_cast<ReactiveImage *>(data);
	std::string id = obs_data_get_string(settings, "profile");

	model::ReactionProfile profile;
	const bool found = findProfile(id, &profile);
	if (found && id != profile.id.toStdString()) {
		id = profile.id.toStdString(); // an empty id became the first profile: keep that choice
		obs_data_set_string(settings, "profile", id.c_str());
	}

	// Pictures whose file did not change stay loaded (saving another profile must not reload and restart them).
	bool reuse[3] = {false, false, false};
	Picture fresh[3];
	if (found) {
		{
			std::lock_guard<std::mutex> guard(s->lock);
			for (int i = 0; i < 3; ++i) {
				const auto path = poseOf(profile, i).image.toStdString();
				reuse[i] = s->hasProfile && s->pictures[i].path == path && (path.empty() || s->pictures[i].ready);
			}
		}
		// load the rest outside the lock (decoding a .gif can take a while)
		for (int i = 0; i < 3; ++i) {
			if (!reuse[i]) {
				fresh[i].load(poseOf(profile, i).image.toStdString());
			}
		}
	}

	std::unique_ptr<fiji::obs::AudioLevelSubscription> stale;
	Picture old[3];
	{
		std::lock_guard<std::mutex> guard(s->lock);
		s->profileId = id;
		s->hasProfile = found;
		if (found) {
			s->profile = profile;
			s->machine.setTuning(tuningOf(profile));
			for (int i = 0; i < 3; ++i) {
				if (!reuse[i]) {
					std::swap(old[i], s->pictures[i]);
					s->pictures[i] = std::move(fresh[i]);
				}
			}
			uint32_t w = 1, h = 1;
			for (int i = 0; i < 3; ++i) {
				const auto &pose = poseOf(profile, i);
				w = std::max<uint32_t>(w, static_cast<uint32_t>(s->pictures[i].width() * pose.scale));
				h = std::max<uint32_t>(h, static_cast<uint32_t>(s->pictures[i].height() * pose.scale));
			}
			s->width = w;
			s->height = h + static_cast<uint32_t>(profile.bounce.enabled ? profile.bounce.maxHeight * profile.bounce.strength : 0);
			if (s->subscribedTo != profile.audioSource.toStdString()) {
				stale = std::move(s->subscription); // listens to something else now
				s->subscribedTo.clear();
				s->db.store(-100.0, std::memory_order_relaxed); // the old level must not stick
				s->retryMs = kRetryMs;
			}
		} else {
			// the profile is gone (deleted): let go of everything it held
			for (int i = 0; i < 3; ++i) {
				std::swap(old[i], s->pictures[i]);
			}
			stale = std::move(s->subscription);
			s->subscribedTo.clear();
			s->db.store(-100.0, std::memory_order_relaxed);
			s->width = kNoProfileSize;
			s->height = kNoProfileSize;
		}
	}
	stale.reset();
	for (auto &picture : old) {
		picture.release();
	}
}

void *create(obs_data_t *settings, obs_source_t *source)
{
	auto *s = new ReactiveImage;
	s->source = source;
	update(s, settings);
	return s;
}

void destroy(void *data)
{
	auto *s = static_cast<ReactiveImage *>(data);
	// The volmeter first: its callback (OBS's audio thread) writes into this object, so it must be gone before
	// anything else is freed.
	{
		std::unique_ptr<fiji::obs::AudioLevelSubscription> sub;
		{
			std::lock_guard<std::mutex> guard(s->lock);
			sub = std::move(s->subscription);
		}
		sub.reset();
	}
	for (auto &picture : s->pictures) {
		picture.release();
	}
	if (s->effect) {
		obs_enter_graphics();
		gs_effect_destroy(s->effect);
		obs_leave_graphics();
	}
	delete s;
}

uint32_t getWidth(void *data)
{
	return static_cast<ReactiveImage *>(data)->width;
}

uint32_t getHeight(void *data)
{
	return static_cast<ReactiveImage *>(data)->height;
}

// Graphics thread.
void videoTick(void *data, float seconds)
{
	auto *s = static_cast<ReactiveImage *>(data);
	const int dtMs = std::max(1, static_cast<int>(std::lround(seconds * 1000.0f)));
	std::unique_ptr<fiji::obs::AudioLevelSubscription> dropped; // destroyed after the lock is released
	std::unique_lock<std::mutex> guard(s->lock);
	if (!s->hasProfile) {
		return;
	}

	// A listener whose source was removed, renamed or re-created listens to nothing: check once a second, drop it
	// and listen again, and forget the last level so the avatar does not stay stuck on it.
	if (s->subscription) {
		s->staleMs += dtMs;
		if (s->staleMs >= kRetryMs) {
			s->staleMs = 0;
			if (s->subscription->stale()) {
				dropped = std::move(s->subscription);
				s->subscribedTo.clear();
				s->db.store(-100.0, std::memory_order_relaxed);
				s->retryMs = kRetryMs; // look again on this very tick
			}
		}
	}

	// a missing audio source (not loaded yet, renamed) is looked for again every second
	if (!s->subscription && !s->profile.audioSource.isEmpty()) {
		s->retryMs += dtMs;
		if (s->retryMs >= kRetryMs) {
			s->retryMs = 0;
			const auto name = s->profile.audioSource.toStdString();
			s->subscription = s->levels.listen(name, [s](double db) { s->db.store(db, std::memory_order_relaxed); });
			if (s->subscription) {
				s->subscribedTo = name;
			}
		}
	}

	const int pinned = previewFor(s->profileId);
	double level = model::levelFromDb(s->db.load(std::memory_order_relaxed));
	if (pinned >= 0) {
		s->machine.force(static_cast<state::ReactionState>(pinned));
		s->pulse += seconds * 6.0;
		const double wave = 0.5 + 0.5 * std::sin(s->pulse);
		level = pinned == 0 ? 0.0 : (pinned == 1 ? 0.2 + 0.3 * wave : 0.6 + 0.4 * wave);
	} else if (s->machine.forced()) {
		s->machine.release();
	}
	s->machine.tick(level, dtMs);

	const auto current = s->machine.state();
	const int slot = slotFor(*s, current);
	if (current != s->lastState) {
		s->lastState = current;
		if (slot != s->lastSlot) {
			s->pictures[slot].restart(); // talking and loud sharing one picture must not restart its gif
		}
	}
	s->lastSlot = slot;
	s->pictures[slot].tick(static_cast<uint64_t>(seconds * 1.0e9f), poseOf(s->profile, slot).loop);

	const double target = current == state::ReactionState::Idle ? 0.0 : level;
	s->shown = model::easeToward(s->shown, target, dtMs, s->profile.bounce.smoothing);
}

// Graphics thread.
void videoRender(void *data, gs_effect_t *)
{
	auto *s = static_cast<ReactiveImage *>(data);
	std::lock_guard<std::mutex> guard(s->lock);
	if (!s->hasProfile) {
		return;
	}
	const int slot = slotFor(*s, s->machine.state());
	Picture &picture = s->pictures[slot];
	gs_texture_t *texture = picture.texture();
	if (!texture) {
		return;
	}
	if (!s->effect) {
		char *error = nullptr;
		s->effect = gs_effect_create(kGlowEffect, "fiji-reactive-image", &error);
		if (error) {
			blog(LOG_WARNING, "[Fiji Suite] reactive image effect: %s", error);
			bfree(error);
		}
	}
	gs_effect_t *effect = s->effect ? s->effect : obs_get_base_effect(OBS_EFFECT_DEFAULT);

	const auto &pose = poseOf(s->profile, slot);
	const float w = static_cast<float>(picture.width() * pose.scale);
	const float h = static_cast<float>(picture.height() * pose.scale);
	const float lift = static_cast<float>(model::bounceHeight(s->shown, s->profile.bounce));
	// centred across the source, resting on its bottom edge, rising with the voice
	const float x = (static_cast<float>(s->width.load()) - w) / 2.0f + static_cast<float>(pose.x);
	const float y = static_cast<float>(s->height.load()) - h - lift + static_cast<float>(pose.y);

	gs_eparam_t *image = gs_effect_get_param_by_name(effect, "image");
	gs_effect_set_texture(image, texture);
	if (s->effect) {
		const QColor color(s->profile.glow.color);
		vec4 tint;
		vec4_set(&tint, color.isValid() ? color.redF() : 1.0f, color.isValid() ? color.greenF() : 1.0f,
			 color.isValid() ? color.blueF() : 1.0f, 1.0f);
		gs_effect_set_vec4(gs_effect_get_param_by_name(effect, "tint"), &tint);
		gs_effect_set_float(gs_effect_get_param_by_name(effect, "glow"),
				    static_cast<float>(model::glowAmount(s->shown, s->profile.glow)));
	}

	const bool srgb = gs_framebuffer_srgb_enabled();
	gs_enable_framebuffer_srgb(false);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	gs_matrix_push();
	gs_matrix_translate3f(x, y, 0.0f);
	while (gs_effect_loop(effect, "Draw")) {
		gs_draw_sprite(texture, 0, static_cast<uint32_t>(w), static_cast<uint32_t>(h));
	}
	gs_matrix_pop();
	gs_blend_state_pop();
	gs_enable_framebuffer_srgb(srgb);
}

obs_properties_t *getProperties(void *)
{
	obs_properties_t *props = obs_properties_create();
	obs_property_t *list = obs_properties_add_list(props, "profile", obs_module_text("ReactiveImage.Profile"),
						       OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	{
		std::lock_guard<std::mutex> guard(g_profilesLock);
		for (const auto &profile : g_profiles) {
			obs_property_list_add_string(list, profile.name.toUtf8().constData(), profile.id.toUtf8().constData());
		}
	}
	obs_properties_add_text(props, "hint", obs_module_text("ReactiveImage.Hint"), OBS_TEXT_INFO);
	return props;
}

} // namespace

void setReactionProfiles(const QList<model::ReactionProfile> &profiles)
{
	std::lock_guard<std::mutex> guard(g_profilesLock);
	g_profiles = profiles;
}

void registerReactiveImage()
{
	static obs_source_info info = {};
	info.id = kSourceId;
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW;
	info.icon_type = OBS_ICON_TYPE_IMAGE;
	info.get_name = getName;
	info.create = create;
	info.destroy = destroy;
	info.update = update;
	info.get_width = getWidth;
	info.get_height = getHeight;
	info.video_tick = videoTick;
	info.video_render = videoRender;
	info.get_properties = getProperties;
	obs_register_source(&info);
}

namespace {
bool refreshOne(void *, obs_source_t *source)
{
	if (std::strcmp(obs_source_get_unversioned_id(source), kSourceId) == 0) {
		obs_data_t *settings = obs_source_get_settings(source);
		obs_source_update(source, settings);
		obs_data_release(settings);
	}
	return true;
}
} // namespace

void refreshReactiveImages()
{
	obs_enum_sources(refreshOne, nullptr);
}

void setReactionPreview(const QString &profileId, int pinned)
{
	std::lock_guard<std::mutex> guard(g_previewLock);
	if (pinned < 0) {
		g_preview.erase(profileId.toStdString());
	} else {
		g_preview[profileId.toStdString()] = pinned;
	}
}

} // namespace fiji::app
