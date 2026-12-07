#include "reactive-image-source.hpp"

#include "../model/reaction-settings.hpp"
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
#include <unordered_set>

namespace fiji::app {

namespace {

constexpr const char *kSourceId = "fiji_reactive_image";
constexpr qint64 kMaxImageBytes = 64LL * 1024 * 1024; // a bigger file is refused, a .gif this size would eat the RAM
constexpr int kRetryMs = 1000;                        // how often the audio source is looked for / checked again
constexpr int kPreviewMs = 10000;                     // a "try it" button lets go by itself after this long
constexpr uint32_t kNoPictureSize = 256;              // a source with no picture yet keeps a size so it can be selected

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

	std::mutex lock; // the settings, pictures and subscription; never taken by the audio callback
	model::ReactionSettings settings;
	Picture pictures[3]; // idle, talking, loud
	std::unique_ptr<fiji::obs::AudioLevelSubscription> subscription;
	std::string subscribedTo;
	std::atomic<uint32_t> width{kNoPictureSize};
	std::atomic<uint32_t> height{kNoPictureSize};

	std::atomic<double> db{-100.0}; // written by the audio thread
	std::atomic<int> previewState{-1}; // a "try it" button: 0 idle, 1 talking, 2 loud, -1 the voice
	std::atomic<int> previewMsLeft{0};

	state::ReactionStateMachine machine;
	double shown = 0; // eased 0..1 level that drives the bounce and glow
	double pulse = 0; // previews: a pretend voice
	int retryMs = 0;
	int staleMs = 0; // time since the listener was last checked
	state::ReactionState lastState = state::ReactionState::Idle;
	int lastSlot = 0;

	gs_effect_t *effect = nullptr;
	fiji::obs::ObsAudioLevels levels;
};

// The sources alive right now: the properties window's buttons carry a raw pointer and must not touch a freed source.
std::mutex g_aliveLock;
std::unordered_set<ReactiveImage *> g_alive;

const char *kSlots[3] = {"idle", "talking", "loud"};

std::string key(const char *slot, const char *field)
{
	return std::string(slot) + "_" + field;
}

model::ReactionPose readPose(obs_data_t *d, const char *slot)
{
	model::ReactionPose pose;
	pose.image = QString::fromUtf8(obs_data_get_string(d, key(slot, "image").c_str()));
	pose.x = static_cast<double>(obs_data_get_int(d, key(slot, "x").c_str()));
	pose.y = static_cast<double>(obs_data_get_int(d, key(slot, "y").c_str()));
	pose.scale = obs_data_get_double(d, key(slot, "scale").c_str());
	pose.loop = obs_data_get_bool(d, key(slot, "loop").c_str());
	return pose;
}

model::ReactionSettings readSettings(obs_data_t *d)
{
	model::ReactionSettings r;
	r.audioSource = QString::fromUtf8(obs_data_get_string(d, "audio_source"));
	r.useLoud = obs_data_get_bool(d, "use_loud");
	r.idle = readPose(d, "idle");
	r.talking = readPose(d, "talking");
	r.loud = readPose(d, "loud");
	r.bounce.enabled = obs_data_get_bool(d, "bounce_enabled");
	r.bounce.strength = obs_data_get_double(d, "bounce_strength");
	r.bounce.maxHeight = static_cast<double>(obs_data_get_int(d, "bounce_height"));
	r.bounce.smoothing = obs_data_get_double(d, "bounce_smoothing");
	r.glow.enabled = obs_data_get_bool(d, "glow_enabled");
	r.glow.strength = obs_data_get_double(d, "glow_strength");
	const long long rgba = obs_data_get_int(d, "glow_color"); // OBS colours are 0xAABBGGRR
	r.glow.color = QColor(static_cast<int>(rgba & 0xff), static_cast<int>((rgba >> 8) & 0xff),
			      static_cast<int>((rgba >> 16) & 0xff))
			       .name();
	r.thresholds.talkDb = obs_data_get_double(d, "talk_db");
	r.thresholds.loudDb = obs_data_get_double(d, "loud_db");
	r.thresholds.hysteresisDb = obs_data_get_double(d, "hysteresis_db");
	r.thresholds.holdMs = static_cast<int>(obs_data_get_int(d, "hold_ms"));
	r.sanitize();
	return r;
}

void getDefaults(obs_data_t *d)
{
	const model::ReactionSettings fresh;
	obs_data_set_default_string(d, "audio_source", "");
	obs_data_set_default_bool(d, "use_loud", fresh.useLoud);
	for (const char *slot : kSlots) {
		obs_data_set_default_string(d, key(slot, "image").c_str(), "");
		obs_data_set_default_int(d, key(slot, "x").c_str(), 0);
		obs_data_set_default_int(d, key(slot, "y").c_str(), 0);
		obs_data_set_default_double(d, key(slot, "scale").c_str(), 1.0);
		obs_data_set_default_bool(d, key(slot, "loop").c_str(), true);
	}
	obs_data_set_default_bool(d, "bounce_enabled", fresh.bounce.enabled);
	obs_data_set_default_double(d, "bounce_strength", fresh.bounce.strength);
	obs_data_set_default_int(d, "bounce_height", static_cast<long long>(fresh.bounce.maxHeight));
	obs_data_set_default_double(d, "bounce_smoothing", fresh.bounce.smoothing);
	obs_data_set_default_bool(d, "glow_enabled", fresh.glow.enabled);
	obs_data_set_default_double(d, "glow_strength", fresh.glow.strength);
	obs_data_set_default_int(d, "glow_color", 0xFFFFFFFFLL);
	obs_data_set_default_double(d, "talk_db", fresh.thresholds.talkDb);
	obs_data_set_default_double(d, "loud_db", fresh.thresholds.loudDb);
	obs_data_set_default_double(d, "hysteresis_db", fresh.thresholds.hysteresisDb);
	obs_data_set_default_int(d, "hold_ms", fresh.thresholds.holdMs);
}

state::ReactionTuning tuningOf(const model::ReactionSettings &r)
{
	state::ReactionTuning t;
	t.talkDb = r.thresholds.talkDb;
	t.loudDb = r.thresholds.loudDb;
	t.hysteresisDb = r.thresholds.hysteresisDb;
	t.holdMs = r.thresholds.holdMs;
	t.useLoud = r.useLoud;
	return t;
}

const model::ReactionPose &poseOf(const model::ReactionSettings &r, int index)
{
	return index == 0 ? r.idle : (index == 1 ? r.talking : r.loud);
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

// OBS runs a video source's update on the graphics thread (deferred into video_tick); create() calls it directly on
// the UI thread. Nothing here may assume which one it is.
void update(void *data, obs_data_t *settingsData)
{
	auto *s = static_cast<ReactiveImage *>(data);
	const model::ReactionSettings next = readSettings(settingsData);

	// Pictures whose file did not change stay loaded (changing the bounce must not reload and restart a gif).
	bool reuse[3] = {false, false, false};
	Picture fresh[3];
	{
		std::lock_guard<std::mutex> guard(s->lock);
		for (int i = 0; i < 3; ++i) {
			const auto path = poseOf(next, i).image.toStdString();
			reuse[i] = s->pictures[i].path == path && (path.empty() || s->pictures[i].ready);
		}
	}
	// load the rest outside the lock (decoding a .gif can take a while)
	for (int i = 0; i < 3; ++i) {
		if (!reuse[i]) {
			fresh[i].load(poseOf(next, i).image.toStdString());
		}
	}

	std::unique_ptr<fiji::obs::AudioLevelSubscription> stale;
	Picture old[3];
	{
		std::lock_guard<std::mutex> guard(s->lock);
		s->settings = next;
		s->machine.setTuning(tuningOf(next));
		for (int i = 0; i < 3; ++i) {
			if (!reuse[i]) {
				std::swap(old[i], s->pictures[i]);
				s->pictures[i] = std::move(fresh[i]);
			} else if (poseOf(next, i).loop) {
				s->pictures[i].done = false; // Loop switched back on: a gif that had stopped plays again
			}
		}
		uint32_t w = 1, h = 1;
		for (int i = 0; i < 3; ++i) {
			const auto &pose = poseOf(next, i);
			w = std::max<uint32_t>(w, static_cast<uint32_t>(s->pictures[i].width() * pose.scale));
			h = std::max<uint32_t>(h, static_cast<uint32_t>(s->pictures[i].height() * pose.scale));
		}
		if (w == 1 && h == 1) {
			w = h = kNoPictureSize; // nothing loaded yet
		}
		s->width = w;
		s->height = h + static_cast<uint32_t>(next.bounce.enabled ? next.bounce.maxHeight * next.bounce.strength : 0);
		if (s->subscribedTo != next.audioSource.toStdString()) {
			stale = std::move(s->subscription); // listens to something else now
			s->subscribedTo.clear();
			s->db.store(-100.0, std::memory_order_relaxed); // the old level must not stick
			s->retryMs = kRetryMs;
		}
	}
	stale.reset();
	for (auto &picture : old) {
		picture.release();
	}
}

void *create(obs_data_t *settingsData, obs_source_t *source)
{
	auto *s = new ReactiveImage;
	s->source = source;
	update(s, settingsData);
	{
		std::lock_guard<std::mutex> guard(g_aliveLock);
		g_alive.insert(s);
	}
	return s;
}

void destroy(void *data)
{
	auto *s = static_cast<ReactiveImage *>(data);
	{
		// no button of an open properties window may reach this source any more
		std::lock_guard<std::mutex> guard(g_aliveLock);
		g_alive.erase(s);
	}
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
	if (!s->subscription && !s->settings.audioSource.isEmpty()) {
		s->retryMs += dtMs;
		if (s->retryMs >= kRetryMs) {
			s->retryMs = 0;
			const auto name = s->settings.audioSource.toStdString();
			s->subscription = s->levels.listen(name, [s](double db) { s->db.store(db, std::memory_order_relaxed); });
			if (s->subscription) {
				s->subscribedTo = name;
			}
		}
	}

	// a "try it" button pins a state for a few seconds, so it can never stay stuck on stream
	int pinned = s->previewState.load();
	if (pinned >= 0) {
		if (s->previewMsLeft.fetch_sub(dtMs) - dtMs <= 0) {
			s->previewState = -1;
			pinned = -1;
		}
	}

	const auto &th = s->settings.thresholds;
	double db = s->db.load(std::memory_order_relaxed);
	if (pinned >= 0) {
		s->machine.force(static_cast<state::ReactionState>(pinned));
		s->pulse += seconds * 6.0;
		const double wave = 0.5 + 0.5 * std::sin(s->pulse);
		const double top = s->settings.useLoud ? th.loudDb : 0.0;
		db = pinned == 0 ? -100.0
				 : (pinned == 1 ? th.talkDb + (top - th.talkDb) * (0.3 + 0.3 * wave)
						: th.loudDb + (0.0 - th.loudDb) * (0.3 + 0.6 * wave));
	} else if (s->machine.forced()) {
		s->machine.release();
	}
	s->machine.tick(db, dtMs);

	const auto current = s->machine.state();
	const int slot = slotFor(*s, current);
	if (current != s->lastState) {
		s->lastState = current;
		if (slot != s->lastSlot) {
			s->pictures[slot].restart(); // talking and loud sharing one picture must not restart its gif
		}
	}
	s->lastSlot = slot;
	s->pictures[slot].tick(static_cast<uint64_t>(seconds * 1.0e9f), poseOf(s->settings, slot).loop);

	const double target =
		current == state::ReactionState::Idle ? 0.0 : model::levelFromDb(db, th.talkDb);
	s->shown = model::easeToward(s->shown, target, dtMs, s->settings.bounce.smoothing);
}

// Graphics thread.
void videoRender(void *data, gs_effect_t *)
{
	auto *s = static_cast<ReactiveImage *>(data);
	std::lock_guard<std::mutex> guard(s->lock);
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

	const auto &pose = poseOf(s->settings, slot);
	const float w = static_cast<float>(picture.width() * pose.scale);
	const float h = static_cast<float>(picture.height() * pose.scale);
	const float lift = static_cast<float>(model::bounceHeight(s->shown, s->settings.bounce));
	// centred across the source, resting on its bottom edge, rising with the voice
	const float x = (static_cast<float>(s->width.load()) - w) / 2.0f + static_cast<float>(pose.x);
	const float y = static_cast<float>(s->height.load()) - h - lift + static_cast<float>(pose.y);

	gs_eparam_t *image = gs_effect_get_param_by_name(effect, "image");
	gs_effect_set_texture(image, texture);
	if (s->effect) {
		const QColor color(s->settings.glow.color);
		vec4 tint;
		vec4_set(&tint, color.isValid() ? color.redF() : 1.0f, color.isValid() ? color.greenF() : 1.0f,
			 color.isValid() ? color.blueF() : 1.0f, 1.0f);
		gs_effect_set_vec4(gs_effect_get_param_by_name(effect, "tint"), &tint);
		gs_effect_set_float(gs_effect_get_param_by_name(effect, "glow"),
				    static_cast<float>(model::glowAmount(s->shown, s->settings.glow)));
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

// ---- the properties window ---------------------------------------------------------------------------------------
template<int State> bool tryState(obs_properties_t *, obs_property_t *, void *data)
{
	std::lock_guard<std::mutex> guard(g_aliveLock);
	auto *s = static_cast<ReactiveImage *>(data);
	if (g_alive.count(s)) {
		s->previewState = State;
		s->previewMsLeft = State < 0 ? 0 : kPreviewMs;
	}
	return false; // nothing in the window changes
}

obs_property_t *addNumber(obs_properties_t *group, const char *name, const char *text, double low, double high,
			  double step, const char *suffix)
{
	obs_property_t *p = obs_properties_add_float_slider(group, name, obs_module_text(text), low, high, step);
	if (suffix) {
		obs_property_float_set_suffix(p, suffix);
	}
	return p;
}

obs_properties_t *getProperties(void *data)
{
	obs_properties_t *props = obs_properties_create();

	obs_property_t *list = obs_properties_add_list(props, "audio_source", obs_module_text("ReactiveImage.AudioSource"),
						       OBS_COMBO_TYPE_EDITABLE, OBS_COMBO_FORMAT_STRING);
	for (const auto &name : fiji::obs::ObsAudioLevels::audioSourceNames()) {
		obs_property_list_add_string(list, name.toUtf8().constData(), name.toUtf8().constData());
	}
	obs_properties_add_bool(props, "use_loud", obs_module_text("ReactiveImage.UseLoud"));

	const char *titles[3] = {"ReactiveImage.Idle", "ReactiveImage.Talking", "ReactiveImage.Loud"};
	for (int i = 0; i < 3; ++i) {
		const char *slot = kSlots[i];
		obs_properties_t *g = obs_properties_create();
		obs_properties_add_path(g, key(slot, "image").c_str(), obs_module_text("ReactiveImage.Image"), OBS_PATH_FILE,
					obs_module_text("ReactiveImage.ImageFilter"), nullptr);
		obs_property_int_set_suffix(
			obs_properties_add_int(g, key(slot, "x").c_str(), obs_module_text("ReactiveImage.OffsetX"), -4000, 4000, 1),
			" px");
		obs_property_int_set_suffix(
			obs_properties_add_int(g, key(slot, "y").c_str(), obs_module_text("ReactiveImage.OffsetY"), -4000, 4000, 1),
			" px");
		obs_properties_add_float(g, key(slot, "scale").c_str(), obs_module_text("ReactiveImage.Scale"), 0.05, 10.0, 0.05);
		obs_properties_add_bool(g, key(slot, "loop").c_str(), obs_module_text("ReactiveImage.Loop"));
		obs_properties_add_group(props, slot, obs_module_text(titles[i]), OBS_GROUP_NORMAL, g);
	}

	// a checkable group stores its tick under the group's name
	obs_properties_t *bounce = obs_properties_create();
	addNumber(bounce, "bounce_strength", "ReactiveImage.Strength", 0.0, 2.0, 0.05, nullptr);
	obs_property_int_set_suffix(obs_properties_add_int_slider(bounce, "bounce_height",
								  obs_module_text("ReactiveImage.MaxHeight"), 0, 1000, 1),
				    " px");
	addNumber(bounce, "bounce_smoothing", "ReactiveImage.Smoothing", 0.0, 1.0, 0.05, nullptr);
	obs_properties_add_group(props, "bounce_enabled", obs_module_text("ReactiveImage.Bounce"), OBS_GROUP_CHECKABLE,
				 bounce);

	obs_properties_t *glow = obs_properties_create();
	addNumber(glow, "glow_strength", "ReactiveImage.Strength", 0.0, 2.0, 0.05, nullptr);
	obs_properties_add_color(glow, "glow_color", obs_module_text("ReactiveImage.Color"));
	obs_properties_add_group(props, "glow_enabled", obs_module_text("ReactiveImage.Glow"), OBS_GROUP_CHECKABLE, glow);

	obs_properties_t *levels = obs_properties_create();
	addNumber(levels, "talk_db", "ReactiveImage.TalkLevel", -80.0, -1.0, 0.5, " dB");
	addNumber(levels, "loud_db", "ReactiveImage.LoudLevel", -80.0, 0.0, 0.5, " dB");
	addNumber(levels, "hysteresis_db", "ReactiveImage.Hysteresis", 0.0, 20.0, 0.5, " dB");
	obs_property_int_set_suffix(
		obs_properties_add_int_slider(levels, "hold_ms", obs_module_text("ReactiveImage.Hold"), 0, 2000, 10), " ms");
	obs_properties_add_group(props, "levels", obs_module_text("ReactiveImage.Levels"), OBS_GROUP_NORMAL, levels);

	obs_properties_add_button2(props, "try_idle", obs_module_text("ReactiveImage.TryIdle"), tryState<0>, data);
	obs_properties_add_button2(props, "try_talking", obs_module_text("ReactiveImage.TryTalking"), tryState<1>, data);
	obs_properties_add_button2(props, "try_loud", obs_module_text("ReactiveImage.TryLoud"), tryState<2>, data);
	obs_properties_add_button2(props, "try_voice", obs_module_text("ReactiveImage.TryVoice"), tryState<-1>, data);
	obs_properties_add_text(props, "hint", obs_module_text("ReactiveImage.Hint"), OBS_TEXT_INFO);
	return props;
}

} // namespace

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
	info.get_defaults = getDefaults;
	info.get_width = getWidth;
	info.get_height = getHeight;
	info.video_tick = videoTick;
	info.video_render = videoRender;
	info.get_properties = getProperties;
	obs_register_source(&info);
}

} // namespace fiji::app
