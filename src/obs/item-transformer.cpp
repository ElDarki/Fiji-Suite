#include "item-transformer.hpp"

#include <graphics/matrix4.h>
#include <obs-frontend-api.h>
#include <obs.hpp>

#include <string>

namespace fiji::obs {

struct ItemTransformer::Impl {
	OBSSceneItem item;
	bool ignoreTransform = false;

	bool copied = false;
	obs_transform_info copiedTransform{};
	obs_sceneitem_crop copiedCrop{};
	std::string copiedShowTransition, copiedHideTransition;
	OBSData copiedShowSettings, copiedHideSettings;
	int copiedShowDuration = 0, copiedHideDuration = 0;
};

namespace {

QString text(const char *key)
{
	return QString::fromUtf8(obs_frontend_get_locale_string(key));
}

// Runs an edit of the item's scene with OBS's undo: the scene's transforms before and after.
template<typename Edit> void undoable(obs_sceneitem_t *item, const char *undoKey, Edit edit)
{
	auto scene = obs_sceneitem_get_scene(item);
	OBSDataAutoRelease before = obs_scene_save_transform_states(scene, false);
	edit();
	OBSDataAutoRelease after = obs_scene_save_transform_states(scene, false);
	const auto name = text(undoKey).arg(QString::fromUtf8(obs_source_get_name(obs_scene_get_source(scene))));
	obs_frontend_add_undo_redo_action(
		name.toUtf8().constData(), [](const char *data) { obs_scene_load_transform_states(data); },
		[](const char *data) { obs_scene_load_transform_states(data); }, obs_data_get_json(before),
		obs_data_get_json(after), false);
}

void copyTransition(obs_sceneitem_t *item, bool show, std::string &id, OBSData &settings, int &duration)
{
	obs_source_t *transition = obs_sceneitem_get_transition(item, show);
	if (!transition) {
		id.clear();
		settings = nullptr;
		return;
	}
	id = obs_source_get_id(transition);
	OBSDataAutoRelease current = obs_source_get_settings(transition);
	OBSDataAutoRelease copy = obs_data_create();
	obs_data_apply(copy, current);
	settings = copy.Get();
	duration = obs_sceneitem_get_transition_duration(item, show);
}

void pasteTransition(obs_sceneitem_t *item, bool show, const std::string &id, obs_data_t *settings, int duration)
{
	if (id.empty()) {
		obs_sceneitem_set_transition(item, show, nullptr);
		return;
	}
	std::string name = obs_source_get_name(obs_sceneitem_get_source(item));
	name += show ? " ShowTransition" : " HideTransition";
	OBSSourceAutoRelease transition = obs_source_create_private(id.c_str(), name.c_str(), nullptr);
	obs_source_update(transition, settings);
	obs_sceneitem_set_transition(item, show, transition);
	obs_sceneitem_set_transition_duration(item, show, duration);
}

} // namespace

ItemTransformer::ItemTransformer(QObject *parent) : QObject(parent), d(std::make_unique<Impl>()) {}

ItemTransformer::~ItemTransformer() = default;

void ItemTransformer::setItem(obs_sceneitem_t *item)
{
	d->item = item;
	emit itemChanged();
}

void ItemTransformer::unsetItem(obs_sceneitem_t *item)
{
	if (d->item == item) {
		setItem(nullptr);
	}
}

void ItemTransformer::itemTransformed(obs_sceneitem_t *item)
{
	if (d->item == item && !d->ignoreTransform) {
		emit transformChanged();
	}
}

void ItemTransformer::itemLocked(obs_sceneitem_t *item)
{
	if (d->item == item) {
		emit lockChanged(obs_sceneitem_locked(item));
	}
}

bool ItemTransformer::hasItem() const
{
	return d->item != nullptr;
}

bool ItemTransformer::locked() const
{
	return d->item && obs_sceneitem_locked(d->item);
}

QString ItemTransformer::title() const
{
	if (!d->item) {
		return {};
	}
	const QString name = QString::fromUtf8(obs_source_get_name(obs_sceneitem_get_source(d->item)));
	auto scene = obs_sceneitem_get_scene(d->item);
	if (!scene) {
		return name;
	}
	auto ss = obs_scene_get_source(scene);
	const QString sceneName = QString::fromUtf8(obs_source_get_name(ss));
	OBSCanvasAutoRelease canvas = obs_source_get_canvas(ss);
	if (canvas) {
		return QString::fromUtf8(obs_canvas_get_name(canvas)) + QStringLiteral(" → ") + sceneName + QStringLiteral(" → ") + name;
	}
	return sceneName + QStringLiteral(" → ") + name;
}

model::ItemTransform ItemTransformer::read() const
{
	model::ItemTransform t;
	if (!d->item) {
		return t;
	}
	obs_transform_info oti;
	obs_sceneitem_crop crop;
	obs_sceneitem_get_info2(d->item, &oti);
	obs_sceneitem_get_crop(d->item, &crop);
	obs_source_t *source = obs_sceneitem_get_source(d->item);
	const uint32_t cx = obs_source_get_width(source), cy = obs_source_get_height(source);
	t.posX = oti.pos.x;
	t.posY = oti.pos.y;
	t.rotation = oti.rot;
	t.width = oti.scale.x * float(cx);
	t.height = oti.scale.y * float(cy);
	t.sizeKnown = cx != 0 && cy != 0;
	t.alignIndex = model::indexOfAlignment(oti.alignment);
	t.bounds = model::Bounds(int(oti.bounds_type));
	t.boundsAlignIndex = model::indexOfAlignment(oti.bounds_alignment);
	t.boundsWidth = oti.bounds.x;
	t.boundsHeight = oti.bounds.y;
	t.cropToBounds = oti.crop_to_bounds;
	t.cropLeft = int(crop.left);
	t.cropRight = int(crop.right);
	t.cropTop = int(crop.top);
	t.cropBottom = int(crop.bottom);
	if (obs_source_t *show = obs_sceneitem_get_transition(d->item, true)) {
		t.showTransition = QString::fromUtf8(obs_source_get_id(show));
		t.showDuration = int(obs_sceneitem_get_transition_duration(d->item, true));
	}
	if (obs_source_t *hide = obs_sceneitem_get_transition(d->item, false)) {
		t.hideTransition = QString::fromUtf8(obs_source_get_id(hide));
		t.hideDuration = int(obs_sceneitem_get_transition_duration(d->item, false));
	}
	return t;
}

QList<model::TransitionType> ItemTransformer::transitionTypes() const
{
	QList<model::TransitionType> types;
	size_t idx = 0;
	const char *id;
	while (obs_enum_transition_types(idx++, &id)) {
		types.append({QString::fromUtf8(id), QString::fromUtf8(obs_source_get_display_name(id))});
	}
	return types;
}

void ItemTransformer::apply(const model::ItemTransform &c)
{
	if (!d->item) {
		return;
	}
	obs_source_t *source = obs_sceneitem_get_source(d->item);
	const uint32_t cx = obs_source_get_width(source), cy = obs_source_get_height(source);
	obs_transform_info oti;
	obs_sceneitem_get_info2(d->item, &oti);
	if (cx != 0 && cy != 0) { // a source with no size is not scaled
		oti.scale.x = float(c.width / double(cx));
		oti.scale.y = float(c.height / double(cy));
	}
	oti.pos.x = float(c.posX);
	oti.pos.y = float(c.posY);
	oti.rot = float(c.rotation);
	oti.alignment = model::alignmentAt(c.alignIndex);
	oti.bounds_type = obs_bounds_type(int(c.bounds));
	oti.bounds_alignment = model::alignmentAt(c.boundsAlignIndex);
	oti.bounds.x = float(c.boundsWidth);
	oti.bounds.y = float(c.boundsHeight);
	oti.crop_to_bounds = c.cropToBounds;
	d->ignoreTransform = true;
	obs_sceneitem_set_info2(d->item, &oti);
	d->ignoreTransform = false;
}

void ItemTransformer::applyCrop(int left, int right, int top, int bottom)
{
	if (!d->item) {
		return;
	}
	obs_sceneitem_crop crop;
	crop.left = uint32_t(left);
	crop.right = uint32_t(right);
	crop.top = uint32_t(top);
	crop.bottom = uint32_t(bottom);
	d->ignoreTransform = true;
	obs_sceneitem_set_crop(d->item, &crop);
	d->ignoreTransform = false;
}

model::ItemTransform ItemTransformer::realigned(const model::ItemTransform &controls, int alignIndex) const
{
	model::ItemTransform c = controls;
	c.alignIndex = alignIndex;
	if (!d->item) {
		return c;
	}
	obs_transform_info oti;
	obs_sceneitem_crop crop;
	obs_sceneitem_get_info2(d->item, &oti);
	obs_sceneitem_get_crop(d->item, &crop);
	obs_source_t *source = obs_sceneitem_get_source(d->item);
	uint32_t widthForFlip = obs_source_get_width(source) - crop.left - crop.right;
	uint32_t heightForFlip = obs_source_get_height(source) - crop.top - crop.bottom;
	if (oti.bounds_type != OBS_BOUNDS_NONE) {
		widthForFlip = uint32_t(oti.bounds.x);
		heightForFlip = uint32_t(oti.bounds.y);
	}
	const auto current = model::alignmentRatio(oti.alignment);
	const auto wanted = model::alignmentRatio(model::alignmentAt(alignIndex));
	c.posX = oti.pos.x - float((current.x - wanted.x) * widthForFlip * oti.scale.x);
	c.posY = oti.pos.y - float((current.y - wanted.y) * heightForFlip * oti.scale.y);
	return c;
}

model::ItemTransform ItemTransformer::rebounded(const model::ItemTransform &controls, model::Bounds bounds) const
{
	model::ItemTransform c = controls;
	c.bounds = bounds;
	if (!d->item) {
		return c;
	}
	OBSSource source = obs_sceneitem_get_source(d->item);
	const int width = int(obs_source_get_width(source));
	const int height = int(obs_source_get_height(source));
	obs_sceneitem_crop crop;
	obs_sceneitem_get_crop(d->item, &crop);
	if (obs_sceneitem_get_bounds_type(d->item) == OBS_BOUNDS_NONE) {
		vec2 scale;
		obs_sceneitem_get_scale(d->item, &scale);
		c.width = width;
		c.height = height;
		c.boundsWidth = (width - int(crop.left) - int(crop.right)) * scale.x;
		c.boundsHeight = (height - int(crop.top) - int(crop.bottom)) * scale.y;
	} else if (bounds == model::Bounds::None) {
		matrix4 draw;
		obs_sceneitem_get_draw_transform(d->item, &draw);
		c.width = width * draw.x.x;
		c.height = height * draw.y.y;
		obs_transform_info oti;
		obs_sceneitem_get_info2(d->item, &oti);
		// the draw transform's origin is always the top left
		const auto current = model::alignmentRatio(model::AlignTop | model::AlignLeft);
		const auto wanted = model::alignmentRatio(oti.alignment);
		const uint32_t widthForFlip = uint32_t(width) - crop.left - crop.right;
		const uint32_t heightForFlip = uint32_t(height) - crop.top - crop.bottom;
		const float shiftX = float((current.x - wanted.x) * (widthForFlip * draw.x.x));
		const float shiftY = float((current.y - wanted.y) * (heightForFlip * draw.y.y));
		c.posX = oti.pos.x - (oti.pos.x - draw.t.x) - shiftX;
		c.posY = oti.pos.y - (oti.pos.y - draw.t.y) - shiftY;
	}
	return c;
}

void ItemTransformer::setTransition(bool show, const QString &typeId)
{
	if (!d->item) {
		return;
	}
	if (typeId.isEmpty()) {
		obs_sceneitem_set_transition(d->item, show, nullptr);
		return;
	}
	obs_source_t *current = obs_sceneitem_get_transition(d->item, show);
	if (current && typeId == QString::fromUtf8(obs_source_get_id(current))) {
		return;
	}
	std::string name = obs_source_get_name(obs_sceneitem_get_source(d->item));
	name += show ? " ShowTransition" : " HideTransition";
	OBSSourceAutoRelease transition = obs_source_create_private(typeId.toUtf8().constData(), name.c_str(), nullptr);
	obs_sceneitem_set_transition(d->item, show, transition);
}

void ItemTransformer::setTransitionDuration(bool show, int ms)
{
	if (d->item) {
		obs_sceneitem_set_transition_duration(d->item, show, uint32_t(ms));
	}
}

void ItemTransformer::openTransitionProperties(bool show)
{
	if (!d->item) {
		return;
	}
	obs_source_t *transition = obs_sceneitem_get_transition(d->item, show);
	if (transition && obs_source_configurable(transition) && openProperties) {
		openProperties(transition);
	}
}

void ItemTransformer::copy()
{
	if (!d->item) {
		return;
	}
	obs_sceneitem_get_info2(d->item, &d->copiedTransform);
	obs_sceneitem_get_crop(d->item, &d->copiedCrop);
	copyTransition(d->item, true, d->copiedShowTransition, d->copiedShowSettings, d->copiedShowDuration);
	copyTransition(d->item, false, d->copiedHideTransition, d->copiedHideSettings, d->copiedHideDuration);
	d->copied = true;
	emit pasteAvailable(true);
}

bool ItemTransformer::canPaste() const
{
	return d->copied;
}

void ItemTransformer::paste()
{
	if (!d->item || !d->copied) {
		return;
	}
	obs_sceneitem_t *item = d->item;
	undoable(item, "Undo.Transform.Paste", [this, item] {
		obs_sceneitem_defer_update_begin(item);
		obs_sceneitem_set_info2(item, &d->copiedTransform);
		obs_sceneitem_set_crop(item, &d->copiedCrop);
		obs_sceneitem_defer_update_end(item);
		pasteTransition(item, true, d->copiedShowTransition, d->copiedShowSettings, d->copiedShowDuration);
		pasteTransition(item, false, d->copiedHideTransition, d->copiedHideSettings, d->copiedHideDuration);
	});
}

void ItemTransformer::reset()
{
	if (!d->item) {
		return;
	}
	obs_sceneitem_t *item = d->item;
	undoable(item, "Undo.Transform.Reset", [item] {
		obs_transform_info info = {};
		obs_sceneitem_crop crop = {};
		vec2_set(&info.pos, 0.0f, 0.0f);
		vec2_set(&info.scale, 1.0f, 1.0f);
		info.rot = 0.0f;
		info.alignment = OBS_ALIGN_TOP | OBS_ALIGN_LEFT;
		info.bounds_type = OBS_BOUNDS_NONE;
		info.bounds_alignment = OBS_ALIGN_CENTER;
		info.crop_to_bounds = false;
		vec2_set(&info.bounds, 0.0f, 0.0f);
		obs_sceneitem_defer_update_begin(item);
		obs_sceneitem_set_info2(item, &info);
		obs_sceneitem_set_crop(item, &crop);
		obs_sceneitem_defer_update_end(item);
	});
}

void ItemTransformer::rotate(float degrees)
{
	if (!d->item) {
		return;
	}
	obs_sceneitem_t *item = d->item;
	undoable(item, "Undo.Transform.Rotate", [item, degrees] {
		float rot = degrees + obs_sceneitem_get_rot(item);
		if (rot >= 360.0f) {
			rot -= 360.0f;
		} else if (rot <= -360.0f) {
			rot += 360.0f;
		}
		obs_sceneitem_set_rot(item, rot);
		obs_sceneitem_force_update_transform(item);
	});
}

void ItemTransformer::flip(bool horizontal)
{
	if (!d->item) {
		return;
	}
	obs_sceneitem_t *item = d->item;
	undoable(item, horizontal ? "Undo.Transform.HFlip" : "Undo.Transform.VFlip", [item, horizontal] {
		vec2 mul;
		vec2_set(&mul, horizontal ? -1.0f : 1.0f, horizontal ? 1.0f : -1.0f);
		vec2 scale;
		obs_sceneitem_get_scale(item, &scale);
		vec2_mul(&scale, &scale, &mul);
		obs_sceneitem_set_scale(item, &scale);
		obs_sceneitem_force_update_transform(item);
	});
}

void ItemTransformer::fitToScreen(bool stretch)
{
	if (!d->item) {
		return;
	}
	obs_sceneitem_t *item = d->item;
	undoable(item, stretch ? "Undo.Transform.StretchToScreen" : "Undo.Transform.FitToScreen", [item, stretch] {
		obs_video_info ovi;
		obs_get_video_info(&ovi);
		obs_transform_info info;
		vec2_set(&info.pos, 0.0f, 0.0f);
		vec2_set(&info.scale, 1.0f, 1.0f);
		info.alignment = OBS_ALIGN_LEFT | OBS_ALIGN_TOP;
		info.rot = 0.0f;
		vec2_set(&info.bounds, float(ovi.base_width), float(ovi.base_height));
		info.bounds_type = stretch ? OBS_BOUNDS_STRETCH : OBS_BOUNDS_SCALE_INNER;
		info.bounds_alignment = OBS_ALIGN_CENTER;
		info.crop_to_bounds = obs_sceneitem_get_bounds_crop(item);
		obs_sceneitem_set_info2(item, &info);
	});
}

void ItemTransformer::center(bool horizontally, bool vertically)
{
	if (!d->item) {
		return;
	}
	obs_sceneitem_t *item = d->item;
	const char *undo = horizontally && vertically ? "Undo.Transform.Center"
			   : vertically                ? "Undo.Transform.VCenter"
						       : "Undo.Transform.HCenter";
	undoable(item, undo, [item, horizontally, vertically] {
		auto scene = obs_sceneitem_get_scene(item);
		matrix4 boxTransform;
		obs_sceneitem_get_box_transform(item, &boxTransform);
		vec3 tl, br;
		vec3_set(&tl, M_INFINITE, M_INFINITE, 0.0f);
		vec3_set(&br, -M_INFINITE, -M_INFINITE, 0.0f);
		auto corner = [&](float x, float y) {
			vec3 pos;
			vec3_set(&pos, x, y, 0.0f);
			vec3_transform(&pos, &pos, &boxTransform);
			vec3_min(&tl, &tl, &pos);
			vec3_max(&br, &br, &pos);
		};
		corner(0.0f, 0.0f);
		corner(1.0f, 0.0f);
		corner(0.0f, 1.0f);
		corner(1.0f, 1.0f);
		vec3 middle;
		middle.x = (br.x + tl.x) / 2.0f;
		middle.y = (tl.y + br.y) / 2.0f;
		middle.z = 0.0f;
		vec3 screenCenter;
		vec3_set(&screenCenter, float(obs_source_get_width(obs_scene_get_source(scene))),
			 float(obs_source_get_height(obs_scene_get_source(scene))), 0.0f);
		vec3_mulf(&screenCenter, &screenCenter, 0.5f);
		vec3 offset;
		vec3_sub(&offset, &screenCenter, &middle);
		vec2 pos;
		obs_sceneitem_get_pos(item, &pos);
		if (horizontally) {
			pos.x += offset.x;
		}
		if (vertically) {
			pos.y += offset.y;
		}
		obs_sceneitem_set_pos(item, &pos);
	});
}

} // namespace fiji::obs
